/**
 * @file WaterTank.hpp
 * @brief Reprezentacja zbiornika wodnego oraz obsługa odbić od jego granic.
 *
 * Definiuje klasę `WaterTank` przechowującą wymiary geometryczne basenu
 * (`Cuboid_dimensions`) oraz zarządzającą trybem ukształtowania dna
 * (płaskie, testowe pofalowane oparte na `CollisionHeightmap` lub własne dane).
 * Odpowiada za utrzymywanie źródła i mikrofonu wewnątrz akwenu oraz za
 * przetwarzanie odbić węzłów fali zarówno od płaskich ścian/lustra wody,
 * jak i od pofalowanego dna (ciągła detekcja kolizji CCD).
 */

#pragma once

#include <vector>
#include <memory>
#include <iostream>
#include <algorithm>

#include "RedCppLib/RedCppLib.hpp"

using Red::vec2f;
using Red::vec3f;
using Red::vec3i;

#include "datatypes.hpp"
#include "CollisionObjects/CollisionObject.hpp"
#include "CollisionObjects/CollisionHeightmap.hpp"
#include "wave.hpp"
#include "microphone.hpp"

/// Środowisko wodne (basen) ograniczające propagację fal akustycznych oraz ruch obiektów.
class WaterTank
{
public:
    // ========================================================================
    // Tryby geometrii dna oraz pola opisujące zbiornik
    // ========================================================================

    /// Dostępne warianty ukształtowania dna zbiornika wybierane w interfejsie ImGui.
    enum BottomMode : int
    {
        /// Płaskie dno na głębokości `y = -height / 2 + y_offset` (bazowy model odbicia).
        BOTTOM_FLAT = 0,

        /// Testowe pofalowane dno wygenerowane analitycznie (funkcja sin/cos) jako siatka wysokości.
        BOTTOM_TEST = 1,

        /// Tryb zarezerwowany pod wczytywanie własnych danych batymetrycznych.
        BOTTOM_CUSTOM = 2
    };

    /// Wymiary zewnętrzne oraz przesunięcie środka prostopadłościennego basenu [m].
    Cuboid_dimensions dims;

    /// Aktualnie aktywny tryb ukształtowania dna (wartość z wyliczenia `BottomMode`).
    int bottomMode = BOTTOM_TEST;

    /// Wskaźnik na siatkę wysokości dna (ustawiony na `nullptr`, gdy wybrane jest dno płaskie).
    std::shared_ptr<CollisionHeightmap> bottomHeightmap = nullptr;

    /// Lista obiektów kolizyjnych reprezentujących nieregularne granice zbiornika.
    std::vector<std::shared_ptr<CollisionObject>> boundaryObjects;

    /// Prekalkulowane prostopadłościany otaczające (AABB) dla obiektów z listy `boundaryObjects`.
    std::vector<Red::vec<float, 6>> boundaryAABBs;

    // ========================================================================
    // Konstruktor i przebudowa granic zbiornika
    // ========================================================================

    /// Inicjalizuje zbiornik o zadanych wymiarach (`width`, `height`, `depth`) [m] i buduje jego granice.
    WaterTank(float width = 20.0f, float height = 6.0f, float depth = 15.0f, int initialBottomMode = BOTTOM_TEST)
        : bottomMode(initialBottomMode)
    {
        dims.width = width;
        dims.height = height;
        dims.depth = depth;
        dims.x_offset = 0.0f;
        dims.y_offset = 0.0f;
        dims.z_offset = 0.0f;

        RebuildBoundaries();
    }

    /// Przebudowuje obiekty kolizyjne granic zbiornika przy starcie oraz po każdej zmianie trybu w GUI.
    void RebuildBoundaries()
    {
        boundaryObjects.clear();
        boundaryAABBs.clear();
        bottomHeightmap = nullptr;

        if (bottomMode == BOTTOM_TEST)
        {
            bottomHeightmap = std::make_shared<CollisionHeightmap>(dims, 0.5f);
            bottomHeightmap->printStats();
            RegisterBoundaryObject(bottomHeightmap);
        }
        else if (bottomMode == BOTTOM_FLAT)
        {
            std::cout << "\n========================================\n";
            std::cout << " [WATER TANK] Aktywowano PLASKIE DNO (y = " << (-0.5f * dims.height + dims.y_offset) << " m)\n";
            std::cout << "========================================\n\n";
        }
        else if (bottomMode == BOTTOM_CUSTOM)
        {
            std::cout << "\n========================================\n";
            std::cout << " [WATER TANK] Wybrano WLASNE DANE BATYMETRYCZNE (brak implementacji)\n";
            std::cout << "========================================\n\n";
        }
    }

    // ========================================================================
    // Odbicia obiektów ruchomych oraz promieni fali od granic zbiornika
    // ========================================================================

    /// Realizuje jednowymiarowe odbicie sprężyste od granic przedziału `[minb, maxb]`
    /// z minimalnym odsunięciem `eps = 1 mm`, aby zapobiec przyklejeniu do ściany.
    /// Zwraca `-1` (odbicie od dolnej granicy), `+1` (od górnej) lub `0` (brak kolizji).
    static int Bounce1D(float& pos, float& vel, float minb, float maxb)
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

    /// Utrzymuje ruchomy mikrofon oraz źródło dźwięku wewnątrz granic basenu (z uwzględnieniem promienia mikrofonu).
    void ConstrainRigidBodies(SoundSource& source, Microphone& Mic) const
    {
        const float halfW = 0.5f * dims.width;
        const float halfH = 0.5f * dims.height;
        const float halfD = 0.5f * dims.depth;
        const float micR = Mic.radius;

        // Odbicia mikrofonu od ścian bocznych, dna i lustra wody
        Bounce1D(Mic.mic_x, Mic.mic_velocity.x, -halfW + dims.x_offset + micR, halfW + dims.x_offset - micR);
        Bounce1D(Mic.mic_y, Mic.mic_velocity.y, -halfH + dims.y_offset + micR, halfH + dims.y_offset - micR);
        Bounce1D(Mic.mic_z, Mic.mic_velocity.z, -halfD + dims.z_offset + micR, halfD + dims.z_offset - micR);

        // Odbicia źródła dźwięku od ścian basenu
        Bounce1D(source.src_x, source.velocity.x, -halfW + dims.x_offset, halfW + dims.x_offset);
        Bounce1D(source.src_y, source.velocity.y, -halfH + dims.y_offset, halfH + dims.y_offset);
        Bounce1D(source.src_z, source.velocity.z, -halfD + dims.z_offset, halfD + dims.z_offset);
    }

    /// Wykonuje ciągłą detekcję kolizji (CCD) wszystkich węzłów fali z zarejestrowanymi
    /// obiektami granicznymi (np. pofalowanym dnem `CollisionHeightmap`).
    void ProcessRayCollisionsCCD(float dt, float time_passed, std::vector<ray>& nodes)
    {
        if (boundaryObjects.empty())
        {
            return;
        }

        // Aktualizacja brył otaczających AABB wszystkich granic
        for (size_t i = 0; i < boundaryObjects.size(); ++i)
        {
            boundaryObjects[i]->GetAABB(boundaryAABBs[i]);
        }

        // Test przecięcia każdego węzła fali po wstępnej filtracji AABB
        for (auto& r : nodes)
        {
            ray_collision rc;
            for (size_t i = 0; i < boundaryAABBs.size(); ++i)
            {
                const auto& o = boundaryObjects[i];
                const auto& aabb = boundaryAABBs[i];

                bool inside_aabb = true;
                for (int ii = 0; ii < 3; ++ii)
                {
                    inside_aabb = (r.position[ii] >= aabb[ii] && r.position[ii] <= aabb[ii + 3]);
                    if (!inside_aabb)
                    {
                        break;
                    }
                }

                if (inside_aabb)
                {
                    o->RayCollision(dt, time_passed, r, rc);
                    if (rc.has_collided)
                    {
                        r.position = rc.exit_position;
                        r.velocity = rc.exit_vector;
                        r.bounces++;
                        break;
                    }
                }
            }
        }
    }

    /// Obsługuje odbicia pojedynczego węzła fali od płaskich ścian bocznych, lustra wody oraz płaskiego dna
    /// wraz z przypisanymi współczynnikami tłumienia energii (ściany/dno: 0.5, lustro wody: 0.3).
    void ProcessFlatBoundaryForRay(float time_passed, int nodeIdx, ray& r) const
    {
        const float halfW = 0.5f * dims.width;
        const float halfH = 0.5f * dims.height;
        const float halfD = 0.5f * dims.depth;

        auto& p = r.position;
        auto& v = r.velocity;
        auto& energy = r.energy;

        // 1. Odbicie od ścian bocznych X (lewa / prawa): tłumienie 50%
        int sideX = Bounce1D(p.x, v.x, -halfW + dims.x_offset, halfW + dims.x_offset);
        if (sideX != 0)
        {
            energy *= 0.5f;
        }

        // 2. Odbicie w osi Y (górna granica to lustro wody, dolna to płaskie dno)
        int sideY = Bounce1D(p.y, v.y, -halfH + dims.y_offset, halfH + dims.y_offset);
        if (sideY != 0)
        {
            if (sideY > 0)
            {
                // Lustro wody (y = +halfH + y_offset): tłumienie 70% (zachowane 30% energii)
                energy *= 0.3f;
            }
            else
            {
                // Płaskie dno (y = -halfH + y_offset): tłumienie 50%
                energy *= 0.5f;

                static int licznik_dna = 0;
                if (licznik_dna < 5)
                {
                    printf("[DNO PLASKIE] t=%.6f s | node=%d | pos=(%.3f, %.3f, %.3f) | vel_po=(%.1f, %.1f, %.1f)\n",
                        time_passed, nodeIdx, p.x, p.y, p.z, v.x, v.y, v.z);
                    licznik_dna++;
                }
            }
        }

        // 3. Odbicie od ścian bocznych Z (przednia / tylna): tłumienie 50%
        int sideZ = Bounce1D(p.z, v.z, -halfD + dims.z_offset, halfD + dims.z_offset);
        if (sideZ != 0)
        {
            energy *= 0.5f;
        }
    }

private:
    /// Dodaje obiekt graniczny do listy kolizyjnej zbiornika i zapisuje jego bryłę otaczającą AABB.
    void RegisterBoundaryObject(std::shared_ptr<CollisionObject> obj)
    {
        if (!obj)
        {
            return;
        }
        boundaryObjects.push_back(obj);
        Red::vec<float, 6> aabb;
        obj->GetAABB(aabb);
        boundaryAABBs.push_back(aabb);
    }
};