#pragma once
// Claude, der Krebs aus dem Terminal, mit Weihnachtsmütze. Er schaut sich um, winkt, hüpft,
// denkt nach (Stern über dem Kopf), fällt beim Drehen auf die neue Unterseite, schläft flach
// gelegt und wird beim Schütteln herumgeworfen. Quer (ab 32 Pixel Breite) spielt er mit
// Geschenk, Weihnachtsbaum, Laptop, Schneemann und Ball. Übertragen aus simulation/claude.html.
#include <Arduino.h>

namespace Claude {
void begin(int height);
void reset();
void toggleHat();   // Taste B
// gx/gy: Schwerkraft in g (Matrix-Richtung), dt in s
void step(float gx, float gy, float dt);
void render(float dt);
}
