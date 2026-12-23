#include "upright.h"
#include <Arduino.h>

namespace Upright {

// How the device stands: upright, upside down, or on a long side with gravity to matrix -x / +x
enum Pose : uint8_t { UP, DOWN, LEFT, RIGHT };
static Pose pose = UP;

void update(float gx, float gy) {
  float m = hypotf(gx, gy);
  if (m < 0.45f) return;
  if (fabsf(gy) > 0.75f * m) pose = gy > 0 ? UP : DOWN;
  else if (fabsf(gx) > 0.75f * m) pose = gx > 0 ? RIGHT : LEFT;
}

int width() { return pose == UP || pose == DOWN ? MATRIX_W : Leds::height(); }
int height() { return pose == UP || pose == DOWN ? Leds::height() : MATRIX_W; }

void set(int u, int v, const CRGB &c) {
  if (u < 0 || v < 0 || u >= width() || v >= height()) return;
  int w = MATRIX_W - 1, h = Leds::height() - 1;
  switch (pose) {
    case UP: Leds::set(u, v, c); break;
    case DOWN: Leds::set(w - u, h - v, c); break;
    case RIGHT: Leds::set(v, h - u, c); break;
    case LEFT: Leds::set(w - v, u, c); break;
  }
}

}  // namespace Upright
