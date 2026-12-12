#include "lava.h"
#include "config.h"
#include "leds.h"

namespace Lava {

static const int W = MATRIX_W;
static const int MAXB = 8;
static const float BUOY = 14.0f;        // Auftrieb in LEDs/s² bei voller Temperatur und 1 g
static const float DRAG = 2.2f;         // Zähigkeit der Flüssigkeit (1/s)
static const float HEAT = 0.30f;        // Aufheizen im See (1/s)
static const float COOL = 0.045f;       // Abkühlen außerhalb (1/s), oben stärker
static const float POOL = 1.6f;         // Tiefe des Lavasees in LEDs
static const float SPIN_K = 0.6f;       // wie stark Drehen die Flüssigkeit mitnimmt
static const float SHAKE_K = 70.0f;     // wie stark Schütteln die Blasen schubst (LEDs/s² je g)

struct Blob { float x, y, vx, vy, r, t; };
static Blob b[MAXB];
static int nb = 0, H = MATRIX_H;
static float ux = 0, uy = 1;            // Richtung "unten" (Einheitsvektor)
static float slowX = 0, slowY = 1;      // geglättete Schwerkraft, um Schütteln zu erkennen
static float lastSpin = 0, alpha = 0;

static inline float frand() { return (float)(esp_random() & 0xFFFF) / 65535.0f; }

void reset() {
  nb = H >= 32 ? 7 : 4;
  for (int i = 0; i < nb; i++) {
    b[i].r = 1.5f + 0.9f * frand();
    b[i].x = b[i].r + frand() * (W - 2 * b[i].r);
    b[i].y = b[i].r + frand() * (H - 2 * b[i].r);
    b[i].vx = b[i].vy = 0;
    b[i].t = frand();
  }
}

void begin(int height) {
  H = height;
  reset();
}

// Tiefe eines Punkts über dem "Boden" (die am weitesten unten liegende Ecke)
static float floorProj() {
  float m = 0;
  const float cx[4] = {0, (float)W, 0, (float)W}, cy[4] = {0, 0, (float)H, (float)H};
  for (int k = 0; k < 4; k++) m = fmaxf(m, cx[k] * ux + cy[k] * uy);
  return m;
}

void step(float gx, float gy, float spin, float dt) {
  if (dt <= 0) return;
  float gl = sqrtf(gx * gx + gy * gy);
  if (gl > 0.2f) { ux = gx / gl; uy = gy / gl; }
  // Schütteln: Abweichung von der langsam geglätteten Schwerkraft
  float k = fminf(1.0f, dt * 3.0f);
  slowX += k * (gx - slowX);
  slowY += k * (gy - slowY);
  float jx = gx - slowX, jy = gy - slowY;
  // Winkelbeschleunigung aus der Drehrate (geglättet, der Gyro rauscht)
  float a = (spin - lastSpin) / dt;
  lastSpin = spin;
  alpha += 0.3f * (fminf(fmaxf(a, -60.0f), 60.0f) - alpha);

  const float fp = floorProj(), cx = W / 2.0f, cy = H / 2.0f;
  const float span = fabsf(ux) * W + fabsf(uy) * H;   // Höhe des Gefäßes in Richtung der Schwerkraft
  const float damp = expf(-DRAG * dt);
  for (int i = 0; i < nb; i++) {
    Blob &p = b[i];
    float depth = fp - (p.x * ux + p.y * uy);   // Abstand zum Boden
    float height = fminf(1.0f, depth / span);    // 0 unten, 1 oben
    // Temperatur: im See aufheizen, sonst abkühlen (oben schneller)
    if (depth < POOL + p.r * 0.8f) p.t += HEAT * dt;
    else p.t -= COOL * (0.2f + height) * dt;
    p.t = fminf(1.0f, fmaxf(0.0f, p.t));
    // warm = leichter als die Flüssigkeit -> steigt gegen die Schwerkraft
    float buoy = (p.t - 0.45f) * BUOY * gl;
    float ax = -ux * buoy, ay = -uy * buoy;
    // Schütteln und Drehen: die Flüssigkeit bleibt zurück und nimmt die Blasen mit
    ax -= jx * SHAKE_K;
    ay -= jy * SHAKE_K;
    float rx = p.x - cx, ry = p.y - cy;
    ax += SPIN_K * (2 * spin * p.vy + alpha * ry + spin * spin * rx);
    ay += SPIN_K * (-2 * spin * p.vx - alpha * rx + spin * spin * ry);
    // Blasen weichen einander etwas aus, damit sie nicht für immer verkleben
    for (int j = 0; j < nb; j++) {
      if (j == i) continue;
      float dx = p.x - b[j].x, dy = p.y - b[j].y, d2 = dx * dx + dy * dy + 0.01f;
      float rr = (p.r + b[j].r) * 1.1f;
      if (d2 < rr * rr) {
        float d = sqrtf(d2), f = (rr - d) / rr * 18.0f;
        ax += dx / d * f;
        ay += dy / d * f;
      }
    }
    p.vx = (p.vx + ax * dt) * damp;
    p.vy = (p.vy + ay * dt) * damp;
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    // Glaswände: die Blase darf sich etwas anschmiegen
    float m = p.r * 0.55f;
    if (p.x < m) { p.x = m; p.vx = fabsf(p.vx) * 0.3f; }
    if (p.x > W - m) { p.x = W - m; p.vx = -fabsf(p.vx) * 0.3f; }
    if (p.y < m) { p.y = m; p.vy = fabsf(p.vy) * 0.3f; }
    if (p.y > H - m) { p.y = H - m; p.vy = -fabsf(p.vy) * 0.3f; }
  }
}

// Farben: Blase, heißer Kern, Flüssigkeit
static const CRGB COLORS[N_COLORS][3] = {
    {CRGB(255, 35, 0), CRGB(255, 160, 0), CRGB(18, 0, 6)},      // Lava
    {CRGB(80, 255, 0), CRGB(230, 255, 60), CRGB(0, 8, 14)},     // Grün
    {CRGB(0, 70, 255), CRGB(90, 220, 255), CRGB(8, 0, 18)},     // Blau
    {CRGB(255, 0, 110), CRGB(255, 120, 190), CRGB(8, 0, 22)},   // Pink
    {CRGB(140, 0, 255), CRGB(255, 70, 170), CRGB(4, 0, 16)},    // Lila
};

static inline float smooth(float e0, float e1, float x) {
  float t = fminf(1.0f, fmaxf(0.0f, (x - e0) / (e1 - e0)));
  return t * t * (3 - 2 * t);
}

static inline uint8_t mix(uint8_t a, uint8_t b, float t) { return (uint8_t)(a + (b - a) * t); }

void render(uint8_t colorIdx) {
  const CRGB *c = COLORS[colorIdx % N_COLORS];
  const float fp = floorProj();
  for (int x = 0; x < W; x++)
    for (int y = 0; y < H; y++) {
      float px = x + 0.5f, py = y + 0.5f;
      float depth = fp - (px * ux + py * uy);
      // Metaball-Feld der Blasen (reicht bis 2 r, an der Blasenkante = 1) plus der See am Boden
      float f = expf((POOL - depth) * 1.3f);
      float heat = 0;
      for (int i = 0; i < nb; i++) {
        float dx = px - b[i].x, dy = py - b[i].y;
        float q = 1 - (dx * dx + dy * dy) / (4 * b[i].r * b[i].r);
        if (q <= 0) continue;
        float v = q * q * 1.7778f;   // 1/0,5625: an der Kante d = r genau 1
        f += v;
        heat += v * b[i].t;
      }
      float edge = smooth(0.75f, 1.15f, f);
      // die Flüssigkeit leuchtet unten etwas heller (Lampe im Sockel)
      float glow = 1.0f + 1.5f * expf(-depth / 5.0f);
      CRGB bg(min(255, (int)(c[2].r * glow)), min(255, (int)(c[2].g * glow)), min(255, (int)(c[2].b * glow)));
      if (edge <= 0) { Leds::set(x, y, bg); continue; }
      // im Inneren dicker oder heißer Blasen heller zum Kern hin
      float core = smooth(1.3f, 2.4f, f) * 0.6f + smooth(0.6f, 1.0f, f > 0 ? heat / f : 0) * 0.4f;
      CRGB blob(mix(c[0].r, c[1].r, core), mix(c[0].g, c[1].g, core), mix(c[0].b, c[1].b, core));
      Leds::set(x, y, CRGB(mix(bg.r, blob.r, edge), mix(bg.g, blob.g, edge), mix(bg.b, blob.b, edge)));
    }
}

}  // namespace Lava
