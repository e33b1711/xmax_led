#pragma once
// Flächenbrand: Landschaft aus Gras, Busch und Wald zwischen Felsen. Ein Blitz zündet sie, die
// Front läuft in alle Richtungen, schneller mit dem (zufällig drehenden) Wind und etwas schneller
// bergauf, also gegen die Schwerkraft. Danach wächst erst Gras nach, daraus Busch, daraus Wald.
// Schütteln löst Blitze aus. Übertragen aus simulation/flaechenbrand.html.
#include <Arduino.h>

namespace Fire {
void begin(int height);
void reset();
// gx/gy: Schwerkraft in g (Matrix-Richtung), dt in s
void step(float gx, float gy, float dt);
void render(float dt);
}
