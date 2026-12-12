#include "chamber.h"
#include "config.h"
#include "leds.h"

namespace Chamber {

static const int W = MATRIX_W, HMAX = MATRIX_H_MAX;
static int H = MATRIX_H;

enum Type : uint8_t { MU, EM, EP, ALPHA, PROTON, PION, GAMMA, K0 };
// Farbe und Spurstärke je Teilchenart (kräftige Grundfarben)
static const uint8_t COL[6][3] = {{20, 80, 255}, {0, 255, 40}, {255, 0, 30}, {255, 220, 0}, {255, 100, 0}, {0, 220, 255}};
static const float WIDTH[6] = {0.8f, 0.6f, 0.6f, 2.4f, 1.2f, 0.8f};
static const float LOSS[6] = {0.05f, 0.3f, 0.3f, 4.5f, 0.85f, 0.18f};

static const float B = 0.6f;        // Magnetfeld (stark)
static const float FADE = 1.8f;     // Nachleuchten (kurz)
static const float RATE = 0.8f;     // Ereignisse je Sekunde
static const float DS = 0.25f;      // Schrittweite in Pixeln: lückenlose Spuren

struct Part {
  float x, y, a, p, loss, pmin, v, dist, life, delta;
  int8_t q;
  Type type;
  bool dead;
};
static const int MAXP = 60;
static Part parts[MAXP];
static int np = 0;
static float nextEvent = 0.5f, flash = 0, cooldown = 0, t = 0;
static float slowX = 0, slowY = 1;
static float acc[W * HMAX * 3];

static inline float frand(float a, float b) { return a + (b - a) * ((esp_random() & 0xFFFF) / 65535.0f); }

static void add(Type type, float x, float y, float a, float p, float v = 55, float life = 1e9f, float delta = 0, int q = 99) {
  if (np >= MAXP) return;
  Part &o = parts[np++];
  o = {x, y, a, p, 0, 0.6f, v, 0, life, delta, 0, type, false};
  if (type < GAMMA) {
    o.q = (type == EM || type == PION) ? -1 : type == ALPHA ? 2 : 1;
    o.loss = LOSS[type];
    o.pmin = type == ALPHA ? 2 : type == PROTON ? 4 : 0.6f;
  }
  if (q != 99) o.q = q;
}

// Startpunkt am Rand gegen die Schwerkraft, Richtung ungefähr mit der Schwerkraft
static void fromAbove(float gx, float gy, float spread, float &x, float &y, float &a) {
  float mag = sqrtf(gx * gx + gy * gy);
  a = (mag > 0.3f ? atan2f(gy, gx) : frand(0, 6.283f)) + frand(-spread, spread);
  x = frand(2, W - 2); y = frand(4, H - 4);
  for (int i = 0; i < 200 && x > 0 && y > 0 && x < W && y < H; i++) { x -= cosf(a) * 0.5f; y -= sinf(a) * 0.5f; }
}

static void spawn(float gx, float gy) {
  float r = frand(0, 1), x, y, a;
  if (r < 0.34f) { fromAbove(gx, gy, 0.45f, x, y, a); add(MU, x, y, a, frand(110, 260), 55, 1e9f, 0.02f, frand(0, 1) < 0.55f ? 1 : -1); }
  else if (r < 0.52f) add(EM, frand(3, W - 3), frand(3, H - 3), frand(0, 6.283f), frand(2, 6));
  else if (r < 0.66f) add(ALPHA, frand(2, W - 2), frand(2, H - 2), frand(0, 6.283f), frand(22, 30), 30);
  else if (r < 0.79f) { fromAbove(gx, gy, 0.7f, x, y, a); add(GAMMA, x, y, a, 10, 70, frand(6, H * 0.7f)); }
  else if (r < 0.9f) { fromAbove(gx, gy, 0.6f, x, y, a); add(K0, x, y, a, 30, 60, frand(5, H * 0.6f)); }
  else { fromAbove(gx, gy, 0.5f, x, y, a); add(PROTON, x, y, a, frand(18, 34)); }
}

static void shower(float gx, float gy) {
  float x, y, a;
  fromAbove(gx, gy, 0.2f, x, y, a);
  float vx = x + cosf(a) * frand(3, 6), vy = y + sinf(a) * frand(3, 6);
  const Type types[10] = {MU, MU, EM, EP, EM, EP, PROTON, PION, PION, EM};
  for (Type tp : types) {
    float p = tp == MU ? frand(80, 200) : tp == PROTON ? frand(16, 30) : tp == PION ? frand(8, 18) : frand(3, 7);
    add(tp, vx, vy, a + frand(-0.7f, 0.7f), p);
  }
  add(MU, x, y, a, 300);
  flash = 1;
}

void reset() {
  np = 0;
  memset(acc, 0, sizeof(acc));
  nextEvent = 0.3f;
  flash = 0;
}

void begin(int height) {
  H = height;
  reset();
}

static void splat(float x, float y, const uint8_t *c, float k) {
  float fx = x - 0.5f, fy = y - 0.5f;
  int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
  float tx = fx - x0, ty = fy - y0;
  const float w[4] = {(1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty};
  const int X[4] = {x0, x0 + 1, x0, x0 + 1}, Y[4] = {y0, y0, y0 + 1, y0 + 1};
  for (int i = 0; i < 4; i++) {
    if (X[i] < 0 || Y[i] < 0 || X[i] >= W || Y[i] >= H) continue;
    float *pp = &acc[(Y[i] * W + X[i]) * 3];
    for (int j = 0; j < 3; j++) pp[j] += c[j] * k * w[i];
  }
}

void step(float gx, float gy, float dt) {
  if (dt <= 0) return;
  t += dt;
  // Schütteln: deutliche Abweichung von der geglätteten Schwerkraft -> Schauer
  float k = fminf(1, dt * 3);
  slowX += k * (gx - slowX); slowY += k * (gy - slowY);
  cooldown = fmaxf(0, cooldown - dt);
  if (cooldown <= 0 && sqrtf((gx - slowX) * (gx - slowX) + (gy - slowY) * (gy - slowY)) > 0.6f) { shower(gx, gy); cooldown = 2; }

  nextEvent -= dt;
  if (nextEvent <= 0) { spawn(gx, gy); nextEvent = -logf(1 - frand(0, 0.999f)) / RATE; }

  const int n0 = np;   // Teilchen, die in diesem Schritt entstehen, laufen erst ab dem nächsten
  for (int i = 0; i < n0; i++) {
    Part &o = parts[i];
    int n = (int)ceilf(o.v * dt / DS);
    while (n-- > 0 && !o.dead) {
      if (o.q) o.a += o.q * B / o.p * DS;   // Lorentzkraft: Krümmung = q B / p
      o.x += cosf(o.a) * DS; o.y += sinf(o.a) * DS;
      o.dist += DS;
      o.p -= o.loss * DS * ((o.type == EM || o.type == EP) ? fmaxf(0.4f, o.p * 0.12f) : 1);
      if (o.type < GAMMA) {
        splat(o.x, o.y, COL[o.type], WIDTH[o.type] * DS * 1.3f);
        // Delta-Elektronen: kleine Kringel, die vom Myon abzweigen
        if (o.delta > 0 && frand(0, 1) < o.delta * DS) add(EM, o.x, o.y, o.a + (frand(0, 1) < 0.5f ? 1.2f : -1.2f), frand(1.2f, 2.8f));
      }
      if (o.dist >= o.life) {
        o.dead = true;
        if (o.type == GAMMA) {   // Paarbildung
          float sp = frand(0.05f, 0.25f);
          add(EM, o.x, o.y, o.a - sp, frand(2, 6));
          add(EP, o.x, o.y, o.a + sp, frand(2, 6));
        } else if (o.type == K0) {   // V-Zerfall in Proton und Pion
          float op = frand(0.25f, 0.6f);
          add(PROTON, o.x, o.y, o.a - op, frand(14, 26));
          add(PION, o.x, o.y, o.a + op, frand(6, 14));
        }
      }
      if (o.p < o.pmin || o.x < -2 || o.y < -2 || o.x > W + 2 || o.y > H + 2) o.dead = true;
    }
  }
  int j = 0;
  for (int i = 0; i < np; i++)
    if (!parts[i].dead) parts[j++] = parts[i];
  np = j;
  flash = fmaxf(0, flash - dt * 3);
}

void render(float dt) {
  float fade = expf(-FADE * dt);
  for (int i = 0; i < W * H * 3; i++) acc[i] *= fade;
  const float fl = flash * 30;
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      const float *pp = &acc[(y * W + x) * 3];
      Leds::set(x, y, CRGB((uint8_t)fminf(255, 255 * (1 - expf(-pp[0] / 120)) + fl),
                           (uint8_t)fminf(255, 255 * (1 - expf(-pp[1] / 120)) + fl),
                           (uint8_t)fminf(255, 255 * (1 - expf(-pp[2] / 120)) + fl * 1.1f)));
    }
  // die Köpfe der Spuren leuchten weiß
  for (int i = 0; i < np; i++) {
    const Part &o = parts[i];
    if (o.type >= GAMMA) continue;
    int X = (int)floorf(o.x), Y = (int)floorf(o.y);
    if (X >= 0 && Y >= 0 && X < W && Y < H) Leds::set(X, Y, CRGB(230, 230, 230));
  }
}

}  // namespace Chamber
