#pragma once
// Engel: fliegt frei umher, hält den Kopf gegen die Schwerkraft, schlägt umso schneller mit den
// Flügeln, je mehr Kraft er braucht. Nach dem Umdrehen sackt er ab, dreht sich und fängt sich.
// Übertragen aus simulation/engel.html.
#include <Arduino.h>

namespace Angel {
void begin(int height);
void reset();
// gx/gy: Schwerkraft in g (Matrix-Richtung), dt in s
void step(float gx, float gy, float dt);
void render();
}
