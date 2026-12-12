/**
 * @file constants.hpp
 * @brief Ścieżki plików wejściowych i wyjściowych symulacji akustycznej.
 *
 * Przechowuje domyślne lokalizacje plików CSV wykorzystywanych przez główną
 * pętlę aplikacji (main.cpp) do wczytywania sygnału źródłowego oraz zapisu
 * przebiegu zarejestrowanego przez wirtualny mikrofon.
 */

#pragma once

#include "hmain.hpp"

 /// Ścieżka do wejściowego pliku CSV z próbkami sygnału źródłowego (kolumny: czas, amplituda).
inline std::string file = "data/kryzys.csv";

/// Ścieżka do wyjściowego pliku CSV, w którym zapisywany jest sygnał odebrany przez mikrofon.
inline std::string write_file = "output/kryzys_out.csv";