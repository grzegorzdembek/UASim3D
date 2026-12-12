/**
 * @file hmain.hpp
 * @brief Główny plik nagłówkowy warstwy aplikacji (tzw. nagłówek zbiorczy).
 *
 * Skupia w jednym miejscu wszystkie zależności zewnętrzne (GLEW, GLFW, GLM,
 * Dear ImGui), bibliotekę standardową C++ oraz autorskie moduły silnika
 * symulacji (RedCppLib, UASimLib) i warstwy wizualizacji (render.hpp).
 * Dołączany bezpośrednio przez main.cpp oraz nagłówki aplikacji.
 */

#pragma once

 // ============================================================================
 // Biblioteki graficzne i matematyczne (OpenGL, GLFW, GLM)
 // Uwaga: <GL/glew.h> musi być dołączony przed <GLFW/glfw3.h>.
 // ============================================================================

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

// ============================================================================
// Biblioteka standardowa C++
// ============================================================================

#include <thread>
#include <algorithm>
#include <iostream>
#include <vector>
#include <cmath>
#include <unordered_map>
#include <fstream>
#include <string>
#include <iomanip>
#include <sstream>
#include <cctype>
#include <memory>
#include <filesystem>

// ============================================================================
// Interfejs użytkownika (Dear ImGui)
// ============================================================================

/// Wyłącza zależności od serwera okien X11 w backendzie ImGui dla GLFW.
#define IMGUI_IMPL_GLFW_DISABLE_X11 1

#include "imgui/imgui.h"
#include "imgui/imgui_impl_glfw.h"
#include "imgui/imgui_impl_opengl3.h"

// ============================================================================
// Autorskie moduły silnika fizycznego oraz warstwy aplikacji
// ============================================================================

#include "UASimLib/RedCppLib/RedCppLib.hpp"

/// Udostępnia klasę/makro asercji z biblioteki pomocniczej RedCppLib w przestrzeni globalnej.
using Red::_Assertion;

#include "UASimLib/UASimLib.hpp"
#include "constants.hpp"
#include "globals.hpp"
#include "render.hpp"