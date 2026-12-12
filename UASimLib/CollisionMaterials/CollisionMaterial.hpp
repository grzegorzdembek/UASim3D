/**
 * @file CollisionMaterial.hpp
 * @brief Abstrakcyjna klasa bazowa materiału powierzchni kolizyjnej.
 *
 * Definiuje interfejs odpowiedzialny za fizyczną reakcję fali akustycznej
 * na kontakt z powierzchnią przeszkody lub ściany zbiornika (np. tłumienie
 * energii, rozproszenie czy wprowadzenie opóźnienia fazowego/czasowego).
 */

#pragma once

 /// Abstrakcyjny materiał określający akustyczne właściwości odbijające i tłumiące powierzchni.
class CollisionMaterial
{
public:
    /// Kontener na dowolne parametry fizyczne specyficzne dla danego materiału (np. współczynnik odbicia).
    std::any custom_data;

    /// Przetwarza zdarzenie kolizji promienia `r` z powierzchnią, modyfikując jego energię, kierunek lub opóźnienie w `rc`.
    virtual void ProcessCollision(float delta, float time, ray& r, ray_collision& rc) = 0;
};