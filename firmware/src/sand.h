#pragma once
// Sanduhr: jedes Korn eine LED. Übertragen aus simulation/sanduhr.html.
#include <Arduino.h>

namespace Sand {
void begin(int height, float fill = 0.8f);   // Glasform für 16 oder 32 Zeilen, obere Hälfte füllen
void refill(bool flipped = false);    // Sand neu einfüllen; flipped: in die untere Hälfte der Matrix
                                      // (die gerade oben ist, wenn die Sanduhr auf dem Kopf steht)
// gx/gy: Schwerkraft in Matrix-Richtung (x rechts, y unten), Betrag ~1 bei senkrechter Matrix
void step(float gx, float gy, float dt, float grainsPerSecond);
void render();
int count();
int upperCount();                     // Körner in der oberen Hälfte der Matrix
void turn();                          // Sanduhr umdrehen: alle Körner um 180° drehen
}
