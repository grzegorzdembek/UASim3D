/**
 * @file CollisionObject.hpp
 * @brief Abstrakcyjna klasa bazowa dla wszystkich obiektów kolizyjnych w scenie.
 *
 * Definiuje wspólny interfejs wykrywania przecięć promienia akustycznego z bryłą
 * (`RayCollision`), wyznaczania osiowo zorientowanego prostopadłościanu otaczającego
 * (`GetAABB`) oraz zarządzania listą powierzchni (`Surface`) przypisanych do
 * konkretnych materiałów akustycznych (`CollisionMaterial`).
 */

#pragma once

 /// Abstrakcyjny obiekt geometryczny zdolny do odbijania lub tłumienia fali akustycznej.
class CollisionObject
{
public:
    // ========================================================================
    // Reprezentacja pojedynczej powierzchni obiektu kolizyjnego
    // ========================================================================

    /// Pojedyncza ściana lub element powierzchni obiektu wraz z przypisanym materiałem.
    class Surface
    {
    public:
        /// Indeks identyfikujący powierzchnię w obrębie obiektu.
        int index;

        /// Materiał akustyczny określający zachowanie fali po uderzeniu w tę powierzchnię.
        shared_ptr<CollisionMaterial> material;

        /// Przekształcone wierzchołki siatki powierzchni w przestrzeni świata.
        std::vector<vec3f> vertices;

        /// Indeksy trójkątów tworzących siatkę powierzchni.
        std::vector<int> indices;

        /// Bazowe wierzchołki siatki powierzchni w lokalnym układzie współrzędnych.
        std::vector<vec3f> vertices_raw;

        /// Kontener na dodatkowe dane specyficzne dla danej powierzchni.
        std::any custom_data;
    };

    /// Kontener na dodatkowe dane użytkownika powiązane z całym obiektem kolizyjnym.
    std::any custom_data;

protected:
    /// Lista powierzchni składowych obiektu (np. 6 ścian dla prostopadłościanu).
    std::vector<shared_ptr<Surface>> surfaces;

    /// Wewnętrzny test geometryczny przecięcia promienia `r` z bryłą (implementowany w klasach pochodnych).
    virtual void RayCollisionInternal(float delta, float time, ray& r, ray_collision& rc) = 0;

public:
    // ========================================================================
    // Publiczny interfejs kolizji i geometrii
    // ========================================================================

    /// Wyznacza osiowo zorientowany prostopadłościan otaczający obiekt (AABB: [minX, minY, minZ, maxX, maxY, maxZ]).
    virtual void GetAABB(Red::vec<float, 6>& aabb) = 0;

    /// Wykonuje test przecięcia promienia z obiektem, a w razie kolizji deleguje jej obsługę do materiału powierzchni.
    virtual void RayCollision(float delta, float time, ray& r, ray_collision& rc)
    {
        RayCollisionInternal(delta, time, r, rc);
        if (rc.has_collided)
        {
            surfaces[rc.surface]->material->ProcessCollision(delta, time, r, rc);
        }
    }

    /// Udostępnia wskaźnik na tablicę powierzchni obiektu oraz ich liczbę.
    void GetSurfaces(shared_ptr<Surface>* surfaces, int n)
    {
        surfaces = &this->surfaces[0];
        n = this->surfaces.size();
    }
};