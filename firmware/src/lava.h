#pragma once
// Lavalampe: warme Blasen steigen auf, kühlen oben ab und sinken wieder. Unten (in Richtung der
// Schwerkraft) liegt ein Lavasee, der sie aufheizt. Kippen verlegt "unten", Schütteln wirbelt
// die Blasen herum, Drehen in der Ebene (Gyro) lässt sie zurückbleiben und nachschwingen.
#include <Arduino.h>

namespace Lava {
static const int N_COLORS = 5;
void begin(int height);
void reset();
// gx/gy: Schwerkraft in g (Matrix-Richtung), spin: Drehrate in der Ebene in rad/s
// (positiv = von +x nach +y), dt in s
void step(float gx, float gy, float spin, float dt);
void render(uint8_t colorIdx);
}
