/**
 * @file microphone.hpp
 * @brief Model wirtualnego hydrofonu (mikrofonu podwodnego) rejestrującego sygnał akustyczny.
 *
 * Definiuje klasę `Microphone` reprezentującą sferyczny odbiornik poruszający się
 * w wodzie. Przechowuje jego położenie, prędkość, geometrię wizualną oraz bufory
 * zdarzeń przecięcia czoła fali z odbiornikiem (`EchoHit`), z których po interpolacji
 * i kwantyzacji powstaje końcowy zapis próbek (`gMicEvents`).
 */

#pragma once

#include "UASimLib.hpp"

 /// Wirtualny odbiornik akustyczny (hydrofon) rejestrujący przejścia czoła fali w wodzie.
class Microphone
{
public:
    // ========================================================================
    // Parametry geometryczne, położenie i kinematyka mikrofonu
    // ========================================================================

    /// Promień sfery detekcji mikrofonu [m].
    float radius = 0.51f;

    /// Bieżąca współrzędna X mikrofonu w przestrzeni 3D [m].
    float mic_x = 4;

    /// Bieżąca współrzędna Y mikrofonu w przestrzeni 3D [m].
    float mic_y = 0.0;

    /// Bieżąca współrzędna Z mikrofonu w przestrzeni 3D [m].
    float mic_z = 0.0;

    /// Wektor prędkości poruszania się mikrofonu w wodzie [m/s].
    vec3f mic_velocity = vec3f(20.0f, 0.0f, 0.0f);

    /// Zapamiętana pozycja mikrofonu na końcu okna emisji (punkt startowy kolejnego okna) [m].
    vec3f rewind_point = vec3f(mic_x, mic_y, mic_z);

    /// Zapamiętana prędkość mikrofonu na końcu okna emisji [m/s].
    vec3f rewind_vel = mic_velocity;

    /// Wierzchołki sferycznej siatki reprezentującej geometrię mikrofonu w OpenGL.
    std::vector<ray> verts;

    // ========================================================================
    // Bufory korelacji odbić między ramkami oraz wyjściowe próbki sygnału
    // ========================================================================

    /// Pomocniczy bufor par (czas, wartość) z bieżących zdarzeń echa.
    std::vector<std::vector<std::pair<float, float>>> wektor;

    /// Bufory okien czasowych echa z poprzedniej klatki/okna (do łączenia ciągłych odbić).
    std::vector<std::vector<std::pair<float, float>>> wektorPrev;

    /// Bufory okien czasowych echa z bieżącej klatki/okna.
    std::vector<std::vector<std::pair<float, float>>> wektorCurr;

    /// Lista zarejestrowanych trafień fali w poprzednim oraz bieżącym kroku/oknie.
    std::vector<EchoHit> gPrevHits;
    std::vector<EchoHit> gCurrHits;

    /// Znaczniki dopasowania trafień z poprzedniego kroku (zapobiegają wielokrotnemu łączeniu).
    std::vector<char> gPrevTaken;

    /// Indeksy dopasowanych par trafień między kolejnymi krokami symulacji.
    std::vector<int> matches;

    /// Zarejestrowane, skwantowane próbki sygnału wyjściowego gotowe do zapisu w CSV.
    std::vector<MicSample> gMicEvents;

    // ========================================================================
    // Metody rejestracji i czyszczenia zdarzeń akustycznych
    // ========================================================================

    /// Zapisuje pojedynczą próbkę sygnału odebranego w czasie `t_dop` [s] z amplitudą `value`.
    void logMicHit(float t_dop, float value)
    {
        if (t_dop < 0.0f)
        {
            t_dop = 0.0f;
        }
        gMicEvents.push_back({ t_dop, value });
    }

    /// Czyści bufor wszystkich zarejestrowanych próbek wyjściowych mikrofonu.
    void resetMicEvents()
    {
        gMicEvents.clear();
    }

    Microphone()
    {}
};