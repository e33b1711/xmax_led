#include "claude.h"
#include "config.h"
#include "leds.h"

namespace Claude {

static const int W = MATRIX_W, HMAX = MATRIX_H_MAX, NMAX = W * HMAX;
static int H = MATRIX_H;

struct Col { uint8_t r, g, b; };
static const Col BODY{255, 58, 16}, LID{100, 16, 4};   // Rotorange; geschlossene Augen dunkler
static const Col HAT{200, 0, 45}, FUR{210, 210, 205};  // Mütze rot, Rand und Bommel weiß
static const Col STAR{255, 200, 0}, ZZZ{110, 150, 255}, SNOW{95, 115, 150}, SPIN{255, 110, 40};
static const Col GOLD{255, 170, 0}, BLUE{20, 70, 255}, LIDC{60, 120, 255}, PINK{255, 20, 130}, SILVER{170, 180, 215};
static const Col PURPLE{150, 0, 255}, RED{255, 0, 0}, GREEN{0, 150, 25}, DKGREEN{0, 70, 12}, TRUNK{140, 40, 0};
static const Col FRAME{70, 75, 100}, KEYS{120, 125, 150}, OKC{0, 220, 60}, ICE{130, 175, 255}, ICE2{60, 95, 210};
static const Col WATER{30, 80, 255}, CARROT{255, 120, 0}, CARROT2{160, 70, 0}, TWIG{120, 40, 0}, BALLC{0, 190, 255};
static const Col WHITE{255, 255, 255};

static uint8_t tgt[NMAX * 3];   // Zielfarbe dieses Bildes
static float led[NMAX * 3];     // angezeigte Farbe, läuft weich nach
static float t = 0, dtNow = 0;
static float slowX = 0, slowY = 1, jerkT = 0, shakeWin = 0, cooldown = 0;
static int jerks = 0;

static inline float frand(float a, float b) { return a + (b - a) * ((esp_random() & 0xFFFF) / 65535.0f); }
static inline int irand(int n) { return esp_random() % n; }
static inline int rnd0(float x) { return (int)floorf(x + 0.5f); }   // wie Math.round
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float sgn(float v) { return v > 0 ? 1.0f : v < 0 ? -1.0f : 0.0f; }

// ---------- Lage: vier Ausrichtungen, der Boden liegt immer unten ----------
// virtuelles Bild: hochkant W x H oder quer H x W; u nach rechts, v nach unten
static int ori = 0, oriCand = 0;
static float oriTime = 0;
static const int8_t ORI_G[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};   // Richtung "unten" in Pixeln
static const int8_t ORI_R[4][2] = {{1, 0}, {0, -1}, {-1, 0}, {0, 1}};   // Richtung "rechts"
static inline int VW() { return ori % 2 ? H : W; }
static inline int VH() { return ori % 2 ? W : H; }
static void pix(int o, int u, int v, int &x, int &y) {
  if (o == 0) { x = u; y = v; }
  else if (o == 2) { x = W - 1 - u; y = H - 1 - v; }
  else if (o == 1) { x = v; y = H - 1 - u; }
  else { x = W - 1 - v; y = u; }
}
static void unpix(int x, int y, int o, int &u, int &v) {
  if (o == 0) { u = x; v = y; }
  else if (o == 2) { u = W - 1 - x; v = H - 1 - y; }
  else if (o == 1) { u = H - 1 - y; v = x; }
  else { u = y; v = W - 1 - x; }
}

static void put(float uf, float vf, const Col &col, float k = 1) {
  int u = rnd0(uf), v = rnd0(vf);
  if (u < 0 || v < 0 || u >= VW() || v >= VH()) return;
  int x, y;
  pix(ori, u, v, x, y);
  k = clampf(k, 0, 1);
  uint8_t *q = &tgt[(y * W + x) * 3];
  q[0] = (uint8_t)(col.r * k); q[1] = (uint8_t)(col.g * k); q[2] = (uint8_t)(col.b * k);
}

// ---------- Die Figur (aus dem Logo, 16x10) ----------
static const int SPRITE_W = 16;
enum Act : uint8_t { IDLE, LOOK, WAVE, JUMP, THINK, WALK, SLIDE, FALL, SLEEP, DIZZY, PLAY };
struct Crab {
  float u, v, vu, vv;
  bool air;
  int look;
  float blink, nextBlink;
  int legs;
  float squat;
  int armL, armR;
  Act act, prev;
  float actT, actDur, walkTo;
  bool hat;
  float tip, tipV, dizzy, sleep, flatT, think, landed, zT;
};
static Crab c;
static inline int HEAD_H() { return 10 + (c.hat ? 6 : 0); }

struct Z { float u, v, life, s; };
static Z zs[4];
static int nz = 0;
struct Flake { float x, y, ph; };
static Flake flakes[24];
static int nflakes = 0;
struct Part { float u, v, vu, vv, life; Col col; };
static Part parts[48];
static int nparts = 0;

// ---------- Spielzeug (nur quer, ab 32 Pixel Breite) ----------
// Gerechnet wird so, als stünde das Spielzeug rechts und Claude links; mx() spiegelt bei Bedarf.
enum Kind : uint8_t { GIFT, TREE, LAPTOP, SNOWMAN, BALL, N_KINDS };
enum Ph : uint8_t { P_START, P_WOW, P_SHAKE, P_OPEN, P_THROW, P_STAR, P_LIGHTS, P_TYPE, P_THINK, P_STREAM, P_DONE, P_CLOSE,
                    P_SCOOP, P_ROLL, P_BACK, P_HAT, P_ADMIRE, P_MELT, P_BYE };
enum Hit : uint8_t { H_NONE, H_BAUBLE, H_STAR, H_SNOW, H_HATON, H_HATBACK };
struct Fly { float x0, v0, x1, v1, t, dur, arc; Col col; Hit hit; int arg; };
static const uint8_t NL = 255;
struct Prop {
  bool on, dying, thrown, jumped, hatTaken, hatOn, hasHold;
  Kind kind;
  int side;
  Ph ph;
  float pt, alpha;
  Col hold;
  Fly fly[4];
  int nfly;
  // Geschenk
  float off, vel, cv, lidX, lidV, lidVX, lidVV;
  int jx;
  bool heart, lid;
  // Baum
  float rows;
  int n, nballs;
  uint8_t cols[5];
  bool star;
  // Laptop: Terminal mit 5 alten Zeilen und der aktuellen, je 7 Zeichen (0 = leer, sonst Farbe)
  float open, acc;
  uint8_t lines[5][7], cur[7], q[128];
  int nlines, curLen, qn, qi;
  // Schneemann
  float d, melt;
  int stage;
  // Ball
  float bx, bv, bvx, bvv, bonk, swat, missT;
  int hits, maxHits;
  bool miss;
};
static Prop p;
static int lastKind = -1;
static const Col BAUBLES[5] = {GOLD, BLUE, PINK, RED, PURPLE};
static const Col CODEPAL[6] = {{0, 0, 0}, SPIN, BLUE, OKC, PURPLE, SILVER};   // 0 = leer

static inline int mx(float x) { return p.side > 0 ? rnd0(x) : VW() - 1 - rnd0(x); }
static inline float DU(float U) { return p.side > 0 ? U : VW() - SPRITE_W - U; }      // Claudes linke Kante, gespiegelt
static inline float cu() { return p.side > 0 ? c.u : VW() - SPRITE_W - c.u; }          // Claudes linke Kante, ungespiegelt
static void pPut(float x, float v, const Col &col, float k = 1) { put(mx(x), v, col, k * p.alpha); }
static void go(Ph ph) { p.ph = ph; p.pt = 0; p.thrown = false; }
static void hop(float vv) { if (!c.air) { c.vv = vv; c.air = true; } }
static void inArm(int up) { if (p.side > 0) c.armR = up; else c.armL = up; }
static float handX() { return cu() + 15; }
static float handV() { return rnd0(c.v) - 11 + (c.squat > 0.5f ? 1 : 0); }   // über dem erhobenen Ärmchen

static void dropProp() {
  p.dying = true; p.nfly = 0; p.hasHold = false;
  if (p.hatTaken) { c.hat = true; p.hatTaken = false; }
}
static void setAct(Act a, float dur) {
  if (p.on && !p.dying) dropProp();
  c.act = a; c.actT = 0; c.actDur = dur; c.armL = c.armR = 0; c.look = 0;
}
static void finish() { setAct(IDLE, frand(1, 2)); }

static bool goTo(float u, float speed) {
  float d = u - c.u;
  if (fabsf(d) < 0.25f) { c.u = u; return true; }
  c.u += sgn(d) * fminf(fabsf(d), speed * dtNow);
  c.legs = ((int)(t * 7)) % 2;
  return false;
}
static void toss(float x0, float v0, float x1, float v1, float dur, float arc, const Col &col, Hit hit, int arg = 0) {
  if (p.nfly >= 4) return;
  p.fly[p.nfly++] = {x0, v0, x1, v1, 0, dur, arc, col, hit, arg};
}
static void sparks(float x, float v, int n, const Col &col, float sp) {
  for (int k = 0; k < n && nparts < 48; k++) {
    float a = frand(0, 6.2832f), s = frand(0.3f, 1) * sp;
    parts[nparts++] = {(float)mx(x), v, cosf(a) * s, sinf(a) * s - sp * 0.4f, frand(0.5f, 1.1f), col};
  }
}
// Wurf: ggf. erst Schnee holen (Hocke), dann Ärmchen hoch mit dem Ding, werfen. true, wenn fertig
static bool throwCycle(const Col &col, float tx, float tv, Hit hit, int arg, bool scoop) {
  if (!p.thrown) {
    if (scoop && p.pt < 0.3f) { c.squat = 1; p.hasHold = false; }
    else { inArm(2); p.hold = col; p.hasHold = true; }
    if (p.pt > (scoop ? 0.6f : 0.45f)) { p.thrown = true; p.hasHold = false; toss(handX(), handV(), tx, tv, 0.55f, 4, col, hit, arg); }
  } else inArm(p.pt < 0.8f ? 1 : 0);
  if (p.pt > 1.35f) { p.thrown = false; return true; }
  return false;
}

// Geschenk: fällt vom Himmel, wird geschüttelt, Deckel fliegt weg, heraus steigt ein Herz oder ein Stern
static const int8_t HEART[11][2] = {{-1, -1}, {1, -1}, {-2, 0}, {-1, 0}, {0, 0}, {1, 0}, {2, 0}, {-1, 1}, {0, 1}, {1, 1}, {0, 2}};
// Stern wie der Spinner im Terminal: · ✢ ✕ ✶ ✻, 5x5
static const int8_t SPIN_F[5][17][2] = {
    {{0, 0}},
    {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}},
    {{0, 0}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}},
    {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {2, 0}, {-2, 0}, {0, 2}, {0, -2}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}},
    {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {2, 0}, {-2, 0}, {0, 2}, {0, -2}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}, {2, 2}, {-2, -2}, {2, -2}, {-2, 2}},
};
static const uint8_t SPIN_N[5] = {1, 5, 5, 13, 17};
static const uint8_t SPIN_SEQ[10] = {0, 1, 2, 3, 4, 4, 3, 2, 1, 0};
static int spinFrame() { return SPIN_SEQ[((int)(t * 8)) % 10]; }

static void stepGift(float dt) {
  if (p.ph == P_START) {
    goTo(DU(4), 6);
    p.vel += 60 * dt; p.off += p.vel * dt;
    if (p.off >= 0) { p.off = 0; if (p.vel > 15) p.vel = -p.vel * 0.3f; else { p.vel = 0; go(P_WOW); hop(-18); } }
  } else if (p.ph == P_WOW) {
    if (c.air) c.armL = c.armR = 2;
    else if (goTo(DU(4), 6) && p.pt > 0.7f) go(P_SHAKE);
  } else if (p.ph == P_SHAKE) {
    int k = ((int)(p.pt * 9)) % 2;
    inArm(k ? 2 : 1); p.jx = k;
    if (p.pt > 1.4f) {
      p.jx = 0; go(P_OPEN);
      p.lid = true; p.lidX = 21; p.lidV = 11; p.lidVX = 7; p.lidVV = -18;
      sparks(24, 10, 18, GOLD, 16);
    }
  } else if (p.ph == P_OPEN) {
    c.armL = c.armR = c.air ? 2 : 1;
    if ((p.pt > 0.35f && p.pt < 0.45f) || (p.pt > 1.4f && p.pt < 1.5f)) hop(-20);
    p.lidX += p.lidVX * dt; p.lidVV += 45 * dt; p.lidV += p.lidVV * dt;
    p.cv = fmaxf(4.5f, 12 - p.pt * 3);
    if (p.pt > 3.4f) finish();
  }
}
static void drawLid(int x0, int v, float k) {
  for (int x = 0; x < 7; x++) pPut(x0 + x, v, x == 3 ? GOLD : LIDC, k);
  static const int8_t BOW[7][2] = {{2, -1}, {3, -1}, {4, -1}, {1, -2}, {2, -2}, {4, -2}, {5, -2}};
  for (auto &b : BOW) pPut(x0 + b[0], v + b[1], GOLD, k);
}
static void paintGift() {
  if (p.ph == P_OPEN) {   // zuerst der Inhalt, damit die Schachtel ihn verdeckt, bis er heraussteigt
    float k = fminf(1, p.pt * 3) * (0.75f + 0.25f * sinf(p.pt * 8));
    int cy = rnd0(p.cv);
    if (p.heart) for (auto &h : HEART) pPut(24 + h[0], cy + h[1], PINK, k);
    else for (int i = 0; i < SPIN_N[4]; i++) pPut(24 + SPIN_F[4][i][0], cy + SPIN_F[4][i][1], GOLD, k);
  }
  int b = 15 + rnd0(p.off), x0 = 21 + p.jx;
  for (int r = 0; r < 4; r++)
    for (int x = 0; x < 7; x++) pPut(x0 + x, b - r, x == 3 || r == 2 ? GOLD : BLUE);
  if (!p.lid) drawLid(x0, b - 4, 1);
  else drawLid(rnd0(p.lidX), rnd0(p.lidV), fmaxf(0, 1 - p.pt * 0.7f));
}

// Weihnachtsbaum: wächst aus dem Boden, Claude wirft Kugeln hinein und hüpft mit dem Stern hoch
static const int8_t TREE_ROWS[11][3] = {{15, 25, 25}, {14, 25, 25}, {13, 21, 29}, {12, 22, 28}, {11, 23, 27}, {10, 22, 28},
                                        {9, 23, 27}, {8, 24, 26}, {7, 23, 27}, {6, 24, 26}, {5, 25, 25}};
static const int8_t SPOTS[5][2] = {{22, 13}, {27, 12}, {24, 10}, {26, 9}, {24, 7}};
static int8_t ballX[5], ballV[5];
static uint8_t ballCol[5];

static void stepTree() {
  if (p.ph == P_START) {
    bool at = goTo(DU(2), 6);
    p.rows = fminf(11, p.pt / 1.6f * 11);
    if (at && p.rows >= 11 && p.pt > 2) go(P_THROW);
  } else if (p.ph == P_THROW) {
    if (throwCycle(BAUBLES[p.cols[p.n]], SPOTS[p.n][0], SPOTS[p.n][1], H_BAUBLE, p.n, false)) {
      if (++p.n < 5) go(P_THROW); else go(P_STAR);
    }
  } else if (p.ph == P_STAR) {
    if (p.pt < 0.4f) { c.armL = c.armR = 1; c.squat = 1; p.hold = GOLD; p.hasHold = true; }
    else if (!p.jumped) { p.jumped = true; hop(-27); }
    if (c.air) c.armL = c.armR = 2;
    if (p.jumped && !p.thrown && c.air && c.vv > -4) {
      p.thrown = true; p.hasHold = false;
      toss(handX(), handV(), 25, 3, 0.45f, 2, GOLD, H_STAR);
    }
    if (p.star && !c.air && p.pt > 1.8f) go(P_LIGHTS);
  } else if (p.ph == P_LIGHTS) {
    inArm(((int)(p.pt * 4)) % 2 ? 2 : 1);   // winkt
    if (p.pt > 4) finish();
  }
}
static void paintTree() {
  for (int i = 0; i < (int)p.rows; i++) {
    int v = TREE_ROWS[i][0], a = TREE_ROWS[i][1], b = TREE_ROWS[i][2];
    for (int x = a; x <= b; x++) pPut(x, v, i < 2 ? TRUNK : (x == a || x == b) && a != b ? DKGREEN : GREEN);
  }
  bool lit = p.ph == P_LIGHTS;
  for (int i = 0; i < p.nballs; i++)
    pPut(ballX[i], ballV[i], BAUBLES[ballCol[i]], lit ? 0.35f + 0.65f * (0.5f + 0.5f * sinf(t * 5 + i * 2.1f)) : 1);
  if (p.star)
    for (int i = 0; i < SPIN_N[1]; i++) pPut(25 + SPIN_F[1][i][0], 3 + SPIN_F[1][i][1], GOLD, lit ? 0.75f + 0.25f * sinf(t * 7) : 1);
}

// Laptop: Claude tippt eine Frage, denkt nach (Stern im Bildschirm), Code strömt, grüner Haken
static const uint8_t CODE[7] = {1, 2, 3, 4, 5, 2, 5};
static const int8_t CHECK[7][2] = {{22, 10}, {23, 11}, {24, 12}, {25, 11}, {26, 10}, {27, 9}, {28, 8}};
static void qpush(uint8_t x) { if (p.qn < 128) p.q[p.qn++] = x; }
static void promptScript() {
  p.qn = p.qi = 0;
  qpush(1); qpush(0);
  while (p.qn < 12) { int w = 1 + irand(3); for (int k = 0; k < w; k++) qpush(5); qpush(0); }
  qpush(NL);
}
static void codeScript() {
  p.qn = p.qi = 0;
  int ind = 0;
  for (int l = 0; l < 10; l++) {
    for (int k = 0; k < ind; k++) qpush(0);
    int len = ind, L = min(7, ind + 3 + irand(4));
    while (len < L) {
      int w = 2 + irand(2);
      uint8_t col = CODE[irand(7)];
      for (int k = 0; k < w && len < L; k++) { qpush(col); len++; }
      if (len < L - 1) { qpush(0); len++; }
    }
    qpush(NL);
    static const int8_t D[4] = {-1, 0, 1, 1};
    ind = constrain(ind + D[irand(4)], 0, 2);
  }
}
static void termClear() { p.nlines = 0; p.curLen = 0; }
static void termFeed(uint8_t x) {
  if (x == NL || p.curLen >= 7) {
    if (p.nlines == 5) { memmove(p.lines[0], p.lines[1], 4 * 7); p.nlines = 4; }
    memset(p.lines[p.nlines], 0, 7);
    memcpy(p.lines[p.nlines], p.cur, p.curLen);
    p.nlines++;
    p.curLen = 0;
  }
  if (x != NL) p.cur[p.curLen++] = x;
}
static void feed(float dt, float iv) {
  p.acc += dt;
  while (p.acc > iv && p.qi < p.qn) { p.acc -= iv; termFeed(p.q[p.qi++]); }
}
static void stepLaptop(float dt) {
  if (p.ph == P_START) {
    bool at = goTo(DU(3), 6);
    p.open = fminf(1, p.pt / 0.7f);
    if (at && p.open >= 1) go(P_TYPE);
  } else if (p.ph == P_TYPE) {
    int k = ((int)(t * 9)) % 2;
    c.armL = k; c.armR = 1 - k;   // tippt
    feed(dt, 0.15f);
    if (p.qi >= p.qn && p.pt > 0.3f) go(P_THINK);
  } else if (p.ph == P_THINK) {
    if (p.pt > 1.2f) c.look = 0;   // schaut kurz zu dir
    if (p.pt > 2.4f) { go(P_STREAM); termClear(); codeScript(); p.acc = 0; }
  } else if (p.ph == P_STREAM) {
    feed(dt, 0.045f);
    if (fmodf(t, 0.5f) < 0.1f) c.squat = fmaxf(c.squat, 0.6f);   // nickt mit
    if (p.qi >= p.qn && p.pt > 0.6f) go(P_DONE);
  } else if (p.ph == P_DONE) {
    if (p.pt > 0.5f && p.pt < 0.6f) hop(-22);
    if (c.air) c.armL = c.armR = 2;
    if (p.pt > 2.2f && !c.air) go(P_CLOSE);
  } else if (p.ph == P_CLOSE) {
    p.open = fmaxf(0, 1 - p.pt / 0.5f);
    if (p.open <= 0) finish();
  }
}
static void paintLaptop() {
  auto sx = [](int x) { return p.side > 0 ? x : 50 - x; };   // Bildschirminhalt nicht spiegeln
  for (int x = 20; x <= 30; x++) pPut(x, 15, KEYS);
  int top = rnd0(14 - p.open * 7);
  for (int v = top; v <= 14; v++)
    for (int x = 21; x <= 29; x++)
      if (v == top || v == 14 || x == 21 || x == 29) pPut(x, v, FRAME);
  if (p.open < 1) return;
  if (p.ph == P_THINK) {
    int f = spinFrame();
    for (int i = 0; i < SPIN_N[f]; i++) pPut(sx(25 + SPIN_F[f][i][0]), 10 + SPIN_F[f][i][1], SPIN);
  } else if (p.ph == P_DONE || p.ph == P_CLOSE) {
    int n = p.ph == P_CLOSE ? 7 : min(7, (int)(p.pt / 0.06f));
    for (int i = 0; i < n; i++) { pPut(sx(CHECK[i][0]), CHECK[i][1], OKC); pPut(sx(CHECK[i][0]), CHECK[i][1] + 1, OKC); }
  } else {
    int rows = p.nlines + 1;
    for (int i = 0; i < rows; i++) {
      int v = 13 - (rows - 1 - i);
      if (v < 8) continue;
      const uint8_t *row = i < p.nlines ? p.lines[i] : p.cur;
      int len = i < p.nlines ? 7 : p.curLen;
      for (int j = 0; j < len; j++) if (row[j]) pPut(sx(22 + j), v, CODEPAL[row[j]]);
    }
    if (p.curLen < 7 && ((int)(t * 3)) % 2) pPut(sx(22 + p.curLen), 13, SPIN);   // Cursor
  }
}

// Schneemann: Kugel rollen, Schneebälle für Bauch und Kopf werfen, Karotte, Claudes Mütze, dann taut er
static const int8_t SNOW_T[5][2] = {{27, 9}, {27, 7}, {27, 5}, {27, 3}, {27, 4}};
static void stepSnowman() {
  if (p.ph == P_START) { if (goTo(DU(0), 6)) go(P_SCOOP); }
  else if (p.ph == P_SCOOP) { c.squat = 1; inArm(1); if (p.pt > 0.5f) { p.d = 1; go(P_ROLL); } }
  else if (p.ph == P_ROLL) {
    c.armL = c.armR = 1;
    bool at = goTo(DU(8), 3.2f);
    p.d = 1 + 6 * cu() / 8;
    if (at) { p.d = 7; go(P_BACK); }
  } else if (p.ph == P_BACK) { if (goTo(DU(2), 5)) go(P_THROW); }
  else if (p.ph == P_THROW) {
    int n = p.n;
    if (throwCycle(n == 4 ? CARROT : ICE, SNOW_T[n][0], SNOW_T[n][1], H_SNOW, n, n < 4)) {
      if (++p.n < 5) go(P_THROW); else go(c.hat ? P_HAT : P_ADMIRE);
    }
  } else if (p.ph == P_HAT) {
    if (p.pt < 0.4f) { c.squat = 1; c.armL = c.armR = 1; }
    else if (!p.jumped) { p.jumped = true; hop(-24); }
    if (c.air) c.armL = c.armR = 2;
    if (p.jumped && !p.thrown && c.air && c.vv > -6) {
      p.thrown = true; c.hat = false; p.hatTaken = true;
      toss(cu() + 9, rnd0(c.v) - 13, 27, 1, 0.6f, 3, HAT, H_HATON);
    }
    if (p.hatOn && !c.air && p.pt > 1.5f) go(P_ADMIRE);
  } else if (p.ph == P_ADMIRE) {
    inArm(((int)(p.pt * 4)) % 2 ? 2 : 1);
    if (p.pt > 2.6f) go(P_MELT);
  } else if (p.ph == P_MELT) {
    p.melt = fminf(1, p.pt / 3.2f);
    if (p.melt >= 1) {
      if (p.hatTaken) { p.hatOn = false; toss(27, 14, cu() + 8, rnd0(c.v) - 13, 0.7f, 4, HAT, H_HATBACK); }
      go(P_BYE);
    }
  } else if (p.ph == P_BYE) {
    if (p.pt > 1.6f && !c.air) finish();
  }
}
static void snowPut(int x, int v, const Col &col) {
  float m = p.melt;
  if (m <= 0) { pPut(x, v, col); return; }
  Col c2{(uint8_t)(col.r + (WATER.r - col.r) * m), (uint8_t)(col.g + (WATER.g - col.g) * m), (uint8_t)(col.b + (WATER.b - col.b) * m)};
  pPut(x, 15 - rnd0((15 - v) * (1 - m)), c2, 1 - m * 0.4f);   // sackt zusammen
}
// Scheibe mit Durchmesser d, linke Kante x0, unterste Zeile bottom; Zeilen über minV fehlen noch
static void disc(int x0, int bottom, int d, const Col &col, int minV = -99, bool eyes = false) {
  float cx = x0 + (d - 1) / 2.0f, cy = bottom - (d - 1) / 2.0f, r2 = d * d / 4.0f + 0.3f;
  for (int x = x0; x < x0 + d; x++)
    for (int v = bottom - d + 1; v <= bottom; v++) {
      if (v < minV || (x - cx) * (x - cx) + (v - cy) * (v - cy) > r2) continue;
      if (eyes && v == 3 && (x == 26 || x == 28)) continue;   // Augen: Löcher
      snowPut(x, v, col);
    }
}
static void paintSnowman() {
  if (p.d <= 0) return;
  if (p.ph == P_ROLL || p.ph == P_SCOOP) {
    int d = rnd0(p.d), x0 = rnd0(cu()) + 16;
    disc(x0, 15, d, ICE);
    if (d >= 3) {
      float a = cu() * 1.3f, r = d / 2.0f * 0.55f;
      pPut(rnd0(x0 + (d - 1) / 2.0f + cosf(a) * r), rnd0(15 - (d - 1) / 2.0f + sinf(a) * r), ICE2);
    }
  } else {
    disc(24, 15, 7, ICE);
    if (p.stage >= 1) disc(25, 10, 5, ICE, p.stage >= 2 ? -99 : 8);
    if (p.stage >= 2) { snowPut(23, 7, TWIG); snowPut(22, 6, TWIG); snowPut(30, 7, TWIG); snowPut(31, 6, TWIG); }
    if (p.stage >= 3) disc(25, 6, 5, ICE, p.stage >= 4 ? -99 : 4, p.stage >= 4);
    if (p.stage >= 5) { snowPut(27, 4, CARROT); snowPut(28, 4, CARROT2); }
    if (p.hatOn) {
      snowPut(26, 1, FUR); snowPut(27, 1, FUR); snowPut(28, 1, FUR);
      snowPut(26, 0, HAT); snowPut(27, 0, HAT); snowPut(28, 0, FUR);
    }
  }
  float m = p.melt;
  if (m > 0) {   // Pfütze
    int w = rnd0(3 + m * 4);
    for (int x = 27 - w; x <= 27 + w; x++) pPut(x, 15, WATER, fminf(1, m * 2) * 0.8f);
  }
}

// Ball: fliegt von der Wand herein, Claude schlägt ihn zurück, bis er einen verpasst und ihn an den Kopf bekommt
static void stepBall(float dt, float down, float side) {
  float front = cu() + 16;
  goTo(DU(2), 6);
  p.bvv += 40 * fmaxf(0.3f, down) * dt;
  p.bvx += 30 * side * p.side * dt;
  p.bx += p.bvx * dt; p.bv += p.bvv * dt;
  if (p.bx > 30) { p.bx = 30; p.bvx = -fabsf(p.bvx) * 0.9f; }
  if (p.bv < 0 && p.bvv < 0) { p.bv = 0; p.bvv = -p.bvv * 0.5f; }
  if (p.bv >= 14) { p.bv = 14; p.bvv = p.bvv > 6 ? -p.bvv * 0.7f : 0; if (p.bvv == 0) p.bvx *= expf(-dt * 1.5f); }
  if (p.bvx < 0 && p.bx <= front && p.bx > front - 4) {
    p.bx = front;
    if (!p.miss) {
      p.bvx = frand(13, 18); p.bvv = -frand(15, 22); p.swat = 0.25f;
      if (p.bv > rnd0(c.v) - 6) c.squat = 1;
      if (++p.hits >= p.maxHits) p.miss = true;
    } else if (p.bonk <= 0) { p.bvx = 8; p.bvv = -9; p.bonk = 1.2f; c.tipV += 40; c.squat = 1; }
    else p.bvx = fabsf(p.bvx) * 0.4f;
  }
  if (p.bx < 0) p.bx = 0;
  p.swat -= dt;
  if (p.bonk > 0) {   // hoppla: Augen flackern, Ärmchen hoch
    p.bonk = fmaxf(0.001f, p.bonk - dt); p.missT += dt;
    if (p.bonk > 0.01f) { c.look = ((int)(t * 8)) % 2 ? 1 : -1; c.armL = c.armR = 1; }
    if (p.missT > 4) finish();
  } else if (p.swat > 0) inArm(2);
  else if (p.bvx < 0 && p.bx < front + 7) inArm(1);   // holt aus
}

static void startPlay(Kind kind) {
  memset(&p, 0, sizeof(p));
  p.on = true; p.kind = kind; p.side = c.u <= (VW() - SPRITE_W) / 2 ? 1 : -1; p.ph = P_START; p.alpha = 1;
  lastKind = kind;
  c.act = PLAY; c.actT = 0; c.actDur = 1e9; c.armL = c.armR = 0;
  switch (kind) {
    case GIFT: p.off = -14; p.heart = irand(2); p.cv = 12; break;
    case TREE: {
      for (int i = 0; i < 5; i++) p.cols[i] = i;
      for (int i = 4; i > 0; i--) { int j = irand(i + 1); uint8_t x = p.cols[i]; p.cols[i] = p.cols[j]; p.cols[j] = x; }
      break;
    }
    case LAPTOP: promptScript(); break;
    case SNOWMAN: break;
    case BALL: p.bx = 28; p.bv = -2; p.bvx = -frand(8, 11); p.maxHits = 4 + irand(4); break;
    default: break;
  }
}
static void onHit(const Fly &f) {
  switch (f.hit) {
    case H_BAUBLE:
      if (p.nballs < 5) { ballX[p.nballs] = SPOTS[f.arg][0]; ballV[p.nballs] = SPOTS[f.arg][1]; ballCol[p.nballs] = p.cols[f.arg]; p.nballs++; }
      sparks(f.x1, f.v1, 4, WHITE, 6);
      break;
    case H_STAR: p.star = true; sparks(25, 3, 16, GOLD, 14); break;
    case H_SNOW: p.stage = f.arg + 1; sparks(f.x1, f.v1, 3, ICE, 5); break;
    case H_HATON: p.hatOn = true; sparks(27, 1, 6, WHITE, 6); break;
    case H_HATBACK: c.hat = true; p.hatTaken = false; c.tipV += 30; hop(-14); break;
    default: break;
  }
}
static void playStep(float dt, float down, float side) {
  p.pt += dt;
  c.armL = c.armR = 0; c.look = p.side;
  switch (p.kind) {
    case GIFT: stepGift(dt); break;
    case TREE: stepTree(); break;
    case LAPTOP: stepLaptop(dt); break;
    case SNOWMAN: stepSnowman(); break;
    case BALL: stepBall(dt, down, side); break;
    default: break;
  }
  if (!p.on || p.dying) return;
  int n = 0;
  for (int i = 0; i < p.nfly; i++) {
    Fly f = p.fly[i];
    f.t += dt;
    if (f.t >= f.dur) onHit(f);
    else p.fly[n++] = f;
  }
  // onHit kann nichts Neues werfen; nur die noch fliegenden behalten
  p.nfly = n;
}

// ---------- Verhalten ----------
static void chooseAct(bool quer) {
  float r = frand(0, 1);
  if (quer && VW() >= 32 && r < 0.55f) {
    int k;
    do k = irand(N_KINDS); while (k == lastKind);
    startPlay((Kind)k);
    return;
  }
  if (quer && r < 0.7f) { c.walkTo = frand(0, VW() - SPRITE_W); setAct(WALK, 8); return; }
  if (r < 0.5f) setAct(LOOK, frand(1.6f, 2.8f));
  else if (r < 0.62f) setAct(WAVE, frand(1.6f, 2.4f));
  else if (r < 0.74f) { setAct(JUMP, 1.2f); c.squat = 1; }
  else if (r < 0.88f) setAct(THINK, frand(3, 5));
  else setAct(IDLE, frand(1.5f, 3));
}
static void pickAct() {
  bool quer = ori % 2 == 1;
  Act prev = c.act;
  for (int k = 0; k < 5; k++) { chooseAct(quer); if (c.act != prev) return; }
}

static void reorient(int o) {
  // die Mitte der Figur behält ihren Platz, dann fällt sie zur neuen Unterseite
  int px, py, u, v;
  pix(ori, rnd0(c.u + 8), rnd0(c.v - 5), px, py);
  ori = o; oriTime = 0;
  if (p.on) { if (p.hatTaken) c.hat = true; p.on = false; }
  nparts = 0;
  unpix(px, py, o, u, v);
  c.u = clampf(u - 8, 0, VW() - SPRITE_W);
  c.v = clampf(v + 5, HEAD_H(), VH());
  c.vu = c.vv = 0; c.air = true;
  if (c.act != SLEEP) setAct(FALL, 1e9);
}
static void shake() {
  c.vu = frand(-30, 30); c.vv = frand(-34, -18); c.air = true; c.dizzy = 3; c.tipV += 40;
  setAct(DIZZY, 1e9);
}

void begin(int height) {
  H = constrain(height, 1, HMAX);
  reset();
}

void reset() {
  memset(&c, 0, sizeof(c));
  memset(&p, 0, sizeof(p));
  memset(led, 0, sizeof(led));
  ori = 0; oriTime = 0;
  c.v = VH(); c.hat = true; c.nextBlink = 2;
  nz = nflakes = nparts = 0;
  setAct(IDLE, 1.5f);
}

void toggleHat() {
  if (p.on && p.hatTaken) return;   // die Mütze sitzt gerade auf dem Schneemann
  c.hat = !c.hat;
  if (c.act == PLAY) return;
  if (!c.air && c.act != SLEEP) { setAct(JUMP, 1.2f); c.squat = 1; }
}

void step(float gx, float gy, float dt) {
  if (dt <= 0) return;
  t += dt; dtNow = dt;
  float m = sqrtf(gx * gx + gy * gy);

  // Schütteln: mehrere kräftige Rucke kurz hintereinander (langsames Drehen zählt nicht)
  float k = fminf(1, dt * 12);
  float jx = gx - slowX, jy = gy - slowY;
  slowX += k * jx; slowY += k * jy;
  jerkT -= dt; shakeWin -= dt; cooldown -= dt;
  if (shakeWin <= 0) jerks = 0;
  if (jerkT <= 0 && sqrtf(jx * jx + jy * jy) > 0.5f) { jerks++; jerkT = 0.12f; shakeWin = 0.8f; }
  if (jerks >= 3 && cooldown <= 0) { jerks = 0; cooldown = 2; shake(); }

  // flach gelegt: einschlafen; aufgestellt: aufwachen und hüpfen
  c.flatT = m < 0.45f ? c.flatT + dt : 0;
  if (c.flatT > 1.2f && c.act != SLEEP) setAct(SLEEP, 1e9);
  if (c.act == SLEEP && m >= 0.45f) { setAct(JUMP, 1.2f); c.squat = 1; }
  c.sleep += ((c.act == SLEEP ? 1 : 0) - c.sleep) * fminf(1, dt * 3);

  // neue Unterseite?
  if (m >= 0.45f) {
    int best = 0;
    float bd = -2;
    for (int o = 0; o < 4; o++) {
      float d = (gx * ORI_G[o][0] + gy * ORI_G[o][1]) / m;
      if (d > bd) { bd = d; best = o; }
    }
    if (best != ori && bd > 0.75f) {
      if (best != oriCand) { oriCand = best; oriTime = 0; }
      oriTime += dt;
      if (oriTime > 0.3f) reorient(best);
    } else oriTime = 0;
  }

  float down = gx * ORI_G[ori][0] + gy * ORI_G[ori][1], side = gx * ORI_R[ori][0] + gy * ORI_R[ori][1];
  // in der Luft fällt er; am Boden rutscht er bei Schräglage bergab
  if (c.air) {
    c.vv += 70 * fmaxf(0.25f, down) * dt;
    c.vu += 30 * side * dt;
  } else if (fabsf(side) > 0.3f && c.act != SLEEP && c.act != DIZZY) {
    c.vu += 26 * (side - sgn(side) * 0.3f) * dt;
    if (c.act != SLIDE) setAct(SLIDE, 1e9);
  } else if (c.act == SLIDE) setAct(IDLE, 1);
  if (!c.air) c.vu *= expf(-dt * (c.act == SLIDE ? 1.5f : 8));
  c.u += c.vu * dt; c.v += c.vv * dt;
  float maxU = VW() - SPRITE_W;
  if (c.u < 0) { c.u = 0; c.vu = fabsf(c.vu) * 0.4f; }
  if (c.u > maxU) { c.u = maxU; c.vu = -fabsf(c.vu) * 0.4f; }
  if (c.v - HEAD_H() < 0 && c.vv < 0) c.vv = -c.vv * 0.4f;
  if (c.v >= VH()) {
    if (c.air && c.vv > 8) { c.squat = 1; c.landed = 0.18f; }
    c.vv = c.air && c.vv > 14 ? -c.vv * 0.3f : 0;   // harte Landung: kleiner Hopser
    c.v = VH();
    c.air = c.vv < 0;
    if (!c.air && c.act == FALL) setAct(IDLE, frand(0.8f, 1.5f));
  } else c.air = true;

  // Mützenspitze schwingt der Bewegung hinterher
  c.tipV += (-c.tip * 40 - c.tipV * 5 - c.vu * 3 - (c.air ? c.vv * 0.6f : 0)) * dt;
  c.tip += c.tipV * dt;

  // Zwinkern, manchmal doppelt
  c.blink -= dt; c.nextBlink -= dt;
  if (c.nextBlink <= 0) { c.blink = 0.14f; c.nextBlink = frand(0, 1) < 0.2f ? 0.3f : frand(2, 5); }
  c.landed -= dt;
  bool holdSquat = c.act == JUMP && c.actT < 0.25f;
  c.squat = c.landed > 0 || holdSquat ? 1 : fmaxf(0, c.squat - dt * 6);

  // Handlungen
  c.actT += dt;
  c.legs = 0;
  Act a = c.act;
  if (a == IDLE) c.squat = fmaxf(c.squat, fmodf(t, 1.8f) < 0.45f ? 0.6f : 0);   // atmet: kurz in die Knie
  if (a == LOOK) c.look = c.actT < c.actDur * 0.33f ? -1 : c.actT < c.actDur * 0.66f ? 1 : 0;
  if (a == WAVE) { c.armR = ((int)(c.actT * 4)) % 2 ? 2 : 1; c.look = 1; }
  if (a == JUMP && !c.air && c.actT > 0.25f && c.actT < 0.4f) { c.vv = -27; c.air = true; }
  if (a == JUMP && c.air) c.armL = c.armR = c.vv < 0 ? 2 : 1;
  if (a == WALK) {
    float d = c.walkTo - c.u;
    if (fabsf(d) < 0.3f) setAct(IDLE, frand(0.8f, 1.5f));
    else {
      c.u += sgn(d) * fminf(fabsf(d), 6 * dt);
      c.legs = ((int)(t * 7)) % 2; c.look = (int)sgn(d); c.armL = c.armR = ((int)(t * 3.5f)) % 2;
    }
  }
  if (a == SLIDE) { c.armL = c.armR = 2; c.look = (int)sgn(c.vu); }
  if (a == DIZZY) c.look = ((int)(t * 6)) % 2 ? 1 : -1;
  if (a == FALL) c.armL = c.armR = 2;
  if (a == PLAY && p.on) playStep(dt, down, side);
  if (p.on && p.dying) { p.alpha -= dt / 0.7f; if (p.alpha <= 0) p.on = false; }
  for (int i = 0; i < nparts; i++) {
    Part &q = parts[i];
    q.vv += 40 * fmaxf(0.3f, down) * dt; q.vu += 20 * side * dt;
    q.u += q.vu * dt; q.v += q.vv * dt; q.life -= dt;
  }
  { int n = 0; for (int i = 0; i < nparts; i++) if (parts[i].life > 0) parts[n++] = parts[i]; nparts = n; }
  c.think += ((a == THINK ? 1 : 0) - c.think) * fminf(1, dt * 5);
  c.dizzy = fmaxf(0, c.dizzy - dt);
  if (a == DIZZY && c.dizzy <= 0 && !c.air) setAct(IDLE, 1);
  if (c.actT >= c.actDur && !c.air && (a == IDLE || a == LOOK || a == WAVE || a == JUMP || a == THINK || a == WALK)) pickAct();

  // Zs beim Schlafen steigen nach oben
  c.zT -= dt;
  if (c.act == SLEEP && c.actT > 1 && c.zT <= 0 && nz < 4) { zs[nz++] = {c.u + 11, c.v - HEAD_H() - 4, 2.2f, 0}; c.zT = 1.6f; }
  for (int i = 0; i < nz; i++) {
    Z &z = zs[i];
    z.v -= dt * 3.5f; z.u += sinf(t * 2 + z.life * 3) * dt * 1.2f; z.life -= dt; z.s = fminf(1, z.s + dt * 2);
  }
  { int n = 0; for (int i = 0; i < nz; i++) if (zs[i].life > 0 && zs[i].v >= -4) zs[n++] = zs[i]; nz = n; }

  // Schnee: fällt mit der echten Schwerkraft, in Pixelkoordinaten
  if (frand(0, 1) < dt * 1.0f && nflakes < 24) {
    float x = frand(0, W), y = frand(0, H), gm = fmaxf(0.2f, m), dx = gx / gm, dy = gy / gm;
    for (int n = 0; n < 80 && x >= 0 && y >= 0 && x < W && y < H; n++) { x -= dx * 0.5f; y -= dy * 0.5f; }
    flakes[nflakes++] = {x, y, frand(0, 6)};
  }
  for (int i = 0; i < nflakes; i++) {
    Flake &f = flakes[i];
    f.x += (gx * 3 + sinf(t * 1.3f + f.ph) * 0.8f) * dt;
    f.y += (gy * 3 + cosf(t * 1.1f + f.ph) * 0.4f) * dt;
  }
  { int n = 0; for (int i = 0; i < nflakes; i++) { Flake &f = flakes[i]; if (!(f.x < -1 || f.y < -1 || f.x > W + 1 || f.y > H + 1)) flakes[n++] = f; } nflakes = n; }
}

// ---------- Bild ----------
static void drawBody(int u0, int v0) {
  const int sq = c.squat > 0.5f ? 1 : 0;
  auto Y = [&](int row) { return v0 + row - 10 + sq; };   // in der Hocke rutscht der Körper tiefer, die Füße bleiben
  auto span = [&](int row, int x0, int x1) { for (int x = x0; x <= x1; x++) put(u0 + x, Y(row), BODY); };
  span(0, 2, 13); span(1, 2, 13);
  int eyeL = 4 + c.look, eyeR = 11 + c.look;
  bool shut = c.blink > 0 || c.sleep > 0.5f;
  for (int row = 2; row <= 3; row++)
    for (int x = 2; x <= 13; x++) {
      if (x == eyeL || x == eyeR) { if (shut) put(u0 + x, Y(row), LID); }   // offene Augen: Loch
      else put(u0 + x, Y(row), BODY);
    }
  for (int row = 4; row <= 7; row++) span(row, 2, 13);
  // Ärmchen: unten seitlich (0), halb hoch (1), ganz hoch (2)
  for (int s = 0; s < 2; s++) {
    int up = s == 0 ? c.armL : c.armR, x0 = s == 0 ? 0 : 14, r0 = up == 2 ? 0 : up == 1 ? 2 : 4;
    for (int x = x0; x < x0 + 2; x++) { put(u0 + x, Y(r0), BODY); put(u0 + x, Y(r0 + 1), BODY); }
  }
  // Beinchen: im Gehen setzen die Füße abwechselnd nach außen
  static const int LX[4] = {3, 5, 10, 12};
  for (int lx : LX) {
    if (!sq) put(u0 + lx, Y(8), BODY);
    int stepOut = c.legs == 1 ? (lx < 8 ? -1 : 1) : 0;
    put(u0 + lx + ((lx == 3 || lx == 10) ? stepOut : 0), v0 - 1, BODY);   // Füße bleiben am Boden
  }
  // Weihnachtsmütze: weißer Rand, rote Spitze schwingt nach, Bommel
  if (c.hat) {
    int h = Y(0) - 1, tp = rnd0(clampf(c.tip, -3, 2));
    for (int x = 2; x <= 13; x++) put(u0 + x, h, FUR);
    for (int x = 3; x <= 12; x++) put(u0 + x, h - 1, HAT);
    for (int x = 5; x <= 11; x++) put(u0 + x, h - 2, HAT);
    for (int x = 8; x <= 12; x++) put(u0 + x + rnd0(tp * 0.5f), h - 3, HAT);
    for (int x = 11; x <= 13; x++) put(u0 + x + tp, h - 4, HAT);
    put(u0 + 14 + tp, h - 4, FUR); put(u0 + 15 + tp, h - 4, FUR);
    put(u0 + 14 + tp, h - 5, FUR); put(u0 + 15 + tp, h - 5, FUR);
  }
}

static const int8_t Z4[10][2] = {{0, 0}, {1, 0}, {2, 0}, {3, 0}, {2, 1}, {1, 2}, {0, 3}, {1, 3}, {2, 3}, {3, 3}};

static void paint() {
  memset(tgt, 0, W * H * 3);
  for (int i = 0; i < nflakes; i++) {
    int x = (int)floorf(flakes[i].x), y = (int)floorf(flakes[i].y);
    if (x >= 0 && y >= 0 && x < W && y < H) { uint8_t *q = &tgt[(y * W + x) * 3]; q[0] = SNOW.r; q[1] = SNOW.g; q[2] = SNOW.b; }
  }
  int u0 = rnd0(c.u), v0 = rnd0(c.v);
  if (p.on) {
    switch (p.kind) {
      case GIFT: paintGift(); break;
      case TREE: paintTree(); break;
      case LAPTOP: paintLaptop(); break;
      case SNOWMAN: paintSnowman(); break;
      default: break;
    }
  }
  drawBody(u0, v0);
  if (p.on) {
    if (p.kind == BALL) {
      int x = rnd0(p.bx), v = rnd0(p.bv);
      pPut(x, v, BALLC); pPut(x + 1, v, BALLC, 0.8f); pPut(x, v + 1, BALLC, 0.8f); pPut(x + 1, v + 1, BALLC, 0.8f);
    }
    for (int i = 0; i < p.nfly; i++) {
      const Fly &f = p.fly[i];
      float s = f.t / f.dur;
      pPut(f.x0 + (f.x1 - f.x0) * s, f.v0 + (f.v1 - f.v0) * s - f.arc * 4 * s * (1 - s), f.col);
    }
    if (p.hasHold) pPut(handX(), handV(), p.hold);
  }
  for (int i = 0; i < nparts; i++) put(parts[i].u, parts[i].v, parts[i].col, fminf(1, parts[i].life * 2));
  // Nachdenken: Stern über dem Kopf (quer: daneben)
  if (c.think > 0.05f) {
    int f = spinFrame();
    bool quer = ori % 2 == 1;
    float su = quer ? (c.u > 12 ? c.u - 4 : c.u + 19) : 8, sv = quer ? v0 - 11 : v0 - HEAD_H() - 5;
    for (int i = 0; i < SPIN_N[f]; i++) put(su + SPIN_F[f][i][0], sv + SPIN_F[f][i][1], SPIN, c.think);
  }
  // schwindlig: zwei Sterne kreisen um den Kopf
  if (c.act == DIZZY)
    for (int n = 0; n < 2; n++) {
      float a = t * 7 + n * 3.1416f;
      put(u0 + 8 + cosf(a) * 6, v0 - HEAD_H() - 1 + sinf(a) * 1.5f, STAR);
    }
  for (int i = 0; i < nz; i++) {
    float kk = fminf(1, zs[i].life) * zs[i].s;
    for (auto &q : Z4) put(zs[i].u + q[0], zs[i].v + q[1], ZZZ, kk);
  }
}

void render(float dt) {
  paint();
  const float kk = 1 - expf(-60 * dt);
  for (int i = 0; i < W * H; i++) {
    float *q = &led[i * 3];
    const uint8_t *g = &tgt[i * 3];
    for (int j = 0; j < 3; j++) q[j] += (g[j] - q[j]) * kk;
    Leds::set(i % W, i / W, CRGB((uint8_t)constrain(q[0], 0.0f, 255.0f), (uint8_t)constrain(q[1], 0.0f, 255.0f),
                                 (uint8_t)constrain(q[2], 0.0f, 255.0f)));
  }
}

}  // namespace Claude
