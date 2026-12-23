#include "bootscreen.h"
#include <Arduino.h>
#include "devices.h"
#include "upright.h"

namespace BootScreen {

static const CRGB GREEN(40, 255, 90), WHITE(190, 255, 205), BLACK(0, 0, 0);
static const float CPS = 14;                   // typing speed, characters per second

static bool on = false;
static uint32_t startMs = 0;
static int W = 16, H = 32;                     // picture as the reader sees it
static float bandV = 0, flicker = 1;           // bright band of the tube, brightness of this frame
static CRGB glow[NUM_LEDS_MAX];                // afterglow, like phosphor
static char mac[13], verHead[12], verTail[12]; // "0.1." and "30"

// 3x5 font, 3 bits per row (left = bit 2)
static const uint8_t DIGITS[10][5] = {
    {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
    {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 2, 2, 2}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
static const uint8_t LETTERS[26][5] = {
    {2, 5, 7, 5, 5}, {6, 5, 6, 5, 6}, {3, 4, 4, 4, 3}, {6, 5, 5, 5, 6}, {7, 4, 6, 4, 7}, {7, 4, 6, 4, 4}, {3, 4, 5, 5, 3},
    {5, 5, 7, 5, 5}, {7, 2, 2, 2, 7}, {1, 1, 1, 5, 2}, {5, 5, 6, 5, 5}, {4, 4, 4, 4, 7}, {5, 7, 7, 5, 5}, {6, 5, 5, 5, 5},
    {2, 5, 5, 5, 2}, {6, 5, 6, 4, 4}, {2, 5, 5, 7, 3}, {6, 5, 6, 5, 5}, {3, 4, 2, 1, 6}, {7, 2, 2, 2, 2}, {5, 5, 5, 5, 7},
    {5, 5, 5, 5, 2}, {5, 5, 7, 7, 5}, {5, 5, 2, 5, 5}, {5, 5, 2, 2, 2}, {7, 1, 2, 4, 7}};
static const uint8_t DASH[5] = {0, 0, 7, 0, 0}, DOT[5] = {0, 0, 0, 0, 1};

static const uint8_t *glyph(char c) {
  if (c >= '0' && c <= '9') return DIGITS[c - '0'];
  if (c >= 'A' && c <= 'Z') return LETTERS[c - 'A'];
  if (c == '-') return DASH;
  if (c == '.') return DOT;
  return nullptr;
}
static int glyphWidth(char c) { return c == '.' ? 1 : c == ' ' ? 2 : 3; }

static void put(int u, int v, CRGB c, float k) {
  float d = (v - bandV) / 2.5f;
  k *= flicker * (0.82f + 0.18f * expf(-d * d));
  Upright::set(u, v, c.nscale8((uint8_t)(constrain(k, 0.0f, 1.0f) * 255)));
}
static void rect(int u, int v, int w, int h, const CRGB &c, float k = 1) {
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) put(u + x, v + y, c, k);
}
// n characters of s; returns the column after them
static int text(const char *s, int n, int u, int v, const CRGB &c, float k = 1, int size = 1) {
  for (; *s && n > 0; s++, n--) {
    int w = glyphWidth(*s);
    if (const uint8_t *g = glyph(*s))
      for (int r = 0; r < 5; r++)
        for (int b = 0; b < w; b++)
          if (g[r] >> (w - 1 - b) & 1) rect(u + b * size, v + r * size, size, size, c, k);
    u += (w + 1) * size;
  }
  return u;
}
static float noise(uint32_t n) {   // repeatable random value 0..1
  uint32_t x = (n ^ (n >> 15)) * 0x2c1b3c6dUL;
  x = (x ^ (x >> 12)) * 0x297a2d39UL;
  return (x ^ (x >> 15)) / 4294967296.0f;
}

// ---------- Scenes: t = time within the scene, d = its length, both in s ----------
static void centerLine(float half) {
  int w = (int)half;
  rect(W / 2 - 1 - w, H / 2, 2 + 2 * w, 1, WHITE);
}
static void crtOn(float t, float d) {
  float p = t / d;
  if (p < 0.08f) return;
  if (p < 0.25f) { rect(W / 2 - 1, H / 2 - 1, 2, 2, WHITE, p * 3); return; }
  if (p < 0.5f) { centerLine((p - 0.25f) / 0.25f * (W / 2 - 1)); return; }
  float open = (p - 0.5f) / 0.5f, k = 0.75f * (1 - (p - 0.5f) * 1.5f);
  int h = (int)(open * open * (H / 2));
  for (int v = H / 2 - 1 - h; v <= H / 2 + h; v++) rect(0, v, W, 1, GREEN, k * (v % 2 ? 1 : 0.55f));
}
static void memTest(float t, float d) {
  // hex digits flicker, a scan block turns them into a steady pattern of checked cells
  int cols = W / 4, rows = H / 6, top = (H - rows * 6) / 2;
  float scan = t / d * 1.15f * rows * cols;
  for (int i = 0; i < rows * cols; i++) {
    int u = i % cols * 4, v = top + i / cols * 6;
    if (i < scan - 1) rect(u, v + 1, 3, 3, GREEN, noise(i + 7) < 0.12f ? 0.75f : 0.22f);
    else if (i < scan) rect(u, v, 3, 5, WHITE);
    else text(&"0123456789ABCDEF"[(int)(noise(i * 131 + (int)(t * 14)) * 16) & 15], 1, u, v, GREEN, 0.6f);
  }
}
static void console(float t, float) {
  // lines appear one after the other, older ones scroll out at the top
  struct Line { float at; char s[16]; };
  Line lines[8];
  int n = 0;
  auto add = [&](float at, const char *fmt, const char *a = "", const char *b = "") {
    if (t < at) return;
    lines[n].at = at;
    snprintf(lines[n++].s, sizeof(lines[0].s), fmt, a, b);
  };
  add(0, "BOOT");
  add(0.6f, "MAC");
  if (W < 24) {
    add(0.9f, "%.4s", mac);
    add(1.3f, "%.4s", mac + 4);
    add(1.7f, "%.4s", mac + 8);
    add(3.6f, "FW");
    add(3.9f, "%s", verHead);
    add(4.3f, "%s", verTail);
  } else {
    add(0.9f, "%.6s", mac);
    add(1.5f, "%.6s", mac + 6);
    add(3.6f, "FW %s%s", verHead, verTail);
  }
  int rows = (H + 1) / 6, first = max(0, n - rows);
  for (int i = first; i < n; i++) {
    int typed = (int)((t - lines[i].at) * CPS) + 1, v = 1 + (i - first) * 6;
    int u = text(lines[i].s, typed, 0, v, GREEN);
    // block cursor: solid while typing, blinking while waiting
    if (i == n - 1 && (typed < (int)strlen(lines[i].s) || (int)(t * 4) % 2 == 0)) rect(u, v, 3, 5, GREEN, 0.7f);
  }
}
static void ready(float t, float) {
  bool inverse = t < 0.9f && (int)(t * 6) % 2 == 0;
  int v = (H - 10) / 2;
  if (inverse) rect(0, 0, W, H, GREEN, 0.6f);
  text("OK", 2, (W - 14) / 2, v, inverse ? BLACK : GREEN, 1, 2);
  if (!inverse) {
    rect(0, v - 4, W, 1, GREEN, 0.6f);
    rect(0, v + 13, W, 1, GREEN, 0.6f);
  }
}
static void crtOff(float t, float d) {
  float p = t / d;
  if (p < 0.35f) {
    int h = (int)((1 - p / 0.35f) * (H / 2 - 1));
    rect(0, H / 2 - 1 - h, W, 2 + 2 * h, WHITE, 0.5f);
  } else if (p < 0.65f) centerLine((1 - (p - 0.35f) / 0.3f) * (W / 2 - 1));
}

struct Scene { float d; void (*draw)(float t, float d); };
static const Scene SCENES[] = {{0.7f, crtOn}, {1.4f, memTest}, {6.2f, console}, {1.1f, ready}, {0.6f, crtOff}};   // 10 s

void begin() {
  Devices::macHex(mac);
  strlcpy(verHead, FW_VERSION, sizeof(verHead));
  char *dot = strrchr(verHead, '.');
  strlcpy(verTail, dot ? dot + 1 : "", sizeof(verTail));
  if (dot) dot[1] = 0;
  for (char *p = verTail; *p; p++) *p = toupper(*p);
  fill_solid(glow, NUM_LEDS_MAX, CRGB::Black);
  startMs = 0;   // the clock starts with the first frame
  on = true;
}

void stop() { on = false; }
bool active() { return on; }

void render(float gx, float gy, float dt) {
  uint32_t now = millis();
  if (!startMs) startMs = now | 1;
  int32_t ms = (int32_t)(now - startMs);
  float t = max(0, (int)ms) / 1000.0f;
  Upright::update(gx, gy);
  W = Upright::width();
  H = Upright::height();
  bandV = fmodf(t * 14, H + 12) - 6;
  flicker = 0.94f + 0.06f * noise((uint32_t)(t * 30));
  Leds::clear();
  float ts = t;
  const Scene *scene = nullptr;
  for (const Scene &s : SCENES) {
    if (ts < s.d) { scene = &s; break; }
    ts -= s.d;
  }
  if (scene) scene->draw(ts, scene->d);
  else on = false;
  uint8_t decay = (uint8_t)(255 * expf(-dt / 0.07f));
  for (int i = 0; i < Leds::count(); i++) {
    glow[i].nscale8(decay);
    for (int c = 0; c < 3; c++) glow[i].raw[c] = max(glow[i].raw[c], leds[i].raw[c]);
    leds[i] = glow[i];
  }
}

}  // namespace BootScreen
