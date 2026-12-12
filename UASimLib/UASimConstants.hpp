/**
 * @file UASimConstants.hpp
 * @brief Podstawowe stałe fizyczne i parametry początkowe propagacji fali w wodzie.
 *
 * Definiuje prędkość dźwięku w ośrodku wodnym, promień początkowy czoła fali,
 * próg odcięcia dla tłumienia geometrycznego w polu bliskim oraz licznik
 * kolejności odbić fali.
 */

#pragma once

#include "UASimLib.hpp"

 // ============================================================================
 // Stałe fizyczne ośrodka i propagacji fali
 // ============================================================================

 /// Minimalny promień odcięcia dla tłumienia geometrycznego w polu bliskim [m].
 /// Zapobiega dzieleniu przez zero i niefizycznemu wzrostowi amplitudy (osopliwości 1/r)
 /// w bezpośrednim sąsiedztwie punktowego źródła dźwięku (r_0 = 0.1 mm).
constexpr float R0_ATTEN = 0.0001f;

/// Prędkość rozchodzenia się fali akustycznej w wodzie [m/s].
constexpr float SOUND_V = 1440.0f / 1.0f;

/// Domyślny promień początkowy sferycznego czoła fali w chwili emisji ze źródła [m].
constexpr float DEFAULT_INITIAL_WAVE_RADIUS = 0.02f;

// ============================================================================
// Zmienne stanu propagacji
// ============================================================================

/// Licznik bieżącego rzędu odbicia fali w ramach aktualnie symulowanego okna czasowego
/// (0 oznacza falę bezpośrednią biegnącą prosto ze źródła, 1 — po pierwszym odbiciu itd.).
inline int ktore_odbicie = 0;