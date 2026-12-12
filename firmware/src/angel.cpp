#include "angel.h"
#include "config.h"
#include "leds.h"

namespace Angel {

static const int W = MATRIX_W, HMAX = MATRIX_H_MAX, AW = 13, AH = 15;
static int H = MATRIX_H;

// ---------- Figur (13 x 15, Frontansicht) ----------
static const char *BODY[AH] = {
    "...yYYYYYy...",
    ".............",
    "....hHHHh....",
    "...hHjHjHh...",
    "...hhSSShh...",
    "...hSKSKSh...",
    "...hrSmSrh...",
    "....hsSsh....",
    "....wWWWw....",
    "...wWWWWWw...",
    "...SwWWWwS...",
    "...wWWWWWw...",
    "..wWWWWWWWw..",
    "..wwWWwWWww..",
    ".....S.S.....",
};
static const int EYE_ROW = 5;
static const char *EYES[4] = {"...hSKSKSh...", "...hKSKSSh...", "...hSSKSKh...", "...hSsSsSh..."};   // Mitte, links, rechts, zu
enum { E_MID, E_LEFT, E_RIGHT, E_SHUT };
// linker Flügel (Spalten 0-3), der rechte ist gespiegelt
struct Wing { int r0, n; const char *rows[5]; };
static const Wing WINGS[3] = {
    {5, 5, {"e...", "Ee..", "EEe.", ".EEe", "..Ee"}},   // oben
    {8, 4, {".ee.", "eEEe", "eEEE", ".eEe", ""}},       // Mitte
    {9, 5, {"..e.", ".eEe", "eEE.", "EEe.", "e..."}},   // unten
};
enum { W_UP, W_MID, W_DOWN };
static const uint8_t FLAP[4] = {W_UP, W_MID, W_DOWN, W_MID};

static CRGB pal(char ch) {
  switch (ch) {
    case 'y': return CRGB(150, 100, 20);
    case 'Y': return CRGB(240, 190, 50);
    case 'h': return CRGB(92, 48, 22);
    case 'H': return CRGB(140, 82, 40);
    case 'j': return CRGB(190, 126, 72);
    case 's': return CRGB(190, 138, 116);
    case 'S': return CRGB(238, 194, 164);
    case 'r': return CRGB(240, 150, 140);
    case 'K': return CRGB(64, 38, 32);
    case 'm': return CRGB(196, 76, 80);
    case 'w': return CRGB(140, 146, 170);
    case 'W': return CRGB(228, 230, 238);
    case 'e': return CRGB(150, 160, 190);
    case 'E': return CRGB(246, 248, 255);
  }
  return CRGB::Black;
}
static const CRGB SKY_TOP(1, 3, 10), SKY_BOT(4, 8, 20), STAR(34, 40, 66), GOLD(255, 200, 80);

static char grid[AH][AW];
static void compose(int wing, int eyes) {
  for (int y = 0; y < AH; y++)
    for (int x = 0; x < AW; x++) grid[y][x] = '.';
  const Wing &w = WINGS[wing];
  for (int i = 0; i < w.n; i++)
    for (int x = 0; x < 4; x++) {
      char ch = w.rows[i][x];
      if (ch == '.') continue;
      grid[w.r0 + i][x] = ch;
      grid[w.r0 + i][AW - 1 - x] = ch;
    }
  for (int y = 0; y < AH; y++) {
    const char *src = y == EYE_ROW ? EYES[eyes] : BODY[y];
    for (int x = 0; x < AW; x++)
      if (src[x] != '.') grid[y][x] = src[x];
  }
}

// ---------- Zustand ----------
static float ax_ = 8, ay_ = 14, vx = 0, vy = 0, psi = 0;
static float tx = 8, ty = 14, nextT = 3;
static float flapPh = 0, thrust = 0, blinkT = 3, t = 0;
static int look = E_MID;
static float lastMag = 1;
struct Star { uint8_t x, y; float f, p; };
static Star stars[16];
struct Dust { float x, y, vx, vy, life; };
static const int MAX_DUST = 40;
static Dust dust[MAX_DUST];
static int nDust = 0;

static inline float frand(float a, float b) { return a + (b - a) * ((esp_random() & 0xFFFF) / 65535.0f); }
static inline float angDiff(float a, float b) { return atan2f(sinf(a - b), cosf(a - b)); }

void reset() {
  ax_ = W / 2.0f; ay_ = H / 2.0f; vx = vy = 0; psi = 0;
  tx = ax_; ty = ay_; nextT = 2;
  nDust = 0;
}

void begin(int height) {
  H = height;
  for (auto &s : stars) s = {(uint8_t)(esp_random() % W), (uint8_t)(esp_random() % H), frand(0.3f, 1.2f), frand(0, 6)};
  reset();
}

// Sprite-Koordinate -> Matrix (Drehung um die Mitte des Engels)
static void toWorld(float sx, float sy, float &wx, float &wy) {
  float lx = sx - AW / 2.0f, ly = sy - AH / 2.0f, c = cosf(psi), s = sinf(psi);
  wx = ax_ + lx * c + ly * s;
  wy = ay_ - lx * s + ly * c;
}

static const float G = 30, UP_MAX = 58, SIDE_MAX = 22;

void step(float gx, float gy, float dt) {
  if (dt <= 0) return;
  t += dt;
  const float mag = sqrtf(gx * gx + gy * gy), ga = atan2f(gx, gy);
  lastMag = mag;
  const float c = fabsf(cosf(psi)), s = fabsf(sinf(psi));
  const float ex = c * AW / 2 + s * AH / 2, ey = s * AW / 2 + c * AH / 2;
  const float minX = ex, maxX = W - ex, minY = ey, maxY = H - ey;

  nextT -= dt;
  if (nextT < 0) {
    tx = frand(fminf(minX, maxX), fmaxf(minX, maxX));
    ty = frand(fminf(minY, maxY), fmaxf(minY, maxY));
    nextT = frand(3.5f, 7);
  }

  float ax, ay;
  if (mag < 0.25f) {
    ax = (tx - ax_) * 0.25f - vx * 0.6f;
    ay = (ty - ay_) * 0.25f - vy * 0.6f;
    thrust += (6 - thrust) * dt * 2;
  } else {
    float dax = (tx - ax_) * 1.6f - vx * 2.2f, day = (ty - ay_) * 1.6f - vy * 2.2f;
    float nx = dax - gx * G, ny = day - gy * G;
    // Flügel drücken nur zum Kopf des Engels hin: verdreht muss er sich erst umdrehen
    float bux = -sinf(psi), buy = -cosf(psi);
    float up = nx * bux + ny * buy, side = nx * -buy + ny * bux;
    up = fmaxf(0, fminf(UP_MAX, up));
    side = fmaxf(-SIDE_MAX, fminf(SIDE_MAX, side));
    float align = fmaxf(0, cosf(angDiff(psi, ga)));
    up *= 0.25f + 0.75f * align;
    side *= align;
    ax = gx * G + up * bux + side * -buy;
    ay = gy * G + up * buy + side * bux;
    thrust += (up - thrust) * fminf(1, dt * 6);
  }
  vx += ax * dt; vy += ay * dt;
  float sp = sqrtf(vx * vx + vy * vy);
  if (sp > 22) { vx *= 22 / sp; vy *= 22 / sp; }
  ax_ += vx * dt; ay_ += vy * dt;
  if (maxX < minX) ax_ = W / 2.0f;
  else {
    if (ax_ < minX) { ax_ = minX; vx = fabsf(vx) * 0.3f; }
    if (ax_ > maxX) { ax_ = maxX; vx = -fabsf(vx) * 0.3f; }
  }
  if (maxY < minY) ay_ = H / 2.0f;
  else {
    if (ay_ < minY) { ay_ = minY; vy = fabsf(vy) * 0.3f; }
    if (ay_ > maxY) { ay_ = maxY; vy = -fabsf(vy) * 0.3f; }
  }

  // Kopf gegen die Schwerkraft, leicht in die Flugrichtung geneigt
  if (mag >= 0.25f) {
    float sideV = vx * cosf(ga) - vy * sinf(ga);
    float lean = fmaxf(-0.3f, fminf(0.3f, sideV * 0.035f));
    psi += angDiff(ga - lean, psi) * fminf(1, dt * 2.6f);
  }

  // Flügelschlag nach Kraftbedarf; bei jedem Abschlag goldener Glitzer
  float rate = 1.2f + thrust / UP_MAX * 7;
  int before = (int)flapPh;
  flapPh += dt * rate;
  if (flapPh > 4000) flapPh -= 4000;
  if ((int)flapPh != before && FLAP[(int)flapPh % 4] == W_DOWN && mag >= 0.25f) {
    float hx, hy;
    toWorld(6.5f, 14, hx, hy);
    for (int i = 0; i < 2 && nDust < MAX_DUST; i++)
      dust[nDust++] = {hx + frand(-2, 2), hy + frand(-0.5f, 0.5f), frand(-1.5f, 1.5f) + gx * 2, frand(-1.5f, 1.5f) + gy * 2, frand(1.2f, 2.2f)};
  }

  blinkT -= dt;
  if (blinkT < -0.14f) blinkT = frand(2.5f, 6);
  float lat = vx * cosf(psi) - vy * sinf(psi);
  look = lat > 3 ? E_RIGHT : lat < -3 ? E_LEFT : E_MID;

  for (int i = 0; i < nDust; i++) {
    Dust &d = dust[i];
    d.vx += gx * 6 * dt; d.vy += gy * 6 * dt;
    d.vx *= 1 - dt * 0.8f; d.vy *= 1 - dt * 0.8f;
    d.x += d.vx * dt; d.y += d.vy * dt; d.life -= dt;
  }
  for (int i = nDust - 1; i >= 0; i--)
    if (dust[i].life <= 0) dust[i] = dust[--nDust];
}

// ---------- Zeichnen ----------
static CRGB buf[W * HMAX];
static uint8_t mask[W * HMAX];

static void blendPx(int x, int y, const CRGB &col, float a) {
  if (x < 0 || y < 0 || x >= W || y >= H || a <= 0) return;
  a = fminf(1, a);
  CRGB &p = buf[y * W + x];
  p.r = (uint8_t)(col.r * a + p.r * (1 - a));
  p.g = (uint8_t)(col.g * a + p.g * (1 - a));
  p.b = (uint8_t)(col.b * a + p.b * (1 - a));
}

static void glow(float gx, float gy, float R, float I, const CRGB &col) {
  for (int y = (int)floorf(gy - R); y <= gy + R; y++)
    for (int x = (int)floorf(gx - R); x <= gx + R; x++) {
      if (x < 0 || y < 0 || x >= W || y >= H) continue;
      float d = sqrtf((x + 0.5f - gx) * (x + 0.5f - gx) + (y + 0.5f - gy) * (y + 0.5f - gy));
      if (d >= R) continue;
      float L = powf(1 - d / R, 1.8f) * I;
      CRGB &p = buf[y * W + x];
      p.r = (uint8_t)fminf(255, p.r + col.r * L);
      p.g = (uint8_t)fminf(255, p.g + col.g * L);
      p.b = (uint8_t)fminf(255, p.b + col.b * L);
    }
}

void render() {
  // Himmel und Sterne
  for (int y = 0; y < H; y++) {
    float k = y / (float)(H - 1);
    CRGB c(SKY_TOP.r + (SKY_BOT.r - SKY_TOP.r) * k, SKY_TOP.g + (SKY_BOT.g - SKY_TOP.g) * k, SKY_TOP.b + (SKY_BOT.b - SKY_TOP.b) * k);
    for (int x = 0; x < W; x++) buf[y * W + x] = c;
  }
  for (auto &s : stars)
    if (s.y < H) blendPx(s.x, s.y, STAR, 0.35f + 0.65f * fabsf(sinf(t * s.f + s.p)));
  for (int i = 0; i < nDust; i++)
    blendPx((int)floorf(dust[i].x), (int)floorf(dust[i].y), GOLD, fminf(1, dust[i].life) * (0.6f + 0.4f * sinf(t * 20 + dust[i].x)));

  // Figur zusammensetzen und gedreht abtasten (5 Punkte je LED für saubere Kanten)
  // sinkt er (kaum Kraft nötig), gleitet er mit erhobenen Flügeln
  int wing = (thrust < 4 && lastMag >= 0.25f) ? W_UP : FLAP[(int)flapPh % 4];
  compose(wing, blinkT < 0 ? E_SHUT : look);
  memset(mask, 0, sizeof(mask));
  static int16_t px[24 * 24], py[24 * 24];
  static CRGB pc[24 * 24];
  int n = 0;
  const float c = cosf(psi), s = sinf(psi);
  const bool crisp = fabsf(sinf(psi * 2)) < 1e-4f;
  const float bob = FLAP[(int)flapPh % 4] == W_DOWN ? -0.8f : 0;
  static const float SX[5] = {0.5f, 0.22f, 0.78f, 0.22f, 0.78f}, SY[5] = {0.5f, 0.22f, 0.22f, 0.78f, 0.78f};
  for (int y = (int)floorf(ay_ - 11); y <= ay_ + 11; y++)
    for (int x = (int)floorf(ax_ - 11); x <= ax_ + 11; x++) {
      if (x < 0 || y < 0 || x >= W || y >= H || n >= 24 * 24) continue;
      char chs[5];
      int cnt[5] = {0}, kinds = 0;
      char center = 0;
      for (int k = 0; k < (crisp ? 1 : 5); k++) {
        float dx = x + SX[k] - ax_, dy = y + SY[k] - ay_;
        float lx = dx * c - dy * s, ly = dx * s + dy * c - bob;
        int sx = (int)floorf(lx + AW / 2.0f), sy = (int)floorf(ly + AH / 2.0f);
        if (sx < 0 || sx >= AW || sy < 0 || sy >= AH) continue;
        char ch = grid[sy][sx];
        if (ch == '.') continue;
        if (k == 0) center = ch;
        int j = 0;
        while (j < kinds && chs[j] != ch) j++;
        if (j == kinds) { chs[kinds] = ch; cnt[kinds] = 0; kinds++; }
        cnt[j]++;
      }
      if (!kinds) continue;
      int b = 0;
      for (int j = 1; j < kinds; j++)
        if (cnt[j] > cnt[b]) b = j;
      if (crisp || cnt[b] >= 3 || (cnt[b] >= 2 && center == chs[b])) {
        px[n] = x; py[n] = y; pc[n] = pal(chs[b]); n++;
        mask[y * W + x] = 1;
      }
    }
  // dunkler Saum um den Engel
  for (int i = 0; i < n; i++)
    for (int dy = -1; dy <= 1; dy++)
      for (int dx = -1; dx <= 1; dx++) {
        int X = px[i] + dx, Y = py[i] + dy;
        if (X < 0 || Y < 0 || X >= W || Y >= H || mask[Y * W + X]) continue;
        mask[Y * W + X] = 2;   // nur einmal abdunkeln
        float f = (dx && dy) ? 0.55f : 0.3f;
        CRGB &p = buf[Y * W + X];
        p.r *= f; p.g *= f; p.b *= f;
      }
  // Leuchten, am Heiligenschein golden
  float hx, hy;
  toWorld(6.5f, 0.5f, hx, hy);
  glow(ax_, ay_, 9, 0.05f, CRGB(200, 210, 255));
  glow(hx, hy, 4, 0.18f + 0.04f * sinf(t * 2.2f), GOLD);
  for (int i = 0; i < n; i++) buf[py[i] * W + px[i]] = pc[i];

  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) Leds::set(x, y, buf[y * W + x]);
}

}  // namespace Angel
