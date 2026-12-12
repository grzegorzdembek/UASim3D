/**
 * @file main_2.cpp
 * @brief Punkt wejścia symulatora akustycznego UASim3D oraz obsługa okna OpenGL i GUI.
 *
 * Odpowiada za:
 *   - inicjalizację kontekstu GLFW, GLEW oraz interfejsu użytkownika Dear ImGui,
 *   - wczytanie wejściowego sygnału akustycznego z pliku CSV i podział na okna emisji,
 *   - sterowanie kamerą 3D w przestrzeni zbiornika wodnego,
 *   - uruchamianie kroków symulacji fizycznej (`StepSimulation`) dla kolejnych okien,
 *   - renderowanie sceny 3D oraz paneli kontrolnych i diagnostycznych GUI,
 *   - eksport zarejestrowanego na hydrofonie sygnału wyjściowego do pliku CSV (`writeMicCsv`).
 */

#define _CRT_SECURE_NO_WARNINGS
#include "hmain.hpp"

#define M_PI 3.1415

using std::shared_ptr;

// ============================================================================
// Zmienne globalne stanu symulacji i danych sygnałowych
// ============================================================================

int test = 0;

std::vector<float> time_T2;
std::vector<float> time_T2_prev;

bool serio_first = true;

/// Czas symulacji, jaki upłynął od momentu emisji bieżącego okna [s].
float time_passed = 0.0f;

/// Długość pojedynczego okna czasowego podziału sygnału wejściowego [ms].
float window_ms = 1.0f;

/// Wczytane znaczniki czasowe wejściowego sygnału akustycznego [s].
std::vector<double> tSec;

/// Wczytane wartości próbek wejściowego sygnału akustycznego.
std::vector<float> y;

/// Flaga aktywności pętli obliczeń fizycznych (sterowana przyciskami Start/Stop w GUI).
bool simulate = false;

/// Flaga inicjalizacji nowego czoła fali dla kolejnego okna emisji.
bool first = true;

/// Średnie lub szczytowe amplitudy kolejnych okien czasowych sygnału wejściowego.
std::vector<float> winMean;

// ============================================================================
// Parametry okna aplikacji, kamery 3D oraz pomiaru FPS
// ============================================================================

int screen_width = 1280;
int screen_height = 720;

glm::vec3 cameraPos = glm::vec3(0.0f, 0.0f, 3.0f);
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 cameraUp = glm::vec3(0.0f, 1.0f, 0.0f);

bool firstMouse = true;
bool mousePressed = false;
float lastX = screen_width / 2.0f;
float lastY = screen_height / 2.0f;
float yaw = -90.0f;
float pitch = 0.0f;
float fov = 45.0f;
float deltaTime = 0.0f;
float lastFrame = 0.0f;

int frameCount = 0;
double previousTime = 0.0;
double fps = 0.0;

// ============================================================================
// Obiekty sceny 3D oraz bufory siatek OpenGL
// ============================================================================

std::vector<Triangle> microphone;
std::vector<Triangle> source_tri;

static MeshGL gWaveGL, gMicGL, gSrcGL;

/// Zbiornik wodny o domyślnych wymiarach 20 m x 6 m x 15 m z testowym pofalowanym dnem.
WaterTank tank(20.0f, 6.0f, 15.0f, WaterTank::BOTTOM_TEST);

/// Pomocnicza definicja prostopadłościennej przeszkody w przestrzeni sceny.
Cuboid_dimensions Obstacle
{
    0.3f, 0.7f, 0.7f,   // width, height, depth
    500.0f, 1.0f, 50.0f // x/y/z offset
};

SoundSource source;
Microphone Mic;
std::shared_ptr<Wave> current_wave;

// ============================================================================
// Obsługa plików CSV (eksport wyników oraz import sygnału wejściowego)
// ============================================================================

/// Zapisuje dwa wektory zmiennoprzecinkowe `test_T` oraz `test_T2` do pliku CSV.
bool write_two_vectors_csv(const std::string& filepath,
    const std::vector<float>& test_T,
    const std::vector<float>& test_T2,
    int precision = 5,
    char sep = ',',
    bool truncate_values = false)
{
    std::ofstream out(filepath);
    if (!out.is_open())
    {
        return false;
    }

    out.imbue(std::locale::classic());
    out << "T" << sep << "T2\n";

    const std::size_t n = std::max(test_T.size(), test_T2.size());
    out << std::fixed << std::setprecision(precision);

    for (std::size_t i = 0; i < n; ++i)
    {
        if (i < test_T.size() && std::isfinite(test_T[i]))
        {
            double v = test_T[i];
            out << v;
        }
        out << sep;

        if (i < test_T2.size() && std::isfinite(test_T2[i]))
        {
            double v = test_T2[i];
            out << v;
        }
        out << '\n';
    }

    out.flush();
    return out.good();
}

/// Wykrywa separator kolumn CSV (`;` lub `,`) na podstawie zawartości pojedynczego wiersza.
static inline char detect_sep(const std::string& line)
{
    return (line.find(';') != std::string::npos) ? ';' : ',';
}

/// Uzupełnia oś czasu próbkami zerowymi z krokiem `inv_fp`, sortuje i scala zdarzenia
/// zarejestrowane na mikrofonie, a następnie zapisuje przebieg `(time, value)` do pliku CSV.
bool writeMicCsv(const std::string& path = write_file)
{
    if (Mic.gMicEvents.empty())
    {
        std::cout << "[CSV BLAD] Brak zarejestrowanych probek na mikrofonie (Mic.gMicEvents jest puste)!\n";
        return false;
    }

    // Automatyczne utworzenie katalogu docelowego (np. "output"), jeśli nie istnieje
    std::filesystem::path p(path);
    if (p.has_parent_path())
    {
        std::filesystem::create_directories(p.parent_path());
    }

    float t_end = Mic.gMicEvents.back().t;
    for (float t = 0; t <= t_end; t += inv_fp)
    {
        Mic.gMicEvents.push_back({ q5_inter(current_wave->inv_fp, t), 0 });
    }

    // Sortowanie próbek rosnąco względem czasu odbioru
    std::sort(Mic.gMicEvents.begin(), Mic.gMicEvents.end(),
        [](const MicSample& a, const MicSample& b)
        {
            return a.t < b.t;
        });

    // Scalenie próbek o identycznym znaczniku czasowym przez sumowanie ich amplitud
    std::vector<MicSample> merged;
    merged.reserve(Mic.gMicEvents.size());
    for (const auto& s : Mic.gMicEvents)
    {
        if (!merged.empty() && merged.back().t == s.t)
        {
            merged.back().value += s.value;
        }
        else
        {
            merged.push_back(s);
        }
    }

    std::ofstream f(path, std::ios::out | std::ios::trunc);
    if (!f)
    {
        std::cout << "[CSV BLAD] Nie udalo sie otworzyc pliku do zapisu: " << path << "\n";
        return false;
    }

    f.setf(std::ios::fixed);
    f << "time,value\n";
    f << std::setprecision(9);
    for (const auto& s : merged)
    {
        f << s.t << ",";
        f << std::setprecision(9) << s.value << "\n";
        f << std::setprecision(9);
    }
    f.close();

    std::cout << "\n[CSV SUKCES] Zapisano " << merged.size()
        << " probek do pliku:\n  -> " << std::filesystem::absolute(p).string() << "\n\n";

    return true;
}

/// Wczytuje wejściowy sygnał akustyczny `(czas, wartość)` z pliku CSV oraz dzieli go
/// na okna emisji (`gWinPackets`) o czasie trwania `window_ms` [ms].
bool loadCsvSimple(const std::string& path,
    char sep = ',',
    bool hasHeader = true,
    double timeScale = 1.0)
{
    tSec.clear();
    y.clear();
    winMean.clear();

    std::ifstream f;
    f.open(path, std::ios::in);
    if (!f)
    {
        Red::Failure("Failed to open file " + path + " -> error: " + strerror(errno));
        return false;
    }

    std::string line;
    if (hasHeader)
    {
        std::getline(f, line);
    }
    std::cout << line << std::endl;

    while (std::getline(f, line))
    {
        if (line.empty())
        {
            continue;
        }
        size_t pos = line.find(sep);
        if (pos == std::string::npos)
        {
            continue;
        }

        double t = std::stod(line.substr(0, pos)) * timeScale;
        double v = std::stod(line.substr(pos + 1));
        tSec.push_back(t);
        y.push_back((float)v);
    }

    if (tSec.empty())
    {
        f.close();
        return false;
    }

    const double win_s = window_ms / 1000;
    const double t0 = tSec.front();
    const double tEnd = tSec.back();
    const size_t nWin = (size_t)std::floor((tEnd - t0) / win_s) + 1;

    gWinPackets.clear();
    gWinPackets.resize(nWin);
    winMean.assign(nWin, 0.0f);
    std::vector<float> maxAbs(nWin, 0.0f);

    // Wyznaczenie czasu emisji tEmit dla każdego kolejnego okna
    for (size_t k = 0; k < nWin; ++k)
    {
        gWinPackets[k].tEmit = float(t0 + k * win_s);
    }

    // Przypisanie próbek do odpowiednich okien czasowych
    for (size_t i = 0; i < tSec.size(); ++i)
    {
        size_t k = (size_t)((tSec[i] - t0) / win_s);
        if (k >= nWin)
        {
            k = nWin - 1;
        }

        float tRel = float(tSec[i] - (t0 + k * win_s));
        gWinPackets[k].times.push_back(tRel);
        gWinPackets[k].values.push_back(y[i]);

        float a = std::fabs(y[i]);
        if (a > maxAbs[k])
        {
            maxAbs[k] = a;
        }
    }

    // Zapisanie szczytowej amplitudy każdego okna
    for (size_t k = 0; k < nWin; ++k)
    {
        gWinPackets[k].amplitude = maxAbs[k];
        winMean[k] = maxAbs[k];
    }

    f.close();
    return true;
}

// ============================================================================
// Funkcje pomocnicze okien emisji, geometrii i pomiaru wydajności
// ============================================================================

/// Zwraca amplitudę okna odpowiadającego podanej chwili czasu `t_sec` [s].
float getAtTime(double t_sec)
{
    if (!gWinPackets.empty())
    {
        const double win_s = window_ms / 1000;
        size_t k = (size_t)std::floor((t_sec + 1e-9) / win_s);
        if (k >= gWinPackets.size())
        {
            return 0.0f;
        }
        return gWinPackets[k].amplitude;
    }

    if (winMean.empty())
    {
        return 0.0f;
    }
    const double idx = (t_sec * 1000.0 + 1e-3) / double(window_ms);
    size_t k = (size_t)std::floor(idx);
    if (k >= winMean.size())
    {
        return 0.0f;
    }
    return winMean[k];
}

/// Przełącza symulator na następne okno emisji w pakiecie `gWinPackets`.
static bool beginNextWindow()
{
    if (current_wave->gWinIdx >= current_wave->gWinPackets.size() - 1)
    {
        return false;
    }
    current_wave->gWinIdx++;
    if (current_wave->gWinPackets[current_wave->gWinIdx].times.size() < 2)
    {
        return false;
    }
    first = true;
    return true;
}

/// Oblicza pole powierzchni trójkąta rozpiętego na węzłach `(a, b, c)` siatki fali.
float calculateTriangleArea(shared_ptr<Wave> wave, const std::vector<ray>& nodes, int a, int b, int c)
{
    vec3f ab = wave->nodes[b].position - wave->nodes[a].position;
    vec3f ac = wave->nodes[c].position - wave->nodes[a].position;
    vec3f cross = vec3f::cross(ab, ac);
    return 0.5f * cross.length();
}

/// Oblicza i wypisuje liczbę klatek na sekundę (FPS) oraz statystykę dużych trójkątów siatki.
void calculateFPS()
{
    double currentTime = glfwGetTime();
    frameCount++;

    if (currentTime - previousTime >= 1.0)
    {
        fps = frameCount / (currentTime - previousTime);
        std::cout << "FPS: " << fps << std::endl;

        frameCount = 0;
        previousTime = currentTime;
        printOversizedTriangles(current_wave, tank.dims, 0.05f);
    }
}

/// Rejestruje pomiar czasu w buforze kołowym statystyk wydajności.
double PushTime(clock_t rawtm, double* buffer, int buffer_len, int& buffer_index, double multiplier = 1.0f)
{
    double tm = (((double)rawtm) / (double)CLOCKS_PER_SEC) * multiplier;

    buffer[buffer_index] = tm;
    buffer_index = (buffer_index + 1) % buffer_len;
    return tm;
}

// ============================================================================
// Wywołania zwrotne GLFW i obsługa kamery 3D
// ============================================================================

/// Obsługuje wciśnięcie i zwolnienie prawego przycisku myszy do obracania kamery.
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods)
{
    if (button == GLFW_MOUSE_BUTTON_RIGHT)
    {
        if (action == GLFW_PRESS)
        {
            mousePressed = true;
        }
        else if (action == GLFW_RELEASE)
        {
            mousePressed = false;
            firstMouse = true;
        }
    }
}

/// Przybliża lub oddala kamerę wzdłuż kierunku patrzenia za pomocą kółka myszy.
void scroll_callback(GLFWwindow* window, double xoffset, double yoffset)
{
    cameraPos += cameraFront * static_cast<float>(yoffset) * 0.5f;
}

/// Wypisuje komunikaty błędów biblioteki GLFW na standardowe wyjście błędów.
static void glfwErrorCallback(int code, const char* desc)
{
    fprintf(stderr, "GLFW[%d]: %s\n", code, desc);
}

/// Przetwarza wejście z klawiatury (WSAD) do przemieszczania kamery w przestrzeni 3D.
void processInput(GLFWwindow* window)
{
    float cameraSpeed = 2.5f * deltaTime;

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
    {
        cameraPos.y += cameraSpeed;
    }
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
    {
        cameraPos.y -= cameraSpeed;
    }

    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
    {
        cameraPos -= glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
    }
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
    {
        cameraPos += glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
    }
}

/// Aktualizuje kąty obrotu kamery (`yaw`, `pitch`) podczas ruchu myszą z wciśniętym PPM.
void mouse_callback(GLFWwindow* window, double xpos, double ypos)
{
    if (!mousePressed)
    {
        return;
    }

    if (firstMouse)
    {
        lastX = xpos;
        lastY = ypos;
        firstMouse = false;
    }

    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos;
    lastX = xpos;
    lastY = ypos;

    float sensitivity = 0.1f;
    xoffset *= sensitivity;
    yoffset *= sensitivity;

    yaw += xoffset;
    pitch += yoffset;

    if (pitch > 89.0f)
    {
        pitch = 89.0f;
    }
    if (pitch < -89.0f)
    {
        pitch = -89.0f;
    }

    glm::vec3 front;
    front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    front.y = sin(glm::radians(pitch));
    front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    cameraFront = glm::normalize(front);
}

/// Dopasowuje obszar renderowania OpenGL (`glViewport`) po zmianie rozmiaru okna.
void framebuffer_size_callback(GLFWwindow* window, int width, int height)
{
    glViewport(0, 0, width, height);
}

// ============================================================================
// Krok symulacji oraz interfejs użytkownika Dear ImGui
// ============================================================================

/// Wykonuje pojedynczy krok symulacji: wygasza słabe węzły, zarządza przejściem między
/// kolejnymi oknami emisji, zapisuje wynik po zakończeniu ostatniego okna oraz wywołuje fizykę.
void StepSimulation(shared_ptr<Wave> wave)
{
    wave->pruneSlowNodes(getAtTime((current_wave->gWinIdx) * window_ms / 1000.0f), time_passed);

    if (wave->nodes.empty())
    {
        ktore_odbicie = 0;
        time_T2_prev.swap(time_T2);

        // Domknięcie wszystkich niedopasowanych buforów odbić z poprzedniego okna
        for (auto& buf : Mic.wektorPrev)
        {
            if (!buf.empty())
            {
                flush_echo_interpolated(Mic, wave, buf, /*TS_native=*/inv_fp, /*quantize=*/true);
                buf.clear();
            }
        }

        Mic.gPrevHits.swap(Mic.gCurrHits);
        Mic.wektorPrev.swap(Mic.wektorCurr);
        Mic.wektorCurr.clear();

        Mic.gCurrHits.clear();
        Mic.gPrevTaken.assign(Mic.gPrevHits.size(), 0);

        time_T2.clear();
        if (current_wave->gWinIdx >= windows_number - 1 || !beginNextWindow())
        {
            writeMicCsv(write_file);
            Mic.resetMicEvents();
            simulate = false;
            std::cout << "\n>>> SYMULACJA ZAKONCZONA (ZAPISANO 10 OKIEN DO CSV) <<<\n\n";
        }
    }

    updatePhysics(dt, window_ms, time_passed, wave, source, Mic, tank, Obstacle);
}

/// Buduje i renderuje panele kontrolne oraz diagnostyczne interfejsu Dear ImGui.
void DrawGUI()
{
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    ImGui::SetWindowSize(ImVec2(200, 200));

    // Panel sterowania uruchamianiem symulacji
    ImGui::Begin("Start/Stop");
    if (ImGui::Button("Start"))
    {
        simulate = true;
    }
    if (ImGui::Button("Stop"))
    {
        simulate = false;
    }
    ImGui::End();

    // Panel konfiguracji mikrofonu, źródła dźwięku oraz zbiornika wodnego
    ImGui::Begin("Parametry");
    ImGui::Text("Mikrofon");
    ImGui::InputFloat("Mic x", &Mic.mic_x, 0.1f, Mic.mic_x);
    ImGui::InputFloat("Mic y", &Mic.mic_y, 0.1f, Mic.mic_y);
    ImGui::InputFloat("Mic z", &Mic.mic_z, 0.1f, Mic.mic_z);
    ImGui::InputFloat("Mic_vel x", &Mic.mic_velocity.x, 5.0f, Mic.mic_velocity.x);
    ImGui::InputFloat("Mic_vel y", &Mic.mic_velocity.y, 5.0f, Mic.mic_velocity.y);
    ImGui::InputFloat("Mic_vel z", &Mic.mic_velocity.z, 5.0f, Mic.mic_velocity.z);

    ImGui::Text("Zrodlo");
    ImGui::InputFloat("Src x", &source.src_x, 0.1f, source.src_x);
    ImGui::InputFloat("Src y", &source.src_y, 0.1f, source.src_y);
    ImGui::InputFloat("Src z", &source.src_z, 0.1f, source.src_z);
    ImGui::InputFloat("Src_vel x", &source.velocity.x, 5.0f, source.velocity.x);
    ImGui::InputFloat("Src_vel y", &source.velocity.y, 5.0f, source.velocity.y);
    ImGui::InputFloat("Src_vel z", &source.velocity.z, 5.0f, source.velocity.z);

    ImGui::Text("Zbiornik wodny");
    const char* bottom_items[] =
    {
        "0: Bazowe",
        "1: Testowe pofalowane dno",
        "2: Wlasne dane (wkrotce)"
    };
    if (ImGui::Combo("Typ dna", &tank.bottomMode, bottom_items, IM_ARRAYSIZE(bottom_items)))
    {
        tank.RebuildBoundaries();
    }

    if (ImGui::InputFloat("Tank width", &tank.dims.width, 2.0f, tank.dims.width) ||
        ImGui::InputFloat("Tank height", &tank.dims.height, 2.0f, tank.dims.height) ||
        ImGui::InputFloat("Tank depth", &tank.dims.depth, 2.0f, tank.dims.depth) ||
        ImGui::InputFloat("Tank x_offset", &tank.dims.x_offset, 2.0f, tank.dims.x_offset) ||
        ImGui::InputFloat("Tank y_offset", &tank.dims.y_offset, 2.0f, tank.dims.y_offset) ||
        ImGui::InputFloat("Tank z_offset", &tank.dims.z_offset, 2.0f, tank.dims.z_offset))
    {
        tank.RebuildBoundaries();
    }
    ImGui::End();

    // Panel statystyk wydajności symulacji i renderowania
    auto avg = [](double* buf, int len)
        {
            double sum = 0;
            for (int i = 0; i < len; i++)
            {
                sum += buf[i];
            }
            return sum / (double)len;
        };

    ImGui::Begin("Performance");

    ImGui::Text("FPS (%i): %f", RENDER_TIMES_KEPT, 1.0 / last_frame_time);
    ImGui::InputInt("Steps per frame", &steps_per_frame, 1, 5);

    ImGui::Text("Time passed: %f", time_passed);

    ImGui::Text("Last frame time: %f", last_frame_time);
    ImGui::Text("Last render time: %f", last_render_time);
    ImGui::Text("Last physics time: %f", last_physics_time);
    ImGui::Text("Vertices/s: %f", last_vertices_per_second);

    ImGui::Text("render avg (%i): %f", RENDER_TIMES_KEPT, avg(render_times, RENDER_TIMES_KEPT));
    ImGui::Text("physics avg (%i): %f", PHYSICS_TIMES_KEPT, avg(physics_times, PHYSICS_TIMES_KEPT));
    double vavg = avg(vertex_times, VERTICES_PER_SEC_KEPT);
    ImGui::Text("vertices/s avg: (%i): %f", VERTICES_PER_SEC_KEPT, vavg);

    if (vertices_per_sec_avg_max < vavg)
    {
        vertices_per_sec_avg_max = vavg;
    }

    ImGui::Text("MAX vertices/s avg: (%i): %f", VERTICES_PER_SEC_KEPT, vertices_per_sec_avg_max);
    ImGui::Text("Vertices: %i", current_wave->nodes.size());

    ImGui::End();

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

// ============================================================================
// Punkt wejścia aplikacji (main)
// ============================================================================

int main()
{
    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit())
    {
        return -1;
    }

    bool pokazano_dane = false;

    GLFWwindow* window = glfwCreateWindow(screen_width, screen_height, "Symulacja", NULL, NULL);
    if (!window)
    {
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);

    if (glewInit() != GLEW_OK)
    {
        std::fprintf(stderr, "Failed to initialize GLEW\n");
        return -1;
    }

    printf("Current path: %s\n", std::filesystem::current_path().string().c_str());

    // Wczytanie wejściowego pliku CSV z sygnałem akustycznym
    if (!loadCsvSimple(file, ',', /*hasHeader=*/true))
    {
        Red::Failure("CSV: nie wczytano zadnych danych\n");
    }
    else
    {
        std::cout << "CSV: wczytano " << tSec.size()
            << " wierszy" << std::endl;
    }

    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetMouseButtonCallback(window, mouse_button_callback);
    glfwSetScrollCallback(window, scroll_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);

    // Inicjalizacja kontekstu Dear ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    (void)io;
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    current_wave = make_shared<Wave>(inv_fp, dt, windows_number, gWinPackets);

    // Główna pętla renderowania i symulacji
    while (!glfwWindowShouldClose(window))
    {
        clock_t frame_start = clock();
        float currentFrame = glfwGetTime();
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);

        glClearColor(0.5f, 0.5f, 0.5f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glfwGetWindowSize(window, &screen_width, &screen_height);

        glm::mat4 projection = glm::perspective(glm::radians(fov), (float)screen_width / (float)screen_height, 0.1f, 100.0f);
        glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);

        glMatrixMode(GL_PROJECTION);
        glLoadMatrixf(&projection[0][0]);

        glMatrixMode(GL_MODELVIEW);
        glLoadMatrixf(&view[0][0]);

        // Inicjalizacja stanu początkowego oraz czoła fali dla nowego okna emisji
        if (first && !rewind_punkt)
        {
            time_passed = 0.0f;

            // Przywrócenie pozycji i prędkości mikrofonu z końca poprzedniego okna
            Mic.mic_x = Mic.rewind_point.x;
            Mic.mic_y = Mic.rewind_point.y;
            Mic.mic_z = Mic.rewind_point.z;
            Mic.mic_velocity = Mic.rewind_vel;

            // Przywrócenie pozycji i prędkości źródła z końca poprzedniego okna
            source.src_x = source.rewind_point.x;
            source.src_y = source.rewind_point.y;
            source.src_z = source.rewind_point.z;
            source.velocity = source.rewind_vel;

            rewind_punkt = true;
            current_wave->Begin(source);

            if (serio_first)
            {
                serio_first = false;
                const int SUBDIV_RIGID = 2;

                Mic.verts.clear();
                microphone.clear();
                buildIcosphereNodesTris(Mic.radius, SUBDIV_RIGID, Mic.verts, microphone);

                source.verts.clear();
                source_tri.clear();
                buildIcosphereNodesTris(source.radius, SUBDIV_RIGID, source.verts, source_tri);

                buildBuffersFor(Mic.verts, microphone, gMicGL, /*dynamic=*/false);
                buildBuffersFor(source.verts, source_tri, gSrcGL, /*dynamic=*/false);
            }

            first = false;
        }

        // Wykonanie pakietu kroków fizyki w bieżącej klatce
        if (simulate)
        {
            clock_t total_tm = 0;
            int total_vertices = 0;
            for (int i = 0; i < steps_per_frame; i++)
            {
                total_vertices += vertex_times[vertex_times_index] = (double)current_wave->nodes.size();
                clock_t sim_start = clock();
                StepSimulation(current_wave);
                clock_t sim_tm = clock() - sim_start;
                total_tm += sim_tm;

                time_passed += dt;

                // Zapisanie stanu kinematycznego obiektów po upływie czasu trwania pojedynczego okna emisji
                if (time_passed / dt >= (window_ms / 1000.0f) / dt && rewind_punkt)
                {
                    Mic.rewind_point = vec3f(Mic.mic_x, Mic.mic_y, Mic.mic_z);
                    Mic.rewind_vel = Mic.mic_velocity;
                    source.rewind_point = vec3f(source.src_x, source.src_y, source.src_z);
                    source.rewind_vel = source.velocity;
                    rewind_punkt = false;
                }
            }

            last_physics_time = PushTime(total_tm, physics_times, PHYSICS_TIMES_KEPT, physics_times_index);
            total_physics_time += last_physics_time;
            last_vertices_per_second = total_vertices / last_physics_time;
            vertex_times_index = (vertex_times_index + 1) % VERTICES_PER_SEC_KEPT;
        }

        // Renderowanie sceny 3D (zbiornik, pofalowane dno, mikrofon oraz źródło dźwięku)
        clock_t render_start = clock();

        RenderPool(cameraPos, tank.dims);
        RenderTankBottom(tank);

        updatePositionsFor(Mic.verts, gMicGL);
        RenderMicrophone(Mic, gMicGL);

        RenderSource(source, gSrcGL);
        updatePositionsFor(source.verts, gSrcGL);

        clock_t render_tm = clock() - render_start;
        last_render_time = PushTime(render_tm, render_times, RENDER_TIMES_KEPT, render_times_index);
        total_render_time += last_render_time;

        glfwPollEvents();
        DrawGUI();
        glfwSwapBuffers(window);

        clock_t frame_tm = clock() - frame_start;
        last_frame_time = (double)frame_tm / (double)CLOCKS_PER_SEC;
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwTerminate();
    return 0;
}
