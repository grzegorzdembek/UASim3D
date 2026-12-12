/**
 * @file CollisionNullMaterial.hpp
 * @brief Domyślny (pusty) materiał kolizyjny bez dodatkowego tłumienia i opóźnień.
 *
 * Implementuje wzorzec obiektu pustego (Null Object) dla klasy `CollisionMaterial`.
 * Wykorzystywany jako bezpieczny materiał domyślny w obiektach kolizyjnych,
 * gdy nie zdefiniowano specjalnych właściwości akustycznych powierzchni.
 */

#pragma once

 /// Materiał neutralny akustycznie — nie modyfikuje energii ani opóźnienia odbitego promienia.
class CollisionNullMaterial : public CollisionMaterial
{
public:
    /// Pusta implementacja obsługi kolizji (pozostawia parametry odbicia bez zmian).
    virtual void ProcessCollision(float delta, float time, ray& r, ray_collision& rc) override
    {}
};
