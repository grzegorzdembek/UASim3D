/**
 * @file RedCppLib.hpp
 * @brief Główny plik nagłówkowy autorskiej biblioteki narzędziowej RedCppLib.
 *
 * Dostarcza niskopoziomowe prymitywy wykorzystywane przez silnik UASimLib:
 * makra pomocnicze, aliasy typów, obsługę asercji (Assert.hpp), algebrę
 * wektorową 2D/3D (vec.hpp), kontenery danych (Containers.hpp) oraz pulę
 * wątków do obliczeń równoległych (ThreadPool.hpp). Wszystkie elementy
 * biblioteki zamknięte są w przestrzeni nazw Red.
 */

#pragma once

 // ============================================================================
 // Nagłówki biblioteki standardowej C i C++
 // ============================================================================

#include <stdio.h>
#include <locale>
#include <math.h>
#include <string.h>
#include <vector>
#include <string>
#include <map>
#include <deque>
#include <functional>
#include <cstring>
#include <atomic>
#include <unordered_map>
#include <memory>
#include <malloc.h>
#include <thread>
#include <any>
#include <mutex>
#include <optional>
#include <queue>
#include <list>
#include <condition_variable>
#include <concepts>
#include <cstddef>
#include <type_traits>

#if __cpp_exceptions
#include <exception>
#endif

// ============================================================================
// Makra wyrównania pamięci, obsługi tablic oraz przestrzeni nazw
// ============================================================================

/// Atrybut kompilatora wymuszający upakowanie pól struktury bez wyrównania (paddingu).
#define PACK __attribute__ ((packed))

#if USE_PACKED
    /// Aktywuje upakowanie struktur w pamięci, gdy zdefiniowano USE_PACKED.
#define RED_PACK PACK
#else
    /// Domyślnie pozostawia standardowe wyrównanie pamięci kompilatora.
#define RED_PACK
#endif

/// Zwraca liczbę elementów statycznej tablicy w języku C/C++.
#define ArraySize(a) (sizeof(a) / sizeof(a[0]))

#ifndef byte
    /// Alias bajtu (8-bitowej liczby całkowitej bez znaku), chroniony przed kolizją z nagłówkami Windows.
using byte = uint8_t;
#endif

/// Otwiera przestrzeń nazw biblioteki RedCppLib.
#define BEGIN_RED_NAMESPACE namespace Red {

/// Zamyka przestrzeń nazw biblioteki RedCppLib.
#define END_RED_NAMESPACE }

// ============================================================================
// Moduły biblioteki RedCppLib
// ============================================================================

#include "Assert.hpp"
#include "vec.hpp"
#include "Containers.hpp"
#include "ThreadPool.hpp"