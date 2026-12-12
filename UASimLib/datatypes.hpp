/**
 * @file datatypes.hpp
 * @brief Podstawowe struktury danych wykorzystywane w silniku symulacji i renderowaniu.
 *
 * Definiuje reprezentację elementarnego promienia/węzła siatki falowej (`ray`),
 * rekordy trafień w mikrofon (`EchoHit`, `MicSample`), pakiety czasowe sygnału
 * wejściowego (`WindowPacket`), opis źródła dźwięku (`SoundSource`), wymiary
 * brył (`Cuboid_dimensions`), wyniki testów kolizji (`ray_collision`) oraz
 * deskryptory buforów OpenGL (`MeshGL`, `Triangle`).
 */

#pragma once

#include "UASimLib.hpp"

 // ============================================================================
 // Rejestracja sygnału akustycznego i pakiety okien czasowych
 // ============================================================================

 /// Pojedyncze zdarzenie przecięcia elementu czoła fali z wirtualnym mikrofonem.
struct EchoHit
{
    /// Czas początku okna/przedziału rejestracji trafienia [s].
    float T = 0.f;

    /// Czas końca okna/przedziału rejestracji trafienia [s].
    float T2 = 0.f;

    /// Energia akustyczna niesiona przez węzeł fali w chwili trafienia.
    float energy = 0.f;

    /// Współczynnik przesunięcia częstotliwości (efekt Dopplera) w chwili trafienia.
    float doppler = 1.f;

    /// Liczba odbić fali od granic zbiornika i przeszkód przed dotarciem do mikrofonu.
    int bounces = 0;

    /// Znormalizowany wektor kierunku propagacji fali w chwili uderzenia w mikrofon.
    vec3f dir_in = { 0, 0, 1 };
};

/// Pakiet próbek sygnału wejściowego wydzielony dla pojedynczego okna emisji.
struct WindowPacket
{
    /// Czas rozpoczęcia emisji danego okna w skali całego pliku wejściowego [s].
    float tEmit = 0.0f;

    /// Maksymalna wartość bezwzględna amplitudy w oknie (wykorzystywana do progowania słabych węzłów).
    float amplitude = 0.0f;

    /// Czasy poszczególnych próbek względem początku okna `tEmit` [s].
    std::vector<float> times;

    /// Wartości próbek sygnału wejściowego odpowiadające znacznikom w wektorze `times`.
    std::vector<float> values;
};

/// Pojedyncza skwantowana próbka sygnału akustycznego zarejestrowana przez mikrofon.
struct MicSample
{
    /// Znacznik czasu próbki na osi czasu odbiornika [s].
    float t;

    /// Zarejestrowana wartość ciśnienia / amplitudy fali akustycznej.
    float value;
};

// ============================================================================
// Reprezentacja czoła fali, źródła dźwięku oraz kolizji
// ============================================================================

/// Pojedynczy węzeł siatki czoła fali (elementarny promień akustyczny).
struct ray
{
    /// Aktualne położenie węzła w przestrzeni 3D [m].
    vec3f position = { 0, 0, 0 };

    /// Wektor prędkości propagacji węzła (kierunek jednostkowy * SOUND_V) [m/s].
    vec3f velocity = { 0, 0, 0 };

    /// Aktualna energia (amplituda) niesiona przez węzeł fali.
    float energy = 0.0f;

    /// Licznik odbić węzła od ścian zbiornika, dna, lustra wody lub przeszkód.
    uint8_t bounces = 0;

    /// Czas symulacji, w którym węzeł został wyemitowany ze źródła [s].
    float tEmit = 0.0f;

    /// Indeks wierzchołka bazowej ikosfery (identyfikator ziarna emisji).
    int seedId = -1;

    /// Czas symulacji, do którego zablokowana jest ponowna rejestracja trafienia przez ten węzeł [s].
    float suppressUntilT = -1e30f;

    /// Skumulowany współczynnik efektu Dopplera wynikający z ruchu źródła, przeszkód i mikrofonu.
    float doppler = 1.0f;
};

/// Model fizyczny i geometryczny źródła dźwięku w wodzie.
struct SoundSource
{
    /// Bieżąca współrzędna X źródła w przestrzeni 3D [m].
    float src_x = 0;

    /// Bieżąca współrzędna Y źródła w przestrzeni 3D [m].
    float src_y = 0;

    /// Bieżąca współrzędna Z źródła w przestrzeni 3D [m].
    float src_z = 0;

    /// Wektor prędkości przemieszczania się źródła w wodzie [m/s].
    vec3f velocity = vec3f(0.0f, 0, 0);

    /// Zapamiętana pozycja źródła na końcu okna emisji (punkt startowy kolejnego okna) [m].
    vec3f rewind_point = vec3f(src_x, src_y, src_z);

    /// Zapamiętana prędkość źródła na końcu okna emisji [m/s].
    vec3f rewind_vel = vec3f(0.0f, 0.0f, 0.0f);

    /// Wierzchołki sferycznej siatki reprezentującej geometrię źródła.
    std::vector<ray> verts;

    /// Promień sfery źródła dźwięku [m].
    float radius = 0.02f;
};

/// Wynik testu przecięcia pojedynczego promienia z obiektem kolizyjnym.
struct ray_collision
{
    /// Określa, czy w bieżącym kroku czasowym doszło do przecięcia z powierzchnią.
    bool has_collided;

    /// Określa, czy materiał przeszkody wprowadza opóźnienie czasowe odbicia.
    bool has_delay;

    /// Identyfikator/indeks trafionej ściany lub powierzchni obiektu.
    int surface;

    /// Lokalne współrzędne punktu trafienia na powierzchni (np. do próbkowania mapy).
    vec2f surface_coordinates;

    /// Punkt kolizji w globalnym układzie współrzędnych 3D [m].
    vec3f collision_point;

    /// Wektor normalny powierzchni w punkcie kolizji.
    vec3f collision_normal;

    /// Pozycja wyjściowa promienia po odbiciu lub przejściu przez granicę ośrodków [m].
    vec3f exit_position;

    /// Wektor kierunku propagacji promienia po odbiciu.
    vec3f exit_vector;

    /// Energia promienia po uwzględnieniu współczynnika odbicia/tłumienia materiału.
    float exit_energy;

    /// Opóźnienie czasowe wprowadzone przez kontakt z powierzchnią [s].
    float exit_delay;
};

// ============================================================================
// Geometria prostopadłościanów oraz struktury renderowania OpenGL
// ============================================================================

/// Wymiary oraz położenie bryły prostopadłościennej (np. zbiornika lub przeszkody).
struct Cuboid_dimensions
{
    /// Szerokość bryły (wymiar wzdłuż osi X) [m].
    float width = 0.0f;

    /// Wysokość bryły (wymiar wzdłuż osi Y) [m].
    float height = 0.0f;

    /// Głębokość bryły (wymiar wzdłuż osi Z) [m].
    float depth = 0.0f;

    /// Przesunięcie środka/punktu odniesienia wzdłuż osi X [m].
    float x_offset = 0.0f;

    /// Przesunięcie środka/punktu odniesienia wzdłuż osi Y [m].
    float y_offset = 0.0f;

    /// Przesunięcie środka/punktu odniesienia wzdłuż osi Z [m].
    float z_offset = 0.0f;
};

/// Indeksy trzech wierzchołków tworzących pojedynczy trójkąt siatki.
struct Triangle
{
    int indices[3];
};

/// Deskryptor buforów wierzchołków i indeksów obiektu renderowanego w OpenGL.
struct MeshGL
{
    /// Identyfikator bufora wierzchołków (Vertex Buffer Object).
    GLuint vbo = 0;

    /// Identyfikator bufora indeksów (Index Buffer Object).
    GLuint ibo = 0;

    /// Liczba indeksów wierzchołków do narysowania.
    GLsizei indexCount = 0;

    /// Flaga wskazująca, czy dane w buforze są dynamicznie aktualizowane w każdej klatce.
    bool dynamic = false;
};