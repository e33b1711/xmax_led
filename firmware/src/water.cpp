#include "water.h"
#include "config.h"
#include "leds.h"

namespace Water {

// Gitter: eine Zelle je LED plus ein fester Rand ringsum (die Matrix ist ein geschlossenes Gefäß)
static const int W = MATRIX_W, HMAX = MATRIX_H_MAX;
static const int NX = W + 2, NYMAX = HMAX + 2, CELLS_MAX = NX * NYMAX;
static const float R = 0.4f;            // Teilchenradius in Zellen (= LEDs), ~1,8 Teilchen je LED
static const float G = 250.0f;          // LEDs/s² bei 1 g
static const int SUB = 2;               // Teilschritte je Bild
static const int SOLVE_ITERS = 20;
static const float OVER = 1.9f;         // Überrelaxation des Druckausgleichs
static const float FLIP = 0.9f;         // Anteil FLIP gegenüber PIC (höher = lebhafter)
static const int CAP = 700;             // höchstens so viele Teilchen (halb voll: ~420)
static const float MAX_ACC = 1500.0f;   // Schütteln/Drehen begrenzen, damit nichts explodiert

enum : uint8_t { FLUID, AIR, SOLID };

static int H = MATRIX_H, NY = MATRIX_H + 2, CELLS = NX * (MATRIX_H + 2);
// Puffer liegen auf dem Heap (zusammen ~25 kB), der statische RAM ist zu knapp
static float *u, *v, *du, *dv, *pu, *pv, *s, *dens, *pos, *vel, *ledCount, *ledSpeed;
static uint8_t *type;
static float rest = 0;
static int num = 0;
static float perLed = 1;
static float fillFrac = 0.5f;

// Nachbarsuche für das Auseinanderschieben
static const float H_INV = 1.0f / (2.2f * R);
static const int HX = (int)(NX * H_INV) + 1, HYMAX = (int)(NYMAX * H_INV) + 1;
static int hY = 1;
static int16_t *hCount, *hFirst, *hIds;

static float lastSpin = 0, alpha = 0;

static inline int clampi(int a, int lo, int hi) { return a < lo ? lo : (a > hi ? hi : a); }

static void fill() {
  for (int i = 0; i < NX; i++)
    for (int j = 0; j < NY; j++) {
      bool solid = i == 0 || i == NX - 1 || j == 0 || j == NY - 1;
      s[i * NY + j] = solid ? 0 : 1;
    }
  for (int c = 0; c < CELLS; c++) u[c] = v[c] = 0;
  rest = 0;
  num = 0;
  // dicht gepackt (hexagonal) von unten auffüllen
  const float dx = 2 * R, dy = 0.8660254f * dx;
  float yTop = 1 + H * (1 - fillFrac);
  int row = 0;
  for (float y = NY - 1 - R - 0.01f; y > yTop + R && num < CAP; y -= dy, row++)
    for (float x = 1 + R + (row % 2 ? R : 0); x < NX - 1 - R && num < CAP; x += dx) {
      pos[2 * num] = x;
      pos[2 * num + 1] = y;
      vel[2 * num] = vel[2 * num + 1] = 0;
      num++;
    }
  perLed = 1.0f / (dx * dy);
}

static float *allocF(int n) { return (float *)calloc(n, sizeof(float)); }

void begin(int height, float f) {
  if (!u) {
    u = allocF(CELLS_MAX); v = allocF(CELLS_MAX); du = allocF(CELLS_MAX); dv = allocF(CELLS_MAX);
    pu = allocF(CELLS_MAX); pv = allocF(CELLS_MAX); s = allocF(CELLS_MAX); dens = allocF(CELLS_MAX);
    pos = allocF(2 * CAP); vel = allocF(2 * CAP);
    ledCount = allocF(W * HMAX); ledSpeed = allocF(W * HMAX);
    type = (uint8_t *)calloc(CELLS_MAX, 1);
    hCount = (int16_t *)calloc(HX * HYMAX, sizeof(int16_t));
    hFirst = (int16_t *)calloc(HX * HYMAX + 1, sizeof(int16_t));
    hIds = (int16_t *)calloc(CAP, sizeof(int16_t));
  }
  H = height;
  NY = H + 2;
  CELLS = NX * NY;
  hY = (int)(NY * H_INV) + 1;
  fillFrac = f;
  fill();
}

void refill() { fill(); }
int count() { return num; }

static void integrate(float gx, float gy, float w, float a, float dt) {
  const float maxv = 0.6f / dt;
  const float cx = 1 + W / 2.0f, cy = 1 + H / 2.0f;
  for (int i = 0; i < num; i++) {
    float vx = vel[2 * i], vy = vel[2 * i + 1];
    float rx = pos[2 * i] - cx, ry = pos[2 * i + 1] - cy;
    // im mitgedrehten Gefäß: Coriolis-, Euler- und Fliehkraft
    float ax = gx + 2 * w * vy + a * ry + w * w * rx;
    float ay = gy - 2 * w * vx - a * rx + w * w * ry;
    float am = sqrtf(ax * ax + ay * ay);
    if (am > MAX_ACC) { ax *= MAX_ACC / am; ay *= MAX_ACC / am; }
    vx += ax * dt;
    vy += ay * dt;
    float sp = sqrtf(vx * vx + vy * vy);
    if (sp > maxv) { vx *= maxv / sp; vy *= maxv / sp; }
    vel[2 * i] = vx;
    vel[2 * i + 1] = vy;
    pos[2 * i] += vx * dt;
    pos[2 * i + 1] += vy * dt;
  }
}

static inline int hashCell(float x, float y) {
  int xi = clampi((int)(x * H_INV), 0, HX - 1), yi = clampi((int)(y * H_INV), 0, hY - 1);
  return xi * hY + yi;
}

static void pushApart(int iters) {
  const int nh = HX * hY;
  for (int c = 0; c < nh; c++) hCount[c] = 0;
  for (int i = 0; i < num; i++) hCount[hashCell(pos[2 * i], pos[2 * i + 1])]++;
  int first = 0;
  for (int c = 0; c < nh; c++) { first += hCount[c]; hFirst[c] = first; }
  hFirst[nh] = first;
  for (int i = 0; i < num; i++) {
    int c = hashCell(pos[2 * i], pos[2 * i + 1]);
    hFirst[c]--;
    hIds[hFirst[c]] = i;
  }
  const float minD = 2 * R, minD2 = minD * minD;
  for (int it = 0; it < iters; it++)
    for (int i = 0; i < num; i++) {
      float px = pos[2 * i], py = pos[2 * i + 1];
      int pxi = (int)(px * H_INV), pyi = (int)(py * H_INV);
      int xa = max(pxi - 1, 0), ya = max(pyi - 1, 0), xb = min(pxi + 1, HX - 1), yb = min(pyi + 1, hY - 1);
      for (int xi = xa; xi <= xb; xi++)
        for (int yi = ya; yi <= yb; yi++) {
          int c = xi * hY + yi;
          for (int k = hFirst[c]; k < hFirst[c + 1]; k++) {
            int id = hIds[k];
            if (id == i) continue;
            float dx = pos[2 * id] - px, dy = pos[2 * id + 1] - py;
            float d2 = dx * dx + dy * dy;
            if (d2 > minD2 || d2 == 0) continue;
            float d = sqrtf(d2), f = 0.5f * (minD - d) / d;
            dx *= f;
            dy *= f;
            pos[2 * i] -= dx;
            pos[2 * i + 1] -= dy;
            pos[2 * id] += dx;
            pos[2 * id + 1] += dy;
            px = pos[2 * i];
            py = pos[2 * i + 1];
          }
        }
    }
}

static void collide() {
  const float lo = 1 + R, hiX = NX - 1 - R, hiY = NY - 1 - R;
  for (int i = 0; i < num; i++) {
    float &x = pos[2 * i], &y = pos[2 * i + 1];
    if (x < lo) { x = lo; vel[2 * i] = 0; }
    if (x > hiX) { x = hiX; vel[2 * i] = 0; }
    if (y < lo) { y = lo; vel[2 * i + 1] = 0; }
    if (y > hiY) { y = hiY; vel[2 * i + 1] = 0; }
  }
}

static void transfer(bool toGrid) {
  const int n = NY;
  if (toGrid) {
    for (int c = 0; c < CELLS; c++) {
      pu[c] = u[c];
      pv[c] = v[c];
      du[c] = dv[c] = u[c] = v[c] = 0;
      type[c] = s[c] == 0 ? SOLID : AIR;
    }
    for (int i = 0; i < num; i++) {
      int c = clampi((int)pos[2 * i], 0, NX - 1) * n + clampi((int)pos[2 * i + 1], 0, NY - 1);
      if (type[c] == AIR) type[c] = FLUID;
    }
  }
  for (int comp = 0; comp < 2; comp++) {
    const float ox = comp == 0 ? 0 : 0.5f, oy = comp == 0 ? 0.5f : 0;
    float *g = comp == 0 ? u : v, *pg = comp == 0 ? pu : pv, *d = comp == 0 ? du : dv;
    const int off = comp == 0 ? n : 1;
    for (int i = 0; i < num; i++) {
      float x = fminf(fmaxf(pos[2 * i], 1), NX - 1), y = fminf(fmaxf(pos[2 * i + 1], 1), NY - 1);
      int x0 = min((int)floorf(x - ox), NX - 2), y0 = min((int)floorf(y - oy), NY - 2);
      float tx = (x - ox) - x0, ty = (y - oy) - y0;
      int x1 = min(x0 + 1, NX - 2), y1 = min(y0 + 1, NY - 2);
      float sx = 1 - tx, sy = 1 - ty;
      float d0 = sx * sy, d1 = tx * sy, d2 = tx * ty, d3 = sx * ty;
      int n0 = x0 * n + y0, n1 = x1 * n + y0, n2 = x1 * n + y1, n3 = x0 * n + y1;
      if (toGrid) {
        float pvl = vel[2 * i + comp];
        g[n0] += pvl * d0; d[n0] += d0;
        g[n1] += pvl * d1; d[n1] += d1;
        g[n2] += pvl * d2; d[n2] += d2;
        g[n3] += pvl * d3; d[n3] += d3;
      } else {
        float v0 = (type[n0] != AIR || type[n0 - off] != AIR) ? 1 : 0;
        float v1 = (type[n1] != AIR || type[n1 - off] != AIR) ? 1 : 0;
        float v2 = (type[n2] != AIR || type[n2 - off] != AIR) ? 1 : 0;
        float v3 = (type[n3] != AIR || type[n3 - off] != AIR) ? 1 : 0;
        float ds = v0 * d0 + v1 * d1 + v2 * d2 + v3 * d3;
        if (ds > 0) {
          float pic = (v0 * d0 * g[n0] + v1 * d1 * g[n1] + v2 * d2 * g[n2] + v3 * d3 * g[n3]) / ds;
          float corr = (v0 * d0 * (g[n0] - pg[n0]) + v1 * d1 * (g[n1] - pg[n1]) + v2 * d2 * (g[n2] - pg[n2]) +
                        v3 * d3 * (g[n3] - pg[n3])) / ds;
          float vl = vel[2 * i + comp];
          vel[2 * i + comp] = (1 - FLIP) * pic + FLIP * (vl + corr);
        }
      }
    }
    if (toGrid) {
      for (int c = 0; c < CELLS; c++)
        if (d[c] > 0) g[c] /= d[c];
      for (int i = 0; i < NX; i++)
        for (int j = 0; j < NY; j++) {
          int c = i * n + j;
          bool solid = type[c] == SOLID;
          if (comp == 0 && (solid || (i > 0 && type[c - n] == SOLID))) u[c] = pu[c];
          if (comp == 1 && (solid || (j > 0 && type[c - 1] == SOLID))) v[c] = pv[c];
        }
    }
  }
}

static void density() {
  const int n = NY;
  for (int c = 0; c < CELLS; c++) dens[c] = 0;
  for (int i = 0; i < num; i++) {
    float x = fminf(fmaxf(pos[2 * i], 1), NX - 1), y = fminf(fmaxf(pos[2 * i + 1], 1), NY - 1);
    int x0 = (int)floorf(x - 0.5f), y0 = (int)floorf(y - 0.5f);
    float tx = (x - 0.5f) - x0, ty = (y - 0.5f) - y0;
    int x1 = min(x0 + 1, NX - 2), y1 = min(y0 + 1, NY - 2);
    float sx = 1 - tx, sy = 1 - ty;
    dens[x0 * n + y0] += sx * sy;
    dens[x1 * n + y0] += tx * sy;
    dens[x1 * n + y1] += tx * ty;
    dens[x0 * n + y1] += sx * ty;
  }
  if (rest == 0) {
    float sum = 0;
    int cnt = 0;
    for (int c = 0; c < CELLS; c++)
      if (type[c] == FLUID) { sum += dens[c]; cnt++; }
    if (cnt > 0) rest = sum / cnt;
  }
}

static void solve() {
  const int n = NY;
  for (int it = 0; it < SOLVE_ITERS; it++)
    for (int i = 1; i < NX - 1; i++)
      for (int j = 1; j < NY - 1; j++) {
        int c = i * n + j;
        if (type[c] != FLUID) continue;
        int l = c - n, r = c + n, b = c - 1, t = c + 1;
        float s0 = s[l], s1 = s[r], s2 = s[b], s3 = s[t], ss = s0 + s1 + s2 + s3;
        if (ss == 0) continue;
        float div = u[r] - u[c] + v[t] - v[c];
        if (rest > 0) {
          float comp = dens[c] - rest;
          if (comp > 0) div -= comp;
        }
        float p = -div / ss * OVER;
        u[c] -= s0 * p;
        u[r] += s1 * p;
        v[c] -= s2 * p;
        v[t] += s3 * p;
      }
}

void step(float gx, float gy, float spin, float dt) {
  if (dt <= 0) return;
  // Winkelbeschleunigung aus der Drehrate, geglättet (der Gyro rauscht)
  float a = (spin - lastSpin) / dt;
  lastSpin = spin;
  alpha += 0.3f * (fminf(fmaxf(a, -60.0f), 60.0f) - alpha);
  const float sdt = dt / SUB;
  for (int k = 0; k < SUB; k++) {
    integrate(gx * G, gy * G, spin, alpha, sdt);
    pushApart(2);
    collide();
    transfer(true);
    density();
    solve();
    transfer(false);
  }
}

// Wasserfarbe und Schaumfarbe (schnell bewegtes Wasser wird heller)
static const CRGB COLORS[N_COLORS][2] = {
    {CRGB(20, 95, 255), CRGB(170, 225, 255)},   // Blau
    {CRGB(0, 170, 160), CRGB(160, 255, 230)},   // Türkis
    {CRGB(20, 200, 40), CRGB(190, 255, 150)},   // Grün
    {CRGB(130, 30, 255), CRGB(235, 170, 255)},  // Lila
    {CRGB(255, 70, 0), CRGB(255, 210, 90)},     // Lava
};

void render(uint8_t colorIdx) {
  const CRGB base = COLORS[colorIdx % N_COLORS][0], foam = COLORS[colorIdx % N_COLORS][1];
  for (int c = 0; c < W * H; c++) ledCount[c] = ledSpeed[c] = 0;
  for (int i = 0; i < num; i++) {
    int lx = (int)(pos[2 * i] - 1), ly = (int)(pos[2 * i + 1] - 1);
    if (lx < 0 || ly < 0 || lx >= W || ly >= H) continue;
    ledCount[lx * H + ly]++;
    ledSpeed[lx * H + ly] += sqrtf(vel[2 * i] * vel[2 * i] + vel[2 * i + 1] * vel[2 * i + 1]);
  }
  for (int x = 0; x < W; x++)
    for (int y = 0; y < H; y++) {
      int c = x * H + y;
      if (ledCount[c] <= 0) continue;
      float lvl = fmaxf(0.22f, fminf(1.0f, ledCount[c] / (0.55f * perLed)));
      float m = fminf(1.0f, ledSpeed[c] / ledCount[c] / 40.0f) * 0.7f;
      CRGB col;
      col.r = (uint8_t)((base.r * (1 - m) + foam.r * m) * lvl);
      col.g = (uint8_t)((base.g * (1 - m) + foam.g * m) * lvl);
      col.b = (uint8_t)((base.b * (1 - m) + foam.b * m) * lvl);
      Leds::set(x, y, col);
    }
}

}  // namespace Water
