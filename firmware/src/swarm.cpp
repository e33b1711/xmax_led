#include "swarm.h"
#include "config.h"
#include "leds.h"

namespace Swarm {

static const int W = MATRIX_W, HMAX = MATRIX_H_MAX, N = 24;
static int H = MATRIX_H;
static const float R_SEE = 5.0f, R_SEP = 2.6f, V_MAX = 6.0f, V_MIN = 1.8f;
static const float TRAIL = 9.0f;          // wie schnell der Leuchtschweif verblasst (1/s)
static const uint8_t WARM[4][3] = {{255, 180, 40}, {255, 150, 25}, {255, 205, 60}, {240, 190, 50}};

struct Fly { float x, y, vx, vy, f, p, flash; uint8_t col; };
static Fly fl[N];
static float t = 0, scare = 0, goalPh = 0;
static float slowX = 0, slowY = 1;        // geglättete Schwerkraft, um Schütteln zu erkennen
static float acc[W * HMAX * 3];           // Licht, das langsam verblasst

static inline float frand(float a, float b) { return a + (b - a) * ((esp_random() & 0xFFFF) / 65535.0f); }

void reset() {
  for (auto &a : fl) {
    float ang = frand(0, 6.283f);
    a = {frand(3, W - 3), frand(H * 0.2f, H * 0.8f), cosf(ang) * 3, sinf(ang) * 3, frand(0.4f, 1.1f), frand(0, 1), 0,
         (uint8_t)(esp_random() % 4)};
  }
  memset(acc, 0, sizeof(acc));
  scare = 0;
}

void begin(int height) {
  H = height;
  goalPh = frand(0, 6);
  reset();
}

static void scatter() {
  scare = 1.6f;
  for (auto &a : fl) {
    float ang = frand(0, 6.283f), v = frand(6, 12);
    a.vx = cosf(ang) * v; a.vy = sinf(ang) * v; a.flash = 1;
  }
}

void step(float gx, float gy, float dt) {
  if (dt <= 0) return;
  t += dt;
  scare = fmaxf(0, scare - dt);
  // Schütteln: deutliche Abweichung von der geglätteten Schwerkraft
  float k = fminf(1, dt * 3);
  slowX += k * (gx - slowX); slowY += k * (gy - slowY);
  if (scare <= 0 && sqrtf((gx - slowX) * (gx - slowX) + (gy - slowY) * (gy - slowY)) > 0.6f) scatter();

  // langsam wanderndes Ziel; mit Schwerkraft liegt die Bahn etwas weiter "unten"
  goalPh += dt * 0.23f;
  float tx = W / 2.0f + sinf(goalPh * 1.7f) * 4.5f + gx * 3;
  float ty = H / 2.0f + sinf(goalPh) * (H * 0.34f) + gy * (H * 0.16f);
  tx = fminf(W - 4, fmaxf(4, tx)); ty = fminf(H - 5, fmaxf(5, ty));

  const float calm = scare > 0 ? 0.15f : 1, sepK = scare > 0 ? 9 : 6, vmax = scare > 0 ? 12 : V_MAX;
  for (int i = 0; i < N; i++) {
    Fly &a = fl[i];
    float sx = 0, sy = 0, ax = 0, ay = 0, cx = 0, cy = 0;
    int n = 0;
    for (int j = 0; j < N; j++) {
      if (i == j) continue;
      const Fly &b = fl[j];
      float dx = b.x - a.x, dy = b.y - a.y, d2 = dx * dx + dy * dy;
      if (d2 > R_SEE * R_SEE) continue;
      n++; ax += b.vx; ay += b.vy; cx += b.x; cy += b.y;
      if (d2 < R_SEP * R_SEP && d2 > 1e-4f) {
        float d = sqrtf(d2);
        sx -= dx / d * (R_SEP - d); sy -= dy / d * (R_SEP - d);
      }
    }
    float fx = 0, fy = 0;
    if (n) {
      fx += (ax / n - a.vx) * 0.6f * calm + (cx / n - a.x) * 0.22f * calm;
      fy += (ay / n - a.vy) * 0.6f * calm + (cy / n - a.y) * 0.22f * calm;
    }
    fx += sx * sepK; fy += sy * sepK;
    fx += (tx - a.x) * 0.16f * calm; fy += (ty - a.y) * 0.16f * calm;
    fx += gx * 0.8f; fy += gy * 0.8f;
    const float m = 2.2f;
    if (a.x < m) fx += (m - a.x) * 8;
    if (a.x > W - m) fx -= (a.x - (W - m)) * 8;
    if (a.y < m) fy += (m - a.y) * 8;
    if (a.y > H - m) fy -= (a.y - (H - m)) * 8;
    fx += sinf(t * 1.3f + a.p * 5) * 0.8f; fy += cosf(t * 1.1f + a.p * 3) * 0.8f;
    a.vx += fx * dt; a.vy += fy * dt;
    float sp = sqrtf(a.vx * a.vx + a.vy * a.vy);
    if (sp > vmax) { a.vx *= vmax / sp; a.vy *= vmax / sp; }
    if (sp < V_MIN && sp > 1e-3f) { a.vx *= V_MIN / sp; a.vy *= V_MIN / sp; }
  }
  for (auto &a : fl) {
    a.x = fminf(W - 0.01f, fmaxf(0, a.x + a.vx * dt));
    a.y = fminf(H - 0.01f, fmaxf(0, a.y + a.vy * dt));
    a.flash = fmaxf(0, a.flash - dt * 2);
    if (frand(0, 1) < dt * 0.08f) a.flash = 1;   // ab und zu ein kurzes Aufleuchten
  }
}

// Licht auf die vier nächsten LEDs verteilen, mit quadrierten Gewichten (bleibt ein Punkt)
static void splat(float x, float y, const uint8_t *c, float k) {
  float fx = x - 0.5f, fy = y - 0.5f;
  int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
  float tx = fx - x0, ty = fy - y0;
  float w[4] = {(1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty};
  float sum = 0;
  for (auto &v : w) { v *= v; sum += v; }
  const int X[4] = {x0, x0 + 1, x0, x0 + 1}, Y[4] = {y0, y0, y0 + 1, y0 + 1};
  for (int i = 0; i < 4; i++) {
    if (X[i] < 0 || Y[i] < 0 || X[i] >= W || Y[i] >= H) continue;
    float *p = &acc[(Y[i] * W + X[i]) * 3];
    for (int j = 0; j < 3; j++) p[j] += c[j] * k * w[i] / sum;
  }
}

void render(float dt) {
  float fade = expf(-TRAIL * dt);
  for (int i = 0; i < W * H * 3; i++) acc[i] *= fade;
  for (auto &a : fl) {
    // wie echte Glühwürmchen: kurz weich aufleuchten, dazwischen fast dunkel
    float ph = fmodf(t * a.f * 0.45f + a.p, 1.0f);
    float pulse = 0.03f;
    if (ph < 0.4f) { float s = sinf(ph * PI / 0.4f); pulse += 0.97f * s * s; }
    splat(a.x, a.y, WARM[a.col], (pulse + a.flash * 0.8f) * dt * TRAIL * 1.6f);
  }
  // weich begrenzen, damit dichte Stellen nicht ausbrennen
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      const float *p = &acc[(y * W + x) * 3];
      Leds::set(x, y, CRGB((uint8_t)(255 * (1 - expf(-p[0] / 110))), (uint8_t)(255 * (1 - expf(-p[1] / 110))),
                           (uint8_t)(255 * (1 - expf(-p[2] / 110)))));
    }
}

}  // namespace Swarm
