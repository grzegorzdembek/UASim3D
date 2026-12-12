/**
 * @file CollisionHeightmap.hpp
 * @brief Siatka wysokości (mapa batymetryczna) modelująca ukształtowanie dna zbiornika.
 *
 * Implementuje klasę `CollisionHeightmap` reprezentującą powierzchnię dna jako
 * regularną siatkę 2D na płaszczyźnie XZ z przypisaną rzędną wysokości Y oraz
 * prekalkulowanymi wektorami normalnymi. Zapewnia ciągłe wykrywanie kolizji
 * promieni z dnem, interpolację dwuliniową wysokości i normalnych oraz tłumienie
 * energii fali przy odbiciu od podłoża.
 */

#pragma once

#include <vector>
#include <cmath>
#include <iostream>
#include <algorithm>

#include "RedCppLib/RedCppLib.hpp"

using Red::vec2f;
using Red::vec3f;
using Red::vec3i;

#include "datatypes.hpp"
#include "CollisionMaterials/CollisionMaterial.hpp"
#include "CollisionMaterials/CollisionNullMaterial.hpp"
#include "CollisionObjects/CollisionObject.hpp"

/// Model pofalowanego dna zbiornika oparty na regularnej siatce wysokości (Heightmap).
class CollisionHeightmap : public CollisionObject
{
public:
    // ========================================================================
    // Parametry siatki batymetrycznej i tablice danych
    // ========================================================================

    /// Liczba węzłów siatki wzdłuż osi X oraz osi Z.
    int numX = 0;
    int numZ = 0;

    /// Rozstaw sąsiednich węzłów siatki w poziomie [m].
    float cellSize = 1.0f;

    /// Współrzędne początkowego narożnika siatki (minimalne X i Z zbiornika) [m].
    float startX = 0.0f;
    float startZ = 0.0f;

    /// Bazowa rzędna dna zbiornika [m].
    float bottomY = 0.0f;

    /// Minimalna oraz maksymalna wysokość wygenerowanego ukształtowania dna [m].
    float minH = 0.0f;
    float maxH = 0.0f;

    /// Rzędne wysokości dna Y w węzłach siatki (indeksowanie wierszowe: index = z * numX + x) [m].
    std::vector<float> heights;

    /// Znormalizowane wektory normalne powierzchni dna w poszczególnych węzłach siatki.
    std::vector<vec3f> normals;

    // ========================================================================
    // Konstruktor i generowanie rzeźby dna oraz wektorów normalnych
    // ========================================================================

    /// Generuje siatkę wysokości dna dopasowaną do wymiarów zbiornika `tankDims` o rozdzielczości `step` [m].
    CollisionHeightmap(const Cuboid_dimensions& tankDims, float step = 0.5f)
        : cellSize(step)
    {
        startX = -0.5f * tankDims.width + tankDims.x_offset;
        startZ = -0.5f * tankDims.depth + tankDims.z_offset;

        numX = std::max(2, (int)std::ceil(tankDims.width / cellSize) + 1);
        numZ = std::max(2, (int)std::ceil(tankDims.depth / cellSize) + 1);

        bottomY = -0.5f * tankDims.height + tankDims.y_offset;

        heights.resize(numX * numZ, bottomY);
        normals.resize(numX * numZ, vec3f{ 0.0f, 1.0f, 0.0f });

        // Rejestracja pojedynczej powierzchni dna w klasie bazowej
        auto s = std::make_shared<CollisionObject::Surface>();
        s->index = 0;
        s->material = std::make_shared<CollisionNullMaterial>();
        this->surfaces.push_back(s);

        minH = 1e9f;
        maxH = -1e9f;

        // Amplituda testowego pofalowania dna (całkowita rozpiętość wysokości wynosi 2 * amplitude = 0.8 m)
        float amplitude = 0.4f;

        // Wyznaczenie wysokości dna w każdym węźle siatki
        for (int z = 0; z < numZ; ++z)
        {
            for (int x = 0; x < numX; ++x)
            {
                float worldX = startX + x * cellSize;
                float worldZ = startZ + z * cellSize;

                float h = bottomY + amplitude * (1.0f + std::sin(worldX) * std::cos(worldZ));
                heights[z * numX + x] = h;

                minH = std::min(minH, h);
                maxH = std::max(maxH, h);
            }
        }

        // Prekalkulacja wektorów normalnych metodą różnic centralnych: n = normalize([-dh/dx, 1, -dh/dz])
        for (int z = 0; z < numZ; ++z)
        {
            for (int x = 0; x < numX; ++x)
            {
                float lewy = (x > 0) ? heights[z * numX + (x - 1)] : heights[z * numX + x];
                float prawy = (x < numX - 1) ? heights[z * numX + (x + 1)] : heights[z * numX + x];
                float gora = (z > 0) ? heights[(z - 1) * numX + x] : heights[z * numX + x];
                float dol = (z < numZ - 1) ? heights[(z + 1) * numX + x] : heights[z * numX + x];

                float df_dx = (prawy - lewy) / (2.0f * cellSize);
                float df_dz = (dol - gora) / (2.0f * cellSize);

                vec3f n{ -df_dx, 1.0f, -df_dz };
                normals[z * numX + x] = vec3f::normalized(n);
            }
        }
    }

    // ========================================================================
    // Interfejs kolizji oraz interpolacja dwuliniowa
    // ========================================================================

    /// Wyznacza prostopadłościan otaczający (AABB) obejmujący cały obszar siatki dna.
    virtual void GetAABB(Red::vec<float, 6>& aabb) override
    {
        aabb[0] = startX;
        aabb[1] = bottomY;
        aabb[2] = startZ;
        aabb[3] = startX + (numX - 1) * cellSize;
        aabb[4] = maxH + 0.01f;
        aabb[5] = startZ + (numZ - 1) * cellSize;
    }

    /// Wykrywa ciągłe przecięcie odcinka ruchu promienia [p0, p1] z powierzchnią dna i oblicza odbicie.
    virtual void RayCollisionInternal(float delta, float time, ray& r, ray_collision& rc) override
    {
        rc.has_collided = false;

        vec3f p0 = r.position;
        vec3f p1 = p0 + r.velocity * delta;

        // Wysokość dna bezpośrednio pod pozycją początkową i końcową promienia w danym kroku
        float h0 = getInterpolatedHeight(p0.x, p0.z);
        float h1 = getInterpolatedHeight(p1.x, p1.z);

        // Pionowa odległość promienia nad powierzchnią dna (wartość ujemna oznacza przeniknięcie pod dno)
        float gap0 = p0.y - h0;
        float gap1 = p1.y - h1;

        if (gap1 < 0.0f && (gap0 >= 0.0f || r.velocity.y < 0.0f))
        {
            // Liniowe przybliżenie ułamka kroku czasowego, w którym nastąpił kontakt z dnem (gap = 0)
            float denom = gap0 - gap1;
            float fraction = (std::fabs(denom) > 1e-9f) ? (gap0 / denom) : 0.0f;
            fraction = std::clamp(fraction, 0.0f, 1.0f);

            vec3f hit_point = p0 + r.velocity * (delta * fraction);
            vec3f n = getInterpolatedNormal(hit_point.x, hit_point.z);

            // Weryfikacja, czy promień zbliża się do powierzchni od strony wody
            float dot_vn = vec3f::dot(r.velocity, n);
            if (dot_vn < 0.0f)
            {
                vec3f v_refl = r.velocity - n * (2.0f * dot_vn);

                rc.collision_point = hit_point;
                rc.collision_normal = n;
                rc.exit_vector = v_refl;
                // Odsunięcie o 2 mm wzdłuż normalnej zapobiega ponownemu uwięzieniu promienia pod powierzchnią
                rc.exit_position = hit_point + n * 0.002f;
                rc.surface = 0;
                rc.has_delay = false;
                rc.has_collided = true;

                // Tłumienie energii akustycznej przy odbiciu od dna (50% straty)
                r.energy *= 0.5f;

                // Diagnostyczny wypis pierwszych 5 odbić od dna do konsoli
                static int licznik_odbic = 0;
                if (licznik_odbic < 5)
                {
                    printf("[Odbicie] t=%.6f s | hit=(%.3f, %.3f, %.3f) | n=(%.3f, %.3f, %.3f) | vel_po=(%.1f, %.1f, %.1f)\n",
                        time, hit_point.x, hit_point.y, hit_point.z, n.x, n.y, n.z, v_refl.x, v_refl.y, v_refl.z);
                    licznik_odbic++;
                }
            }
        }
    }

    /// Zwraca interpolowaną dwuliniowo wysokość dna Y w punkcie (x, z) [m].
    float getInterpolatedHeight(float x, float z) const
    {
        float gridX = (x - startX) / cellSize;
        float gridZ = (z - startZ) / cellSize;

        int i = (int)gridX;
        int j = (int)gridZ;

        if (i < 0)
        {
            i = 0;
        }
        if (i >= numX - 1)
        {
            i = numX - 2;
        }
        if (j < 0)
        {
            j = 0;
        }
        if (j >= numZ - 1)
        {
            j = numZ - 2;
        }

        float u = gridX - i;
        float w = gridZ - j;

        float h00 = heights[j * numX + i];
        float h10 = heights[j * numX + (i + 1)];
        float h01 = heights[(j + 1) * numX + i];
        float h11 = heights[(j + 1) * numX + (i + 1)];

        return (1.0f - u) * (1.0f - w) * h00 +
            u * (1.0f - w) * h10 +
            (1.0f - u) * w * h01 +
            u * w * h11;
    }

    /// Zwraca interpolowany dwuliniowo i znormalizowany wektor normalny dna w punkcie (x, z).
    vec3f getInterpolatedNormal(float x, float z) const
    {
        float gridX = (x - startX) / cellSize;
        float gridZ = (z - startZ) / cellSize;

        int i = (int)gridX;
        int j = (int)gridZ;

        if (i < 0)
        {
            i = 0;
        }
        if (i >= numX - 1)
        {
            i = numX - 2;
        }
        if (j < 0)
        {
            j = 0;
        }
        if (j >= numZ - 1)
        {
            j = numZ - 2;
        }

        float u = gridX - i;
        float w = gridZ - j;

        vec3f n00 = normals[j * numX + i];
        vec3f n10 = normals[j * numX + (i + 1)];
        vec3f n01 = normals[(j + 1) * numX + i];
        vec3f n11 = normals[(j + 1) * numX + (i + 1)];

        vec3f interp = n00 * ((1.0f - u) * (1.0f - w)) +
            n10 * (u * (1.0f - w)) +
            n01 * ((1.0f - u) * w) +
            n11 * (u * w);

        return vec3f::normalized(interp);
    }

    /// Wypisuje na konsolę podsumowanie wymiarów, rozdzielczości oraz zakresu rzędnych siatki dna.
    void printStats() const
    {
        std::cout << "\n========================================\n";
        std::cout << " Parametry siatki:\n";
        std::cout << "  - Rozmiar: " << numX << " x " << numZ << " (" << heights.size() << " punktow)\n";
        std::cout << "  - Rozstaw wezlow: " << cellSize << " m\n";
        std::cout << "  - Zakres wysokosci: od " << minH << " m do " << maxH << " m\n";
        std::cout << "  - Srodek dna: h = " << heights[(numZ / 2) * numX + (numX / 2)] << " m\n";
        vec3f n_mid = normals[(numZ / 2) * numX + (numX / 2)];
        std::cout << "  - Normalna w srodku: (" << n_mid.x << ", " << n_mid.y << ", " << n_mid.z << ")\n";
        std::cout << "========================================\n\n";
    }
};