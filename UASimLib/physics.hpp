/**
 * @file physics.hpp
 * @brief Główny silnik kroków fizycznych, detekcji trafień w mikrofon oraz korelacji okien echa.
 *
 * Zawiera funkcje realizujące:
 *   - interpolację liniową i kwantyzację próbek odebranego echa (`flush_echo_interpolated`),
 *   - dopasowywanie zdarzeń echa między kolejnymi oknami czasowymi (`pick_prev_hit`, `retime_echo`),
 *   - geometryczną detekcję przecięcia siatki czoła fali z mikrofonem (`touchesMicrophonePoint`),
 *   - pojedynczy krok symulacji ruchu obiektów, propagacji fali, odbić, efektu Dopplera
 *     oraz tłumienia wielokrotnych odczytów tego samego frontu (`updatePhysics`).
 */

#pragma once

#include "UASimLib.hpp"

 // ============================================================================
 // Interpolacja, kwantyzacja i łączenie buforów okien echa na mikrofonie
 // ============================================================================

 /// Próbkuje liniowo bufor zdarzeń `(czas, amplituda)` z krokiem `TS_native`,
 /// opcjonalnie kwantyzuje znaczniki czasu do siatki `wave->inv_fp` (zapobiegając duplikatom
 /// oraz lukom większym niż 1 takt) i zapisuje wynikowe próbki w mikrofonie (`Mic.logMicHit`).
inline float flush_echo_interpolated(Microphone& Mic,
    shared_ptr<Wave> wave,
    const std::vector<std::pair<float, float>>& buf,
    float TS_native,
    bool quantize = true)
{
    if (buf.empty())
    {
        return 0;
    }
    if (buf.size() == 1)
    {
        const float t0 = quantize ? q5_inter(wave->inv_fp, buf[0].first) : buf[0].first;
        Mic.logMicHit(t0, buf[0].second);
        return 0;
    }

    const float EPS = TS_native * 1e-3;
    const float STEP = wave->inv_fp;
    const float DUP_E = 0.5f * STEP;
    const float GAP_E = 1.5f * STEP;

    float t_start = buf.front().first;
    float t_end = buf.back().first;

    size_t k = 0;
    float new_T = 0.0f;
    float poprzednie_t = std::numeric_limits<float>::quiet_NaN();

    // Strażnik ciągłości siatki czasowej: wymusza dokładnie jeden krok STEP między kolejnymi próbkami
    auto snap_guard = [&](float t_prop)
        {
            if (!quantize || !std::isfinite(poprzednie_t))
            {
                return t_prop;
            }
            const float dt = t_prop - poprzednie_t;

            if (dt <= DUP_E)
            {
                return poprzednie_t + STEP;
            }
            if (dt >= GAP_E)
            {
                return poprzednie_t + STEP;
            }

            return t_prop;
        };

    for (float tg = t_start; tg <= t_end + 0.5f * TS_native; tg += TS_native)
    {
        tg = q5_inter(wave->inv_fp, tg);
        while (k + 1 < buf.size() && buf[k + 1].first < tg - EPS)
        {
            ++k;
        }

        if (k + 1 >= buf.size())
        {
            const float v_last = buf.back().second;
            const float t_raw = buf.back().first;
            float t_q = quantize ? q5_inter(wave->inv_fp, t_raw) : t_raw;
            t_q = q5_inter(wave->inv_fp, snap_guard(t_q));

            Mic.logMicHit(t_q, v_last);
            poprzednie_t = t_q;
            new_T = t_q;
            break;
        }

        const float ta = buf[k].first;
        const float tb = buf[k + 1].first;
        const float va = buf[k].second;
        const float vb = buf[k + 1].second;

        float v;
        if (std::fabs(tb - ta) <= 1e-12f)
        {
            v = va;
        }
        else if (tg <= ta + EPS)
        {
            v = va;
        }
        else if (tg >= tb - EPS)
        {
            v = vb;
        }
        else
        {
            const float a = (tg - ta) / (tb - ta);
            v = va + a * (vb - va);
        }

        float t_prop = quantize ? q5_inter(wave->inv_fp, tg) : tg;
        float t = q5_inter(wave->inv_fp, snap_guard(t_prop));

        Mic.logMicHit(t, v);
        poprzednie_t = t;
    }

    return new_T;
}

/// Dopasowuje bieżące trafienie `cur` do najlepszego niezajętego kandydata z listy `prev`
/// na podstawie zgodności liczby odbić, kierunku padania (`ang_deg_gate`), różnicy energii
/// (`max_logE`) oraz przewidywanego czasu nadejścia okna. Zwraca indeks dopasowania lub `-1`.
inline int pick_prev_hit(const EchoHit& cur,
    const std::vector<EchoHit>& prev,
    std::vector<char>& prevTaken,
    float dt,
    float ang_deg_gate = 20.f,
    float max_logE = 1.0f)
{
    if (prev.empty())
    {
        return -1;
    }

    const float cos_gate = std::cos(glm::radians(ang_deg_gate));

    int best = -1;
    float bestCost = 1e9f;

    for (int p = 0; p < (int)prev.size(); ++p)
    {
        if (prevTaken.size() != prev.size())
        {
            prevTaken.assign(prev.size(), 0);
        }
        if (prevTaken[p])
        {
            continue;
        }

        const auto& pr = prev[p];

        // Kandydat musi pochodzić z tej samej ścieżki wielokrotnych odbić
        if (pr.bounces != cur.bounces)
        {
            continue;
        }

        // Bramkowanie kątowe: kierunki propagacji fali muszą być zbliżone
        float cosang = vec3f::dot(vec3f::normalized(cur.dir_in), vec3f::normalized(pr.dir_in));
        if (cosang < cos_gate)
        {
            continue;
        }

        // Bramkowanie energetyczne w skali logarytmicznej
        float logE = std::fabs(std::log(std::max(cur.energy, 1e-12f)) - std::log(std::max(pr.energy, 1e-12f)));
        if (logE > max_logE)
        {
            continue;
        }

        // Predykcja czasu rozpoczęcia kolejnego okna na podstawie końca poprzedniego (T2)
        float Tpred = pr.T2 + dt;

        // Ważona funkcja kosztu uwzględniająca czas, kąt, energię oraz współczynnik Dopplera
        float dT = std::fabs(cur.T - Tpred);
        float dang = std::acos(std::clamp(cosang, -1.0f, 1.0f));
        float dD = std::fabs(cur.doppler - pr.doppler);

        float cost = 3.0f * dT + 0.6f * dang + 1.0f * logE + 0.3f * dD;

        if (cost < bestCost)
        {
            bestCost = cost;
            best = p;
        }
    }

    if (best >= 0)
    {
        prevTaken[best] = 1;
    }
    return best;
}

/// Rozciąga lub ściska oś czasu oraz płynnie interpoluje amplitudę próbek w buforze `buf`
/// poprzedniego okna echa tak, aby jego koniec dokładnie przylegał do czasu `newEnd`.
inline void retime_echo(shared_ptr<Wave> wave,
    std::vector<std::pair<float, float>>& buf,
    float newEnd,
    float prevE,
    float currE)
{
    if (buf.size() < 2)
    {
        if (!buf.empty())
        {
            buf.back().first = newEnd;
        }
        return;
    }

    const float t0 = buf.front().first;
    const float t1 = buf.back().first;
    const float den = (t1 - t0);
    if (std::fabs(den) < 1e-12f)
    {
        buf.back().first = newEnd;
        return;
    }

    // Liniowe przeskalowanie znaczników czasowych do nowego przedziału [t0, newEnd]
    const float s = (newEnd - t0) / den;
    int j = 0;
    for (auto& p : buf)
    {
        p.first = t0 + (p.first - t0) * s;
        j++;
    }

    // Wygładzenie przejścia amplitudy między poprzednim a bieżącym oknem emisji
    float invAmpPrev = wave->gWinPackets[wave->gWinIdx - 1].amplitude / prevE;
    float PrevAmp = prevE / wave->gWinPackets[wave->gWinIdx - 1].amplitude;
    float newAmpS = currE / wave->gWinPackets[wave->gWinIdx].amplitude;
    newAmpS = (PrevAmp - newAmpS) / buf.size();

    int i = 0;
    for (auto& p : buf)
    {
        p.second = p.second * invAmpPrev;
        p.second = p.second * (PrevAmp - newAmpS * i);
        i++;
    }
}

// ============================================================================
// Detekcja przecięcia czoła fali z mikrofonem oraz pomocnicze odbicie 1D
// ============================================================================

/// Sprawdza, czy którykolwiek trójkąt siatki czoła fali przylegający do węzła `nodeIndex`
/// przetnie pozycję mikrofonu w bieżącym kroku czasowym `dt` (test odległości od płaszczyzny
/// trójkąta oraz współrzędnych barycentrycznych rzutu).
inline bool touchesMicrophonePoint(float dt, Microphone& Mic, shared_ptr<Wave> wave, int nodeIndex)
{
    const vec3f center{ Mic.mic_x, Mic.mic_y, Mic.mic_z };
    const vec3f& pNode = wave->nodes[nodeIndex].position;

    float maxExtra = wave->gAvgEdgeLen * 1.5f;
    float farR2 = 1440 * dt * 10;
    float buf = vec3f::length(pNode - center);
    if (buf > farR2)
    {
        return false;
    }

    const float soundSpeed = 1440.0f;
    const float maxAdvance = (soundSpeed * dt) * 1.5;

    // Kierunek propagacji wyznaczony z wektora prędkości węzła
    vec3f n_prop = vec3f::normalized(wave->nodes[nodeIndex].velocity);

    for (const auto& tri : wave->triangles)
    {
        if (tri.indices[0] != nodeIndex &&
            tri.indices[1] != nodeIndex &&
            tri.indices[2] != nodeIndex)
        {
            continue;
        }

        const vec3f& a = wave->nodes[tri.indices[0]].position;
        const vec3f& b = wave->nodes[tri.indices[1]].position;
        const vec3f& c = wave->nodes[tri.indices[2]].position;

        // Normalna geometryczna trójkąta
        vec3f ab = b - a;
        vec3f ac = c - a;
        vec3f n = vec3f::cross(ab, ac);
        float n2 = vec3f::dot(n, n);
        if (n2 < 1e-12f)
        {
            continue;
        }

        vec3f n_hat = n / std::sqrt(n2);

        // Uzgodnienie zwrotu normalnej z kierunkiem rozchodzenia się fali
        if (vec3f::dot(n_hat, n_prop) < 0.0f)
        {
            n_hat = -n_hat;
        }

        // Odległość środka mikrofonu od płaszczyzny trójkąta czoła fali
        float s = vec3f::dot(center - a, n_hat);
        if (std::fabs(s) > maxAdvance)
        {
            continue;
        }

        // Rzut ortogonalny mikrofonu na płaszczyznę trójkąta i współrzędne barycentryczne (u, v, w)
        vec3f proj = center - (n_hat * s);
        vec3f v0 = ab;
        vec3f v1 = ac;
        vec3f v2 = proj - a;

        float d00 = vec3f::dot(v0, v0);
        float d01 = vec3f::dot(v0, v1);
        float d11 = vec3f::dot(v1, v1);
        float d20 = vec3f::dot(v2, v0);
        float d21 = vec3f::dot(v2, v1);
        float denom = d00 * d11 - d01 * d01;
        if (std::fabs(denom) < 1e-12f)
        {
            continue;
        }

        float v = (d11 * d20 - d01 * d21) / denom;
        float w = (d00 * d21 - d01 * d20) / denom;
        float u = 1.0f - v - w;

        if (u >= 0.0f && v >= 0.0f && w >= 0.0f)
        {
            return true;
        }
    }

    return false;
}

/// Jednowymiarowe odbicie sprężyste od granic `[minb, maxb]` z minimalnym marginesem `eps = 1 mm`.
inline int bounce1D(float& pos, float& vel, float minb, float maxb)
{
    const float eps = 0.001f;
    if (pos < minb)
    {
        pos = minb + eps;
        vel = -vel;
        return -1;
    }
    else if (pos > maxb)
    {
        pos = maxb - eps;
        vel = -vel;
        return +1;
    }
    return 0;
}

// ============================================================================
// Główny krok fizyczny symulacji
// ============================================================================

/// Wykonuje pojedynczy krok czasowy `dt` symulacji akustycznej:
///   1. Aktualizuje położenie ruchomego mikrofonu i źródła dźwięku oraz utrzymuje je w zbiorniku.
///   2. Przetwarza ciągłe kolizje promieni z pofalowanym dnem (`ProcessRayCollisionsCCD`).
///   3. Przesuwa węzły fali, obsługuje odbicia od płaskich granic i rejestruje trafienia w mikrofon
///      wraz z efektem Dopplera, dopasowaniem między oknami oraz wygaszeniem sąsiednich węzłów.
inline void updatePhysics(float dt,
    float window_ms,
    float time_passed,
    shared_ptr<Wave> wave,
    SoundSource& source,
    Microphone& Mic,
    WaterTank& tank,
    struct Cuboid_dimensions temp_Obstacle)
{
    // 1. Przemieszczenie mikrofonu i źródła dźwięku w kroku czasowym dt
    Mic.mic_x += Mic.mic_velocity.x * dt;
    Mic.mic_y += Mic.mic_velocity.y * dt;
    Mic.mic_z += Mic.mic_velocity.z * dt;

    source.src_x += source.velocity.x * dt;
    source.src_y += source.velocity.y * dt;
    source.src_z += source.velocity.z * dt;

    // 2. Ograniczenie ruchu mikrofonu i źródła do wnętrza zbiornika
    tank.ConstrainRigidBodies(source, Mic);

    // 3. Ciągła detekcja kolizji (CCD) promieni z pofalowanym dnem (CollisionHeightmap)
    tank.ProcessRayCollisionsCCD(dt, time_passed, wave->nodes);

    // 4. Propagacja węzłów fali, odbicia od płaskich granic oraz rejestracja sygnału na mikrofonie
    for (int i = 0; i < (int)wave->nodes.size(); ++i)
    {
        auto& p = wave->nodes[i].position;
        auto& v = wave->nodes[i].velocity;

        // Aktualizacja położenia węzła
        p += v * dt;

        // Odbicia od płaskich ścian bocznych, lustra wody oraz płaskiego dna
        tank.ProcessFlatBoundaryForRay(time_passed, i, wave->nodes[i]);

        bool hitMic = false;
        hitMic = touchesMicrophonePoint(dt, Mic, wave, (int)i);

        if (hitMic)
        {
            float p = wave->nodes[i].energy;
            float r = time_passed * SOUND_V;
            float E = std::abs(wave->nodes[i].energy);
            if (r > 1)
            {
                E = p / (r);
            }

            // Efektywna długość okna pomniejszona o jeden krok próbkowania, aby uniknąć nakładania próbek
            float win_s = window_ms / 1000.0f - (wave->gWinPackets[wave->gWinIdx].times[1] - wave->gWinPackets[wave->gWinIdx].times[0]);
            float T = wave->gWinPackets[wave->gWinIdx].tEmit + time_passed;
            const int wid = wave->gWinIdx;

            // Ignoruj węzeł, jeśli znajduje się w okresie wygaszenia po niedawnej rejestracji tego samego czoła
            if (T <= wave->nodes[i].suppressUntilT)
            {
                continue;
            }

            ktore_odbicie++;

            // Wyznaczenie składowej prędkości mikrofonu wzdłuż kierunku padania fali (efekt Dopplera)
            const vec3f n_hat = vec3f::normalized(wave->nodes[i].velocity);
            const float v_mic_proj = vec3f::dot(Mic.mic_velocity, n_hat);
            float vel_test = vec3f::length(wave->nodes[i].velocity);

            if (r > 1)
            {
                wave->nodes[i].energy = p / (r);
            }

            // Zapis parametrów bieżącego trafienia do korelacji między oknami
            EchoHit curHit;
            curHit.T = T;
            curHit.energy = std::fabs(wave->nodes[i].energy);
            curHit.bounces = wave->nodes[i].bounces;
            curHit.doppler = wave->nodes[i].doppler;
            curHit.dir_in = wave->nodes[i].velocity.normalized();
            int test = -1;

            vec3f micC{ Mic.mic_x, Mic.mic_y, Mic.mic_z };

            // Dopasowanie bieżącego echa do poprzedniego okna i domknięcie jego bufora próbek
            if (wave->gWinIdx != 0 && !Mic.gPrevHits.empty())
            {
                int match = pick_prev_hit(curHit, Mic.gPrevHits, Mic.gPrevTaken, dt);
                Mic.matches.push_back(match);
                test = match;
                if (match >= 0)
                {
                    if (match < (int)Mic.wektorPrev.size() && !Mic.wektorPrev[match].empty())
                    {
                        retime_echo(wave, Mic.wektorPrev[match], /*newEnd=*/T, Mic.gPrevHits[match].energy, wave->nodes[i].energy);
                        float new_T = flush_echo_interpolated(Mic, wave, Mic.wektorPrev[match], /*TS_native=*/wave->inv_fp, /*quantize=*/true);
                        Mic.wektorPrev[match].clear();
                    }
                }
            }

            // Wyznaczenie czasu zakończenia okna T2 po uwzględnieniu przesunięcia Dopplera
            float T2 = T + win_s * wave->nodes[i].doppler * ((1) / (vel_test - v_mic_proj));
            curHit.T2 = T2;
            Mic.gCurrHits.push_back(curHit);

            float scale = (T2 - T) / win_s;
            if (scale <= 0.0f)
            {
                scale = 1e-4f;
            }

            // Przeskalowanie wszystkich próbek pakietu okna zgodnie ze współczynnikiem Dopplera i tłumieniem energii
            if (wid >= 0 && wid < (int)wave->gWinPackets.size())
            {
                const auto& wp = wave->gWinPackets[wid];
                const float Awin = (wp.amplitude != 0.0f) ? wp.amplitude : 1e-12f;
                const float scaleAmp = std::fabs(wave->nodes[i].energy / Awin);

                std::vector<std::pair<float, float>> tmp;
                tmp.reserve(wp.times.size());

                for (size_t j = 0; j < wp.times.size(); ++j)
                {
                    float t_abs = T + scale * wp.times[j];
                    float val = (wp.values[j]) * scaleAmp;
                    if (wave->gWinIdx == wave->gWinPackets.size() - 1)
                    {
                        val = val;
                    }

                    tmp.emplace_back(t_abs, val);
                }

                Mic.wektor.push_back(tmp);
                Mic.wektorCurr.push_back(tmp);

                std::sort(tmp.begin(), tmp.end(), [](const auto& a, const auto& b)
                    {
                        return a.first < b.first;
                    });

                // Ostatnie okno emisji zapisujemy bezpośrednio, ponieważ nie będzie po nim kolejnego okna do dopasowania
                if (wave->gWinIdx == wave->windows_number - 1)
                {
                    flush_echo_interpolated(Mic, wave, tmp, /*TS_native=*/wave->inv_fp, /*quantize=*/true);
                }
            }

            // Czasowe wygaszenie (oślepienie) sąsiednich węzłów tego samego czoła fali,
            // aby zapobiec wielokrotnemu zarejestrowaniu tego samego przejścia fali
            float blind_until = T + 0.00005f;
            vec3f center = wave->nodes[i].position;
            float cosMax = std::cos(glm::radians(20.0f));
            float s_i = vec3f::dot(micC - wave->nodes[i].position, n_hat);

            for (size_t j = 0; j < wave->nodes.size(); ++j)
            {
                if (j == i)
                {
                    continue;
                }
                if (wave->gWinIdx != wid)
                {
                    continue;
                }

                // Węzeł musi poruszać się w zbliżonym kierunku (wykluczenie innych odbić)
                const vec3f nj_hat = vec3f::normalized(wave->nodes[j].velocity);
                if (vec3f::dot(n_hat, nj_hat) < cosMax)
                {
                    continue;
                }

                // Zbliżony przewidywany czas dojścia do mikrofonu oraz bliskość przestrzenna
                const float s_j = vec3f::dot(micC - wave->nodes[j].position, nj_hat);
                if (std::fabs(s_j - s_i) > 1.5f * wave->gBlindRadius)
                {
                    continue;
                }
                if (vec3f::length(wave->nodes[j].position - center) > wave->gBlindRadius)
                {
                    continue;
                }

                wave->nodes[j].suppressUntilT = std::max(wave->nodes[j].suppressUntilT, blind_until);
            }

            std::cout << "win=" << wid << "  T=" << T << " " << ktore_odbicie << " " << "T2=" << T2 << "\n";
        }
    }
}