/**
 * @file globals.hpp
 * @brief Globalne parametry numeryczne, stan okien czasowych oraz bufory telemetryczne.
 *
 * Definiuje współdzielone zmienne sterujące krokiem czasowym symulacji, podziałem
 * sygnału na okna emisji, synchronizacją pozycji obiektów między oknami oraz
 * pomiarem wydajności obliczeń fizycznych i renderowania w interfejsie ImGui.
 */

#pragma once

#include "hmain.hpp"

 // ============================================================================
 // Parametry dyskretyzacji czasowej i okien emisji
 // ============================================================================

 /// Odwrotność częstotliwości próbkowania wyjściowego (1 / f_p) [s].
 /// Określa krok czasowy (1 us, czyli f_p = 1 MHz), z jakim interpolowane i kwantyzowane
 /// są próbki sygnału rejestrowanego przez mikrofon przed zapisem do pliku CSV.
inline float inv_fp = 1 / 1000000.0f;

/// Krok czasowy całkowania numerycznego fizyki fali (10 us) [s].
/// Decyduje o dokładności propagacji frontu falowego oraz szybkości postępu symulacji.
inline float dt = 1 / 100000.0f;

/// Pakiety próbek sygnału wejściowego podzielone na kolejne okna czasowe (o długości window_ms).
inline std::vector<WindowPacket> gWinPackets;

/// Maksymalna liczba okien czasowych sygnału przetwarzanych podczas jednej symulacji.
inline int windows_number = 10;

/// Flaga synchronizacji stanu (pozycji i prędkości) źródła oraz mikrofonu między oknami.
/// Zapewnia, że po wygaszeniu fali z bieżącego okna kolejne okno wystartuje z punktu
/// w czasie odpowiadającego zakończeniu poprzedniego okna emisji.
inline bool rewind_punkt = false;

/// Liczba kroków symulacji fizycznej (StepSimulation) wykonywanych na jedną klatkę obrazu.
inline int steps_per_frame = 1;

// ============================================================================
// Pomiar wydajności i statystyki (wyświetlane w oknie "Performance" w ImGui)
// ============================================================================

/// Czas renderowania ostatniej klatki obrazu [s].
inline double last_render_time = 0;

/// Czas obliczeń fizycznych w ostatniej klatce [s].
inline double last_physics_time = 0;

/// Całkowity czas trwania ostatniej klatki (fizyka + renderowanie + obsługa zdarzeń) [s].
inline double last_frame_time = 0;

/// Skumulowany czas poświęcony na renderowanie od startu programu [s].
inline double total_render_time = 0;

/// Skumulowany czas poświęcony na obliczenia fizyczne od startu programu [s].
inline double total_physics_time = 0;

/// Chwilowa przepustowość obliczeń fizycznych wyrażona w liczbie wierzchołków siatki na sekundę [1/s].
inline double last_vertices_per_second = 0;

/// Maksymalna zanotowana średnia przepustowość wierzchołków na sekundę [1/s].
inline double vertices_per_sec_avg_max = 0;

// ============================================================================
// Bufory kołowe do wyliczania średnich kroczących wydajności
// ============================================================================

/// Rozmiar bufora kołowego przechowującego czasy renderowania ostatnich klatek.
constexpr int RENDER_TIMES_KEPT = 60;

/// Bieżący indeks zapisu w buforze render_times.
inline int render_times_index = 0;

/// Historia czasów renderowania z ostatnich RENDER_TIMES_KEPT klatek [s].
inline double render_times[RENDER_TIMES_KEPT];

/// Rozmiar bufora kołowego przechowującego czasy obliczeń fizycznych.
constexpr int PHYSICS_TIMES_KEPT = 60;

/// Bieżący indeks zapisu w buforze physics_times.
inline int physics_times_index = 0;

/// Historia czasów obliczeń fizycznych z ostatnich PHYSICS_TIMES_KEPT klatek [s].
inline double physics_times[PHYSICS_TIMES_KEPT];

/// Rozmiar bufora kołowego dla pomiaru przepustowości wierzchołków siatki falowej.
constexpr int VERTICES_PER_SEC_KEPT = 600;

/// Bieżący indeks zapisu w buforze vertex_times.
inline int vertex_times_index = 0;

/// Historia liczby przetwarzanych wierzchołków z ostatnich VERTICES_PER_SEC_KEPT pomiarów.
inline double vertex_times[VERTICES_PER_SEC_KEPT];