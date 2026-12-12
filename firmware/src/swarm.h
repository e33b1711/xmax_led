#pragma once
// Glühwürmchen: ein Schwarm (Abstand halten, Richtung angleichen, zusammenbleiben), jedes
// leuchtet in eigenem Rhythmus weich auf. Die Schwerkraft zieht den Schwarm sanft nach unten,
// Schütteln lässt ihn auseinanderstieben. Übertragen aus simulation/schwarm.html.
#include <Arduino.h>

namespace Swarm {
void begin(int height);
void reset();
// gx/gy: Schwerkraft in g (Matrix-Richtung), dt in s
void step(float gx, float gy, float dt);
void render(float dt);
}
