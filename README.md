# UASim3D

**UASim3D** (*Underwater Acoustic Simulator 3D*) to trójwymiarowy symulator propagacji fal akustycznych w środowisku podwodnym napisany w języku C++, wyposażony w wizualizację 3D w czasie rzeczywistym (OpenGL) oraz interaktywny panel sterowania (Dear ImGui).

Projekt umożliwia numeryczne modelowanie rozchodzenia się sygnałów akustycznych wewnątrz zbiornika wodnego — z uwzględnieniem odbić wielokrotnych od ścian basenu, lustra wody, pofalowanego dna (mapy batymetrycznej) oraz przeszkód, tłumienia geometrycznego, efektu Dopplera dla ruchomego źródła i hydrofonu, a także eksportu zarejestrowanego przebiegu czasowego do pliku CSV.

---

## Główne funkcjonalności

* **Trójwymiarowa propagacja czoła fali:** dyskretyzacja czoła fali w postaci geodezyjnej siatki trójkątów (ikosfery) rozszerzającej się radialnie z prędkością dźwięku w wodzie ($c = 1440\text{ m/s}$).
* **Adaptacyjne zagęszczanie i przycinanie siatki:** wielowątkowy podział zbyt dużych trójkątów (`refineIcosahedron_chunked_mt`) oraz automatyczne usuwanie węzłów, których energia spadła poniżej zadanego progu (`pruneSlowNodes`).
* **Modelowanie zbiornika wodnego i batymetrii (`WaterTank`):**
  * konfiguracja wymiarów basenu i jego przesunięcia w przestrzeni,
  * wybór trybu dna w czasie rzeczywistym: płaskie dno (`BOTTOM_FLAT`), analitycznie pofalowane dno (`BOTTOM_TEST` oparte na `CollisionHeightmap` z interpolacją dwuliniową wysokości i wektorów normalnych) oraz miejsce pod własne dane batymetryczne (`BOTTOM_CUSTOM`),
  * ciągła detekcja kolizji (CCD) promieni z nieregularnym dnem oraz zróżnicowane tłumienie energii przy odbiciach (ściany boczne i dno: $50\%$, lustro wody: $30\%$).
* **Obsługa przeszkód i materiałów akustycznych:** wsparcie dla zorientowanych brył prostopadłościennych (`CollisionBox` z rotacją Eulera) oraz przypisywania indywidualnych materiałów powierzchniowych (`CollisionMaterial`).
* **Kinematyka i efekt Dopplera:** niezależny ruch źródła dźwięku i sferycznego hydrofonu (`Microphone`) z uwzględnieniem rozciągania/ściskania osi czasu odbieranych okien sygnału, korelacji ciągłych odbić między oknami oraz zapisu próbek wyjściowych do pliku CSV.
* **Wizualizacja 3D i panel kontrolny ImGui:** podgląd sceny z sortowaniem przezroczystych ścian basenu, edycja parametrów na żywo oraz podgląd statystyk wydajności (FPS, czas obliczeń fizycznych, czas renderowania, liczba aktywnych wierzchołków).

---

## Architektura projektu

```text
UASim3D/
├── main_2.cpp                  # Punkt wejścia, pętla główna GLFW/OpenGL, obsługa CSV i ImGui
├── hmain.hpp                   # Wspólne nagłówki zależności (GLEW, GLFW, GLM, ImGui, UASimLib)
├── render.hpp                  # Renderowanie sceny 3D oraz zarządzanie buforami GPU (VBO/IBO)
├── UASimLib/                   # Główny silnik symulacji akustycznej
│   ├── UASimLib.hpp            # Główny nagłówek zbiorczy biblioteki
│   ├── definitions.hpp         # Stałe fizyczne i parametry konfiguracyjne symulacji
│   ├── datatypes.hpp           # Struktury danych (ray, Triangle, WindowPacket, EchoHit, MicSample)
│   ├── utilities.hpp           # Funkcje geometryczne, budowa ikosfery i kwantyzacja czasu
│   ├── wave.hpp                # Klasa Wave (siatka czoła fali, podział wielowątkowy, pruning)
│   ├── physics.hpp             # Krok fizyczny updatePhysics, detekcja na mikrofonie, Doppler
│   ├── WaterTank.hpp           # Klasa WaterTank (granice zbiornika, tryby dna, odbicia)
│   ├── microphone.hpp          # Klasa Microphone (hydrofon, bufory korelacji i próbek CSV)
│   ├── CollisionMaterials/     # Interfejs i implementacje materiałów powierzchniowych
│   │   ├── CollisionMaterial.hpp
│   │   └── CollisionNullMaterial.hpp
│   └── CollisionObjects/       # Obiekty kolizyjne w środowisku wodnym
│       ├── CollisionObject.hpp
│       ├── CollisionBox.hpp
│       └── CollisionHeightmap.hpp
├── RedCppLib/                  # Wewnętrzna biblioteka narzędziowa (wektory, macierze, ThreadPool)
├── data/                       # Wejściowe pliki sygnałów akustycznych (CSV)
└── output/                     # Wyjściowe przebiegi zarejestrowane przez hydrofon (CSV)
```

---

## Model fizyczny i potok obliczeniowy

1. **Okienkowanie sygnału wejściowego (`loadCsvSimple`):** wejściowy szereg czasowy `(time, value)` dzielony jest na kolejne okna emisji o zadanej długości (`window_ms`), dla których wyznaczana jest szczytowa amplituda oraz czas emisji `tEmit`.
2. **Emisja i propagacja czoła fali (`Wave::Begin`):** dla każdego okna wokół aktualnej pozycji źródła generowana jest geodezyjna ikosfera węzłów (`ray`), które przemieszczają się w krokach `dt` ze stałą prędkością dźwięku $c = 1440\text{ m/s}$ oraz podlegają tłumieniu geometrycznemu proporcjonalnemu do przebytej drogi ($1/r$).
3. **Odbicia od granic zbiornika i dna (`WaterTank`):** węzły przecinające ściany boczne, lustro wody lub siatkę wysokości `CollisionHeightmap` ulegają odbiciu wektorowemu zgodnie z lokalną normalną powierzchni oraz tracą określoną część energii.
4. **Detekcja na hydrofonie i efekt Dopplera (`updatePhysics`, `touchesMicrophonePoint`):** gdy trójkąt czoła fali przecina sferę mikrofonu, wyznaczany jest czas nadejścia początku okna $T$ oraz czas jego zakończenia $T_2$ skorygowany o rzut prędkości mikrofonu i źródła. Sąsiednie węzły tego samego frontu są czasowo wygaszane (`suppressUntilT`), aby uniknąć wielokrotnej rejestracji tego samego echa.
5. **Korelacja między oknami i zapis do CSV (`pick_prev_hit`, `retime_echo`, `writeMicCsv`):** kolejne okna tego samego echa są dopasowywane względem liczby odbić, kierunku padania i energii, próbkowane na równomiernej siatce czasowej $1/f_p$ i zapisywane do pliku wyjściowego CSV.

---

## Sterowanie w aplikacji

* **Kamera 3D:**
  * `W` / `S` — przesunięcie kamery w górę / w dół,
  * `A` / `D` — przesunięcie kamery w lewo / w prawo,
  * **Prawy przycisk myszy (przytrzymanie) + ruch myszą** — obrót kamery,
  * **Kółko myszy (Scroll)** — przybliżanie i oddalanie widoku.
* **Panele Dear ImGui:**
  * **Start/Stop** — uruchamianie i wstrzymywanie obliczeń fizycznych,
  * **Parametry** — modyfikacja położenia i prędkości mikrofonu oraz źródła dźwięku, wybór typu dna (`0: Bazowe`, `1: Testowe pofalowane dno`, `2: Wlasne dane`) oraz wymiarów zbiornika,
  * **Performance** — podgląd liczby klatek na sekundę (FPS), liczby kroków fizyki na klatkę (`Steps per frame`), liczby aktywnych węzłów siatki oraz średnich czasów obliczeń.

---

## Słowniczek kluczowych klas i struktur

| Nazwa | Lokalizacja | Opis |
| :--- | :--- | :--- |
| **`Wave`** | `UASimLib/wave.hpp` | Reprezentuje czoło fali akustycznej jako dynamiczną siatkę trójkątów; realizuje wielowątkowe zagęszczanie siatki oraz wygaszanie słabych węzłów. |
| **`WaterTank`** | `UASimLib/WaterTank.hpp` | Modeluje prostopadłościenny zbiornik wodny, zarządza trybami geometrii dna, utrzymuje źródło i mikrofon w granicach akwenu oraz obsługuje odbicia promieni. |
| **`Microphone`** | `UASimLib/microphone.hpp` | Wirtualny hydrofon rejestrujący przejścia czoła fali, przechowujący bufory korelacji między oknami (`gPrevHits`, `gCurrHits`) oraz próbki wyjściowe (`gMicEvents`). |
| **`CollisionHeightmap`** | `UASimLib/CollisionObjects/CollisionHeightmap.hpp` | Regularna siatka wysokości 2D z interpolacją dwuliniową rzędnych i wektorów normalnych, modelująca pofalowane dno zbiornika. |
| **`CollisionBox`** | `UASimLib/CollisionObjects/CollisionBox.hpp` | Zorientowana w 3D przeszkoda prostopadłościenna (OBB) z rotacją Eulera i obsługą osobnych materiałów dla każdej z 6 ścian. |
| **`CollisionMaterial`** | `UASimLib/CollisionMaterials/CollisionMaterial.hpp` | Abstrakcyjny interfejs materiału powierzchniowego określający zachowanie fali podczas kolizji (domyślna implementacja: `CollisionNullMaterial`). |
| **`ray`** | `UASimLib/datatypes.hpp` | Pojedynczy węzeł (promień) czoła fali przechowujący położenie, wektor prędkości, energię, czas emisji, liczbę odbić oraz współczynnik Dopplera. |
| **`WindowPacket`** | `UASimLib/datatypes.hpp` | Paczka próbek pojedynczego okna czasowego sygnału wejściowego wraz z czasem emisji `tEmit` i amplitudą szczytową. |
| **`ThreadPool`** | `RedCppLib/` | Wielowątkowa pula wątków wykorzystywana do równoległego podziału trójkątów siatki czoła fali. |

---

## Wymagania

* **System operacyjny:** Windows
* **Środowisko:** Visual Studio z zainstalowanym pakietem „Programowanie aplikacji klasycznych w języku C++” (*Desktop development with C++*).
* **Git:** Zainstalowany klient Git.

---

## Uruchomienie projektu

1. **Klonowanie repozytorium (`git clone`):**
   Otwórz terminal w katalogu, w którym chcesz zapisać projekt, i wpisz poniższe polecenie:
   ```bash
   git clone [https://github.com/grzegorzdembek/UASim3D.git](https://github.com/grzegorzdembek/UASim3D.git)
   ```

2. **Otwarcie projektu:**
   Przejdź do pobranego folderu i uruchom plik `UASim3D.sln`.

3. **Konfiguracja kompilacji:**
   Na górnym pasku narzędzi w Visual Studio upewnij się, że wybrane są następujące ustawienia:
   * Konfiguracja rozwiązania: **`Release`**
   * Platforma rozwiązania: **`x64`**

4. **Budowanie i uruchamianie:**
   * Naciśnij **Ctrl + Shift + B** (lub wybierz `Kompilacja -> Kompiluj rozwiązanie` z górnego menu), aby skompilować projekt.
   * Naciśnij **F5** (lub zielony przycisk „Lokalny debuger systemu Windows”), aby uruchomić aplikację.

---

## Praca z repozytorium (Git Workflow)

Aby uniknąć konfliktów w kodzie, **nie pracujemy bezpośrednio na gałęzi `main`**. Każda nowa funkcjonalność lub poprawka powinna być dodawana na osobnej, dedykowanej gałęzi.

### 1. Rozpoczęcie pracy (aktualizacja)
Zanim zaczniesz pisać kod, upewnij się, że masz najnowszą wersję projektu:
```bash
git checkout main
git pull
```

### 2. Utworzenie nowej gałęzi (Branch)
Utwórz nową gałąź i nadaj jej nazwę związaną z zadaniem, nad którym będziesz pracować:
```bash
git checkout -b nazwa-twojego-zadania
```

### 3. Zapisywanie zmian (Commit)
Gdy napiszesz kod i chcesz zapisać go w historii repozytorium:
```bash
# Dodaj wszystkie zmodyfikowane pliki do poczekalni (staging area):
git add .

# Zapisz zmiany wraz z krótkim opisem:
git commit -m "Krótki, czytelny opis wprowadzonych zmian"
```

### 4. Wysłanie zmian na serwer (Push)
Gdy wypychasz nową gałąź na GitHub po raz pierwszy, użyj poniższego polecenia (flaga `-u` powiąże lokalną gałąź z jej odpowiednikiem na serwerze):
```bash
git push -u origin nazwa-twojego-zadania
```
*Przy kolejnych zmianach na tej samej gałęzi wystarczy samo polecenie `git push`.*

### 5. Zakończenie pracy (Pull Request)
Po wysłaniu zmian przejdź na stronę repozytorium w serwisie GitHub. Pojawi się przycisk **„Compare & pull request”** — kliknij go, aby przesłać swój kod do przeglądu (*code review*).