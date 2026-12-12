#pragma once
// Wasser: eine geschlossene, halb volle Matrix. Kippen lässt es fließen, Schütteln schwappen,
// Drehen in der Ebene (Gyro) reißt es mit. FLIP-Simulation wie in simulation/glas.html,
// verkleinert auf ein Gitter in LED-Auflösung.
#include <Arduino.h>

namespace Water {
static const int N_COLORS = 5;
void begin(int height, float fill);   // füllt neu (fill = Anteil 0..1)
void refill();
// gx/gy: Schwerkraft in g (Matrix-Richtung), spin: Drehrate in der Ebene in rad/s
// (positiv = von +x nach +y), dt in s
void step(float gx, float gy, float spin, float dt);
void render(uint8_t colorIdx);
int count();
}
