#pragma once
// Drawing that always stands upright to gravity: u to the right and v down as the reader sees it.
#include "leds.h"

namespace Upright {
// gx/gy: gravity in g (matrix directions); keeps the last pose while lying flat or tilted halfway
void update(float gx, float gy);
int width();    // 16 on the narrow side, 32 on the long side (16x32 matrix)
int height();
void set(int u, int v, const CRGB &c);   // outside is ignored
}
