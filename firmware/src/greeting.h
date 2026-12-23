#pragma once
// Greeting after power-on: "Hallo, <nickname>." runs through twice in 10 s with bouncing letters
// and falling snow, on the narrow side also with a beating heart. Always upright to gravity.
#include <Arduino.h>

namespace Greeting {
void begin(const char *nickname);   // nullptr = just "Hallo."
void stop();
bool active();
// gx/gy: gravity in g (matrix directions)
void render(float gx, float gy);
}
