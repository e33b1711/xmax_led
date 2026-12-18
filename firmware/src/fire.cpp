#include "fire.h"
#include "config.h"
#include "leds.h"

namespace Fire {

static const int W = MATRIX_W, HMAX = MATRIX_H_MAX, NMAX = W * HMAX;
static int H = MATRIX_H;

enum Cell : uint8_t { EMPTY, GRASS, BUSH, TREE, BURNING, ASH, ROCK };
static const float FR = 25;   // Simulationsschritte je Sekunde: Aufheizen, Flamme und Glut gehen weich ineinander über

// je Bewuchs (Index GRASS..TREE): Hitze bis zur Zündung, Brenndauer, Hitzeabgabe je Schritt, Glutdauer
struct Fuel { float need, burn, out, ember; };
static const Fuel FUEL[4] = {
    {0, 0, 0, 0},
    {0.55f, 0.5f * FR, 1.4f / FR, 0.3f * FR},   // Gras: zündet leicht, brennt kurz
    {1.0f, 0.8f * FR, 1.6f / FR, 0.8f * FR},    // Busch
    {1.6f, 1.2f * FR, 2.0f / FR, 2.0f * FR},    // Wald: braucht viel Hitze, glüht lange nach
};
static inline bool isFuel(uint8_t s) { return s >= GRASS && s <= TREE; }

static uint8_t st[NMAX], nst[NMAX];
static uint8_t soil[NMAX];    // was hier auf Dauer wächst: Wiese, Busch, Wald oder Fels
static uint8_t fuel[NMAX];    // was brennt bzw. gebrannt hat (für Brenndauer und Glut)
static float tt[NMAX];        // Restzeit (Feuer, Glut) bzw. Alter (Bewuchs), in Schritten
static float heat[NMAX], flash[NMAX], shade[NMAX];
static float led[NMAX * 3];   // angezeigte Farbe, läuft weich der Zielfarbe nach
static float windA = 0, windS = 0, windTA = 0, windTS = 0;
static float acc = 0, t = 0, cooldown = 0;
static int calm = 0, strikes = 0;
static float slowX = 0, slowY = 1;

static inline float frand(float a, float b) { return a + (b - a) * ((esp_random() & 0xFFFF) / 65535.0f); }
static inline int irand(int n) { return esp_random() % n; }

// weiches Rauschen für zusammenhängende Flecken (Gitterweite cw x ch, geglättet interpoliert)
struct Noise {
  static const int GMAX = 12 * 12;
  float g[GMAX];
  int gw, cw, ch;
  void init(int cw_, int ch_) {
    cw = cw_; ch = ch_;
    gw = W / cw + 2;
    int gh = H / ch + 2;
    for (int i = 0; i < gw * gh && i < GMAX; i++) g[i] = frand(0, 1);
  }
  float at(int X, int Y) const { return g[Y * gw + X]; }
  float operator()(int x, int y) const {
    float fx = (float)x / cw, fy = (float)y / ch;
    int x0 = (int)fx, y0 = (int)fy;
    float a = fx - x0, b = fy - y0;
    a = a * a * (3 - 2 * a); b = b * b * (3 - 2 * b);
    return (at(x0, y0) * (1 - a) + at(x0 + 1, y0) * a) * (1 - b) + (at(x0, y0 + 1) * (1 - a) + at(x0 + 1, y0 + 1) * a) * b;
  }
};

static void newWind() {
  windTA = frand(0, 6.283f);
  windTS = frand(0, 1) < 0.25f ? frand(0, 0.2f) : frand(0.3f, 0.9f);
}

static void ignite(int i) {
  if (isFuel(st[i])) { fuel[i] = st[i]; st[i] = BURNING; tt[i] = FUEL[fuel[i]].burn; }
  flash[i] = 1;
}

static void strike() {
  for (int k = 0; k < 40; k++) {
    int i = irand(W * H);
    if (isFuel(st[i])) { ignite(i); strikes++; return; }
  }
}

void reset() {
  memset(heat, 0, sizeof(heat));
  memset(flash, 0, sizeof(flash));
  memset(led, 0, sizeof(led));
  calm = 0; strikes = 0; acc = 0;
  static Noise veg, rock;
  veg.init(5, 6);
  rock.init(4, 5);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      int i = y * W + x;
      float v = veg(x, y) + frand(-0.12f, 0.12f);
      shade[i] = frand(0, 1);
      if (rock(x, y) > 0.78f) { st[i] = soil[i] = ROCK; continue; }
      st[i] = soil[i] = v < 0.35f ? GRASS : v < 0.6f ? BUSH : TREE;
      tt[i] = frand(40, 200);
      if (frand(0, 1) < 0.03f) st[i] = EMPTY;
    }
  newWind();
  windA = windTA; windS = windTS;
}

void begin(int height) {
  H = height;
  reset();
}

static const int8_t NB8[8][2] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
static const int8_t NB4[4][2] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}};

static void tick(float gx, float gy) {
  const int N = W * H;
  // Wind dreht und ändert die Stärke langsam, ab und zu kommt ein neuer
  if (frand(0, 1) < 0.04f / FR) newWind();
  float da = fmodf(windTA - windA + 9.42f, 6.283f) - 3.14f;
  windA += da * 0.2f / FR;
  windS += (windTS - windS) * 0.2f / FR;
  // Antrieb: Wind plus Auftrieb gegen die Schwerkraft
  const float px = cosf(windA) * windS - gx * 0.35f, py = sinf(windA) * windS - gy * 0.35f;

  memcpy(nst, st, N);
  int grown = 0, land = 0, fires = 0;
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      const int i = y * W + x;
      const uint8_t s = st[i];
      if (s != ROCK) land++;
      if (s == soil[i]) grown++;   // wieder so bewachsen, wie der Boden es hergibt
      if (s == BURNING) {
        fires++;
        const Fuel &F = FUEL[fuel[i]];
        for (auto &d : NB8) {
          int X = x + d[0], Y = y + d[1];
          if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
          int j = Y * W + X;
          if (!isFuel(st[j])) continue;
          bool diag = d[0] && d[1];
          float len = diag ? 1.4142f : 1;
          float push = (d[0] * px + d[1] * py) / len;   // > 0: Nachbar liegt in Windrichtung
          float k = constrain(1 + 1.6f * push, 0.25f, 2.4f);
          heat[j] += F.out * k * (diag ? 0.5f : 1) * frand(0.6f, 1.4f);
        }
        if (--tt[i] <= 0) { nst[i] = ASH; tt[i] = F.ember * frand(0.7f, 1.3f); }
      } else if (s == ASH) {
        tt[i]--;
        if (tt[i] < -2.5f * FR) { nst[i] = EMPTY; tt[i] = 0; }   // Asche liegt noch gut 2 s
      } else if (s == EMPTY || isFuel(s)) {
        // Nachwachsen: erst Gras, dann (wo der Boden es hergibt) Busch, dann Wald
        tt[i]++;
        int n = 0;
        for (auto &d : NB4) {
          int X = x + d[0], Y = y + d[1];
          if (X >= 0 && Y >= 0 && X < W && Y < H && isFuel(st[Y * W + X])) n++;
        }
        float r = frand(0, 1);
        if (s == EMPTY && r < (0.12f + n * 0.2f) / FR) { nst[i] = GRASS; tt[i] = 0; shade[i] = frand(0, 1); }
        else if (s == GRASS && soil[i] >= BUSH && soil[i] != ROCK && tt[i] > 2 * FR && r < 0.3f / FR) { nst[i] = BUSH; tt[i] = 0; }
        else if (s == BUSH && soil[i] == TREE && tt[i] > 3 * FR && r < 0.25f / FR) { nst[i] = TREE; tt[i] = 0; }
      }
    }
  for (int i = 0; i < N; i++) {
    if (isFuel(nst[i]) && heat[i] >= FUEL[nst[i]].need) { fuel[i] = nst[i]; nst[i] = BURNING; tt[i] = FUEL[fuel[i]].burn; }
    if (!isFuel(nst[i])) heat[i] = 0;
    else heat[i] *= 0.973f;   // Hitze verfliegt, wenn das Feuer nicht nachlegt (halb je s)
  }
  memcpy(st, nst, N);
  for (int i = 0; i < N; i++) flash[i] *= 0.75f;
  calm = fires ? 0 : calm + 1;
  float dens = land ? (float)grown / land : 0;
  // Blitz, wenn die Landschaft wieder weitgehend nachgewachsen ist und eine Weile nichts brennt
  bool due = strikes == 0 ? calm > FR : (calm > 3 * FR && dens > 0.8f) || calm > 25 * FR;
  if (!fires && due) { newWind(); strike(); }
}

void step(float gx, float gy, float dt) {
  if (dt <= 0) return;
  t += dt;
  // Schütteln: deutliche Abweichung von der geglätteten Schwerkraft -> Blitze
  float k = fminf(1, dt * 3);
  slowX += k * (gx - slowX); slowY += k * (gy - slowY);
  cooldown = fmaxf(0, cooldown - dt);
  if (cooldown <= 0 && sqrtf((gx - slowX) * (gx - slowX) + (gy - slowY) * (gy - slowY)) > 0.6f) {
    for (int n = 0; n < 3; n++) strike();
    cooldown = 2;
  }
  acc += dt * FR;
  for (int n = 0; acc >= 1 && n < 4; n++) { acc -= 1; tick(gx, gy); }
  if (acc > 1) acc = 0;
}

void render(float dt) {
  const int N = W * H;
  const float kk = 1 - expf(-24 * dt);
  for (int i = 0; i < N; i++) {
    const uint8_t s = st[i];
    const float sh = shade[i] * 0.25f + 0.875f;
    float r = 0, g = 0, b = 0;
    if (isFuel(s)) {
      static const float C[4][3] = {{0, 0, 0}, {170, 210, 0}, {0, 170, 0}, {0, 45, 40}};   // Gras Gelbgrün, Busch Grün, Wald dunkles Blaugrün
      // vor der Front heizt sich der Bewuchs auf und färbt sich nach und nach orange
      float h = fminf(1, heat[i] / FUEL[s].need), m = 0.75f * h * h;
      r = C[s][0] * sh * (1 - m) + 255 * m;
      g = C[s][1] * sh * (1 - m) + 90 * m;
      b = C[s][2] * sh * (1 - m);
    } else if (s == ROCK) {   // Fels: kühles Schieferblau
      r = 18 * sh; g = 22 * sh; b = 60 * sh;
    } else if (s == BURNING) {   // Flamme: frisch entzündet Weißgelb, dann Orange, flackert leicht
      float h = constrain(tt[i] / FUEL[fuel[i]].burn + frand(-0.1f, 0.1f), 0.0f, 1.0f);
      r = 255; g = 70 + 180 * h * h; b = 140 * h * h * h;
    } else if (s == ASH && tt[i] > 0) {   // Glut: dunkles Rot, glimmt
      float e = fminf(1, tt[i] / FUEL[fuel[i]].ember) * (0.75f + 0.25f * sinf(t * 9 + i * 1.7f));
      r = 30 + 110 * e;
    }
    if (flash[i] > 0.05f) {   // Blitz
      float f = 255 * flash[i];
      r = fmaxf(r, f); g = fmaxf(g, f); b = fmaxf(b, f);
    }
    float *p = &led[i * 3];
    p[0] += (r - p[0]) * kk; p[1] += (g - p[1]) * kk; p[2] += (b - p[2]) * kk;
    Leds::set(i % W, i / W, CRGB((uint8_t)constrain(p[0], 0.0f, 255.0f), (uint8_t)constrain(p[1], 0.0f, 255.0f),
                                 (uint8_t)constrain(p[2], 0.0f, 255.0f)));
  }
}

}  // namespace Fire
