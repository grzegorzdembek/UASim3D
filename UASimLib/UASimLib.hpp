/**
 * @file UASimLib.hpp
 * @brief Główny plik nagłówkowy biblioteki symulacji akustycznej (Underwater Acoustic Simulation Library).
 *
 * Agreguje wszystkie podmoduły silnika fizycznego i geometrycznego w ścisłej
 * kolejności wynikającej z zależności między typami:
 *   1. Biblioteka bazowa RedCppLib oraz podstawowe typy danych i stałe fizyczne.
 *   2. Materiały i obiekty kolizyjne (środowisko odbijające/pochłaniające falę).
 *   3. Geometria trójwymiarowa (siatki triangulacyjne, podział ikosfery).
 *   4. Model czoła fali akustycznej (Wave).
 *   5. Wirtualny mikrofon rejestrujący zdarzenia przecięcia z falą (Microphone).
 *   6. Geometria zbiornika wodnego wraz z ukształtowaniem dna (WaterTank).
 *   7. Silnik obliczeń fizycznych i propagacji (physics.hpp).
 */

#pragma once

 // ============================================================================
 // Biblioteka standardowa C++ oraz aliasy inteligentnych wskaźników
 // ============================================================================

#include <vector>
#include <memory>
#include <string>
#include <cmath>
#include <iostream>
#include <fstream>
#include <algorithm>

using std::shared_ptr;
using std::make_shared;

// ============================================================================
// Biblioteka narzędziowa RedCppLib i podstawowe typy wektorowe
// ============================================================================

#include "RedCppLib/RedCppLib.hpp"

using Red::vec2f;
using Red::vec3f;
using Red::vec3i;

// ============================================================================
// Struktury danych oraz stałe fizyczne ośrodka
// ============================================================================

#include "datatypes.hpp"
#include "UASimConstants.hpp"

// ============================================================================
// 1. Materiały oraz obiekty kolizyjne
// ============================================================================

#include "CollisionMaterials/CollisionMaterial.hpp"
#include "CollisionMaterials/CollisionNullMaterial.hpp"
#include "CollisionObjects/CollisionObject.hpp"
#include "CollisionObjects/CollisionBox.hpp"
#include "CollisionObjects/CollisionHeightmap.hpp"

// ============================================================================
// 2. Geometria i dyskretyzacja powierzchni
// ============================================================================

#include "geometry.hpp"

// ============================================================================
// 3. Reprezentacja czoła fali akustycznej
// ============================================================================

#include "wave.hpp"

// ============================================================================
// 4. Odbiornik akustyczny (wirtualny mikrofon)
// ============================================================================

#include "microphone.hpp"

// ============================================================================
// 5. Zbiornik wodny i geometria dna
// ============================================================================

#include "WaterTank.hpp"

// ============================================================================
// 6. Główny silnik kroków fizycznych i obsługi odbić
// ============================================================================

#include "physics.hpp"