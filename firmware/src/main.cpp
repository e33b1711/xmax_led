// LED-Sanduhr - Hauptprogramm
//
// Bedienung:
//   Taste A kurz        Helligkeit (5 Stufen)
//   Taste B kurz        Sanduhr: Laufzeit (1, 3, 5, 10, 15, 30 min), wird kurz als Zahl gezeigt
//                       Lavalampe: Farbe (Lava, Grün, Blau, Pink, Lila); Claude: Mütze auf/ab
//   Taste A 5 s         Betriebsart wechseln: Claude -> Sanduhr -> Lavalampe -> Demo -> Flächenbrand
//                       (Demo: Flächenbrand, Claude, Engel, Sanduhr (1 min, 60 s lang), Lavalampe, Glühwürmchen,
//                       Nebelkammer; sonst je 30 s)
//   Taste B 5 s         jetzt nach Updates suchen
//   A + B 5 s           WLAN einrichten (eigenes WLAN "Sanduhr-XXXX", Handy verbinden)
//   Umdrehen            Sand läuft in die andere Richtung - wie bei einer echten Sanduhr
//
// Serielle Konsole (115200 Baud), ersetzt auch die Tasten (Prototyp ohne Touch):
//   a = wie Taste A, b = wie Taste B, u = Update suchen (wie B 5 s), w = WLAN einrichten (wie A+B 5 s)
//   t = Testbild 5 s, i = Sensorwerte, k = Touch-Werte, s = Status, ? = Hilfe,
//   m = Matrixhöhe 16/32 umschalten (wird gespeichert), g = Betriebsart wechseln (wie A 5 s),
//   r = Sanduhr/Lavalampe neu starten, n = sichtbare WLAN-Netze mit Pegel
//   , / . = Azimut -/+5°, - / + = Elevation -/+5°, 0 = Lage wieder vom Sensor (Lage von Hand)
#include <Arduino.h>
#include "config.h"
#include "settings.h"
#include "leds.h"
#include "sand.h"
#include "lava.h"
#include "angel.h"
#include "swarm.h"
#include "chamber.h"
#include "fire.h"
#include "claude.h"
#include "imu.h"
#include "touch.h"
#include "net.h"
#include "updater.h"

enum Overlay : uint8_t { OV_NONE, OV_BRIGHT, OV_DURATION, OV_SEARCH, OV_MODE, OV_VERSION };
static Overlay overlay = OV_NONE;
static uint32_t overlayUntil = 0, overlayStart = 0, testUntil = 0;
static char overlayText[16] = "";
static CRGB overlayColor;
static bool waitManual = false;      // nach Taste B lang: Ergebnis der Suche anzeigen
static uint32_t manualRuns = 0;
static bool streamImu = false, streamTouch = false;
static uint32_t simUs = 0;   // Rechenzeit der Simulation je Bild (geglättet), für den Status

// Betriebsarten: 0 Claude, 1 Sanduhr, 2 Lavalampe, 3 Demo (wechselt zwischen den Bildern), 4 Flächenbrand.
// Nach dem Einschalten läuft immer die Demo, die gespeicherte Nummer zählt also nicht.
// Bilder (scene): 0 Sanduhr, 1 Lavalampe, 2 Engel, 3 Glühwürmchen, 4 Nebelkammer, 5 Flächenbrand, 6 Claude
enum Mode : uint8_t { M_CLAUDE, M_SAND, M_LAVA, M_DEMO, M_FIRE, N_MODES };
static_assert(N_MODE_NAMES == N_MODES && N_LAVA_NAMES == Lava::N_COLORS, "names in settings.h out of date");
static const uint8_t MODE_SCENE[N_MODES] = {6, 0, 1, 0, 5};
static const uint32_t DEMO_MS = 30000;
static const uint32_t DEMO_SAND_MS = 60000;   // die Sanduhr läuft in der Demo 1 min und ganz durch
static const uint16_t DEMO_SAND_S = 60;
static const uint8_t DEMO_SCENES[] = {5, 6, 2, 0, 1, 3, 4};   // Flächenbrand, Claude, Engel, Sanduhr, Lavalampe, Glühwürmchen, Nebelkammer
static uint8_t demoIdx = 0;
static uint32_t demoSince = 0;

// Was gerade gezeigt wird: in der Demo die aktuelle Szene, sonst die gewählte Betriebsart
static uint8_t scene() { return settings.mode == M_DEMO ? DEMO_SCENES[demoIdx] : MODE_SCENE[settings.mode % N_MODES]; }
// Sanduhr-Laufzeit: in der Demo immer 1 min, sonst die eingestellte
static uint16_t sandDurationS() { return settings.mode == M_DEMO ? DEMO_SAND_S : settings.durationS(); }

static float lastGy = 1;   // zuletzt gemessene Schwerkraft in y: wo gerade oben ist
static void enterScene(uint8_t s) {
  if (s == 0) Sand::refill(lastGy < 0);   // Sand immer oben einfüllen
  if (s == 3) Swarm::reset();
  if (s == 4) Chamber::reset();
  if (s == 1) Lava::reset();
  if (s == 2) Angel::reset();
  if (s == 5) Fire::reset();
  if (s == 6) Claude::reset();
}

// Lage von Hand (ohne Sensor oder zum Testen): Azimut = Drehung in der Matrixebene
// (0° aufrecht, 90° Schwerkraft nach rechts, 180° auf dem Kopf), Elevation = Neigung nach
// hinten (0° senkrecht, 90° flach liegend -> der Sand bleibt stehen).
static bool manualPose = false;
static int azimuth = 0, elevation = 0;

static void changePose(int dAz, int dEl) {
  manualPose = true;
  azimuth = ((azimuth + dAz) % 360 + 360) % 360;
  elevation = constrain(elevation + dEl, 0, 90);
  Serial.printf("Lage von Hand: Azimut %d°, Elevation %d°\n", azimuth, elevation);
}

static void showOverlay(Overlay o, uint32_t ms) {
  overlay = o;
  overlayStart = millis();
  overlayUntil = overlayStart + ms;
}

// Laufschrift aus Ziffern und Punkten (z. B. eine Versionsnummer), mittig in Zeile yTop
static int textWidth(const char *s) {
  int w = 0;
  for (; *s; s++) w += (*s == '.') ? 2 : 4;
  return w;
}
static void drawTicker(const char *s, int yTop, const CRGB &c, uint32_t sinceMs) {
  int w = textWidth(s);
  int x = MATRIX_W;                                    // von rechts herein
  if (w <= MATRIX_W) x = (MATRIX_W - w + 1) / 2;       // passt: still und mittig
  else x -= (int)((millis() - sinceMs) * 8 / 1000) % (w + MATRIX_W);
  for (; *s; s++) {
    if (*s == '.') { Leds::set(x, yTop + 4, c); x += 2; }
    else { Leds::digit3x5(x, yTop, *s - '0', c); x += 4; }
  }
}
static void showVersion(const char *v, const CRGB &c) {
  strlcpy(overlayText, v, sizeof(overlayText));
  overlayColor = c;
  // so lange, dass die Laufschrift zweimal durchläuft
  showOverlay(OV_VERSION, (uint32_t)(textWidth(v) + MATRIX_W) * 2 * 1000 / 8);
}

static void drawOverlay() {
  if (overlay == OV_NONE || millis() > overlayUntil) { overlay = OV_NONE; return; }
  // Fläche abdunkeln, damit die Anzeige lesbar ist
  int y0 = Leds::height() / 2 - 4;
  for (int y = y0; y < y0 + 8; y++)
    for (int x = 0; x < MATRIX_W; x++) Leds::set(x, y, CRGB::Black);
  if (overlay == OV_BRIGHT) {
    float f = (settings.brightIdx + 1) / (float)N_BRIGHT;
    Leds::barH(y0 + 3, f, CRGB(255, 200, 120));
    Leds::barH(y0 + 4, f, CRGB(255, 200, 120));
  } else if (overlay == OV_DURATION) {
    Leds::number(settings.durationS() / 60, y0 + 1, CRGB(255, 150, 30));
  } else if (overlay == OV_VERSION) {
    drawTicker(overlayText, y0 + 1, overlayColor, overlayStart);
  } else if (overlay == OV_MODE) {
    Leds::number(settings.mode + 1, y0 + 1, CRGB(120, 200, 255));   // 1 Claude, 2 Sanduhr, 3 Lavalampe, 4 Demo, 5 Flächenbrand
  } else if (overlay == OV_SEARCH) {
    int k = (millis() / 150) % MATRIX_W;
    Leds::set(k, y0 + 3, CRGB(40, 120, 255));
    Leds::set(k, y0 + 4, CRGB(40, 120, 255));
  }
}

// WLAN-Symbol, blinkt, solange die Einrichtung läuft
static void drawPortal() {
  Leds::clear();
  bool on = (millis() / 600) % 2;
  int cx = MATRIX_W / 2, cy = Leds::height() / 2 + 3;
  CRGB c = on ? CRGB(40, 120, 255) : CRGB(8, 24, 50);
  for (int r = 1; r <= 3; r++)
    for (int a = -45; a <= 45; a += 9) {
      float rad = radians(a - 90.0f);
      Leds::set(cx + (int)roundf(cosf(rad) * r * 2.2f), cy + (int)roundf(sinf(rad) * r * 2.2f), c);
    }
  Leds::set(cx, cy, c);
  Leds::set(cx - 1, cy, c);
}

// Sensor mounting: which way is up. Before the calibration a fixed arrow to the top edge of the
// matrix, afterwards a green one that follows the sensor and must always point up.
static uint32_t arrowUntil = 0;
static void drawUpArrow() {
  Leds::clear();
  float dx = 0, dy = -1;
  bool live = Imu::calibrated() && Imu::ok();
  if (live) {
    float l = hypotf(Imu::gx(), Imu::gy());
    if (l < 0.3f) return;                              // lying flat: no "up" in the plane
    dx = -Imu::gx() / l;
    dy = -Imu::gy() / l;
  }
  CRGB c = live ? CRGB(40, 220, 60) : CRGB(40, 120, 255);
  float cx = (MATRIX_W - 1) / 2.0f, cy = (Leds::height() - 1) / 2.0f;
  for (float s = -6; s <= 6; s += 0.5f) Leds::set(roundf(cx + dx * s), roundf(cy + dy * s), c);
  for (float s = 0; s <= 4.5f; s += 0.5f)              // head: two strokes back from the tip
    for (int side = -1; side <= 1; side += 2)
      Leds::set(roundf(cx + dx * (6 - s) - dy * s * side), roundf(cy + dy * (6 - s) + dx * s * side), c);
}

static void calResult(const char *err, const char *done) {
  Serial.println(err ? err : done);
  arrowUntil = millis() + 120000;
}

static void drawUpdate() {
  Leds::clear();
  float p = Updater::progress();
  int n = (int)(p * Leds::count());
  // füllt sich von unten wie Sand
  for (int i = 0; i < n; i++) Leds::set(i % MATRIX_W, Leds::height() - 1 - i / MATRIX_W, CRGB(10, 40, 90));
  // welche Version gerade kommt, als Laufschrift
  static uint32_t since = millis();
  int y0 = Leds::height() / 2 - 4;
  for (int y = y0; y < y0 + 7; y++)
    for (int x = 0; x < MATRIX_W; x++) Leds::set(x, y, CRGB::Black);
  drawTicker(Updater::target(), y0 + 1, CRGB(120, 220, 140), since);
}

static void printHelp() {
  Serial.println("Befehle: a Helligkeit, b Laufzeit (Lavalampe: Farbe), u Update suchen, w WLAN einrichten,\n"
                 "         g Betriebsart (Claude/Sanduhr/Lavalampe/Demo/Flächenbrand), r neu starten, t Testbild, i Sensorwerte, k Touch-Werte, s Status,\n"
                 "         m Matrix 16/32, n WLAN-Netze, ? Hilfe\n"
                 "         l Sensor einmessen (dann 1 = steht aufrecht, 2 = liegt auf dem Gesicht), x Einbaulage auf Standard\n"
                 "         , . Azimut -/+5°, - + Elevation -/+5°, 0 Lage wieder vom Sensor");
}

// Liefert ein Tasten-Ereignis, wenn ein Befehl eine Taste ersetzt
static Touch::Event serialCommands() {
  Touch::Event ev = Touch::NONE;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'a') ev = Touch::A_SHORT;
    if (c == 'b') ev = Touch::B_SHORT;
    if (c == 'u') ev = Touch::B_LONG;
    if (c == 'w') ev = Touch::AB_LONG;
    if (c == 'g') ev = Touch::A_LONG;
    if (c == 'r') { Sand::refill(); Lava::reset(); }
    if (c == 'n') Net::listNetworks();
    if (c == '?' || c == 'h') printHelp();
    if (c == 't') testUntil = millis() + 5000;
    if (c == 'i') streamImu = !streamImu;
    if (c == 'l') {
      arrowUntil = millis() + 120000;
      Serial.printf("Einbaulage des Sensors: %s\n"
                    "Hochkant aufrecht hinstellen (Pfeil auf der Matrix nach oben), dann 1.\n"
                    "Danach flach auf das Gesicht legen, dann 2.\n", Imu::calibrated() ? "eingemessen" : "Standard");
    }
    if (c == '1') calResult(Imu::calibrateUpright(), "Aufrechte Lage gemessen. Jetzt auf das Gesicht legen, dann 2.");
    if (c == '2') calResult(Imu::calibrateFaceDown(), "Einbaulage gespeichert. Der grüne Pfeil muss immer nach oben zeigen.");
    if (c == 'x') { Imu::resetMount(); calResult(nullptr, "Standard-Einbaulage wiederhergestellt."); }
    if (c == 'k') streamTouch = !streamTouch;
    if (c == ',' || c == '<') changePose(-5, 0);
    if (c == '.' || c == '>') changePose(5, 0);
    if (c == '-') changePose(0, -5);
    if (c == '+' || c == '=') changePose(0, 5);
    if (c == '0') {
      manualPose = false;
      azimuth = elevation = 0;
      Serial.println(Imu::ok() ? "Lage wieder vom Sensor" : "Lage zurückgesetzt (kein Sensor: aufrecht)");
    }
    if (c == 'm') {
      settings.height = Leds::height() == 32 ? 16 : 32;
      settings.save();
      Leds::setHeight(settings.height);
      Sand::begin(settings.height, 0.8f);
      Lava::begin(settings.height);
      Angel::begin(settings.height);
      Swarm::begin(settings.height);
      Chamber::begin(settings.height);
      Fire::begin(settings.height);
      Claude::begin(settings.height);
      Serial.printf("Matrix jetzt %dx%d (gespeichert)\n", MATRIX_W, settings.height);
    }
    if (c == 's')
      Serial.printf("Version %s, %s, Matrix %dx%d, Kanal %s, WLAN %s, Zeit %s, Sensor %s (%s), Update: %s, Körner %d, Probe %s, Rechenzeit %.1f ms/Bild, Heap frei %u\n", FW_VERSION,
                    MODE_NAMES[settings.mode % N_MODES], MATRIX_W, Leds::height(), settings.channel.c_str(), Net::status().c_str(),
                    Net::timeValid() ? "ok" : "fehlt", Imu::ok() ? "ok" : "fehlt", Imu::calibrated() ? "eingemessen" : "Standardlage", Updater::lastResult(), Sand::count(),
                    Health::pending() ? "ja" : "nein", simUs / 1000.0f, ESP.getFreeHeap());
  }
  return ev;
}

void setup() {
  // Datenleitung sofort fest auf LOW und alle LEDs dunkel - vor allem anderen. Solange der Pin
  // offen ist, können die LEDs Störungen als "voll weiß" lesen (bis 15 A pro 16x16-Panel).
  // The matrix supply (MOSFET) stays off until Leds::begin() switches it on.
  digitalWrite(MATRIX_POWER_PIN, LOW);
  pinMode(MATRIX_POWER_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  settings.load();
  settings.mode = M_DEMO;   // nach dem Einschalten immer die Demo
  int h = settings.height;
  Leds::begin(h);
  Serial.begin(115200);
  delay(200);
  Serial.printf("\nLED-Sanduhr %s (%dx%d)\n", FW_VERSION, MATRIX_W, h);
  Health::begin();
  if (Health::pending()) showVersion(FW_VERSION, CRGB(120, 220, 140));   // gerade aktualisiert: neue Version zeigen
  Imu::begin();
  Touch::begin();
  Sand::begin(h, 0.8f);
  Lava::begin(h);
  Angel::begin(h);
  Swarm::begin(h);
  Chamber::begin(h);
  Fire::begin(h);
  Claude::begin(h);
  Net::begin();
  Updater::begin();
  printHelp();
  enableLoopWDT();   // hängt die Hauptschleife > 5 s, startet der ESP neu (und fällt ggf. zurück)
}

void loop() {
  static uint32_t lastFrame = 0, lastDebug = 0;
  uint32_t now = millis();
  if (now - lastFrame < 16) return;           // ~60 Bilder/s
  float dt = min(0.05f, (now - lastFrame) / 1000.0f);
  lastFrame = now;

  Touch::Event cmd = serialCommands();
  Net::loop();
  Health::loop();
  Updater::loop();
  // Suche per Taste B: Ergebnis zeigen. Aktuell -> eigene Version (grün), Fehler -> rot.
  // Gibt es etwas Neues, übernimmt die Fortschrittsanzeige mit der neuen Versionsnummer.
  if (waitManual && Updater::runs() != manualRuns) {
    waitManual = false;
    if (Updater::state() == Updater::FAILED) showVersion(FW_VERSION, CRGB(255, 60, 40));
    else showVersion(FW_VERSION, CRGB(120, 220, 140));
  }
  Imu::update();

  Touch::Event ev = Touch::update();
  if (Net::checkActive()) ev = Touch::NONE;   // buttons are being tested
  if (cmd != Touch::NONE) ev = cmd;
  switch (ev) {
    case Touch::A_SHORT:
      settings.brightIdx = (settings.brightIdx + 1) % N_BRIGHT;
      settings.save();
      showOverlay(OV_BRIGHT, 1200);
      break;
    case Touch::B_SHORT:
      if (scene() == 6) {
        Claude::toggleHat();
        break;
      }
      if (scene() == 1) {
        settings.lavaColor = (settings.lavaColor + 1) % Lava::N_COLORS;
        settings.save();
        break;
      }
      settings.durIdx = (settings.durIdx + 1) % N_DUR;
      settings.save();
      showOverlay(OV_DURATION, 1500);
      break;
    case Touch::A_LONG:
      settings.mode = (settings.mode + 1) % N_MODES;
      settings.save();
      demoIdx = 0;
      demoSince = now;   // dieselbe Uhr wie die Hauptschleife (sonst läuft die Differenz über)
      enterScene(scene());
      showOverlay(OV_MODE, 1500);
      Serial.printf("Betriebsart: %s\n", MODE_NAMES[settings.mode]);
      break;
    case Touch::B_LONG:
      showOverlay(OV_SEARCH, 60000);   // bis das Ergebnis da ist
      waitManual = true;
      manualRuns = Updater::runs();
      Updater::checkNow();
      break;
    case Touch::AB_LONG:
      Net::startPortal();
      break;
    default:
      break;
  }

  if (now - lastDebug > 300) {
    lastDebug = now;
    if (streamImu) Imu::debugPrint();
    if (streamTouch) Touch::debugPrint();
  }

  if (now < testUntil) {
    Leds::testPattern();
  } else if (Net::matrixStep() >= 0) {
    static const CRGB STEP[4] = {CRGB::Red, CRGB::Green, CRGB::Blue, CRGB::White};
    int s = Net::matrixStep();
    if (s < 4) {
      fill_solid(leds, Leds::count(), STEP[s]);
      Leds::show(30);                           // every LED is on: keep the current low
      return;
    }
    Leds::testPattern();
  } else if (Net::serviceActive() || (int32_t)(arrowUntil - now) > 0) {
    drawUpArrow();
  } else if (Net::portalActive()) {
    drawPortal();
  } else if (Updater::state() == Updater::DOWNLOADING) {
    drawUpdate();
  } else {
    float gx = 0, gy = 1;
    if (manualPose) {
      float el = radians((float)elevation), az = radians((float)azimuth);
      gx = cosf(el) * sinf(az);
      gy = cosf(el) * cosf(az);
    } else if (Imu::ok()) {
      gx = Imu::gx();
      gy = Imu::gy();
    }
    lastGy = gy;
    if (settings.mode == M_DEMO && (int32_t)(now - demoSince) >= (int32_t)(scene() == 0 ? DEMO_SAND_MS : DEMO_MS)) {
      demoSince = now;
      demoIdx = (demoIdx + 1) % sizeof(DEMO_SCENES);
      enterScene(scene());
    }
    if (scene() == 6) {
      uint32_t t0 = micros();
      Claude::step(gx, gy, dt);
      Leds::clear();
      Claude::render(dt);
      simUs = (simUs * 7 + (micros() - t0)) / 8;
      drawOverlay();
      Leds::show(settings.brightness());
      return;
    }
    if (scene() == 5) {
      uint32_t t0 = micros();
      Fire::step(gx, gy, dt);
      Leds::clear();
      Fire::render(dt);
      simUs = (simUs * 7 + (micros() - t0)) / 8;
      drawOverlay();
      Leds::show(settings.brightness());
      return;
    }
    if (scene() == 4) {
      uint32_t t0 = micros();
      Chamber::step(gx, gy, dt);
      Leds::clear();
      Chamber::render(dt);
      simUs = (simUs * 7 + (micros() - t0)) / 8;
      drawOverlay();
      Leds::show(settings.brightness());
      return;
    }
    if (scene() == 3) {
      uint32_t t0 = micros();
      Swarm::step(gx, gy, dt);
      Leds::clear();
      Swarm::render(dt);
      simUs = (simUs * 7 + (micros() - t0)) / 8;
      drawOverlay();
      Leds::show(settings.brightness());
      return;
    }
    if (scene() == 2) {
      uint32_t t0 = micros();
      Angel::step(gx, gy, dt);
      Leds::clear();
      Angel::render();
      simUs = (simUs * 7 + (micros() - t0)) / 8;
      drawOverlay();
      Leds::show(settings.brightness());
      return;
    }
    if (scene() == 1) {
      float spin = manualPose ? 0 : Imu::spin();
      uint32_t t0 = micros();
      Lava::step(gx, gy, spin, dt);
      Leds::clear();
      Lava::render(settings.lavaColor);
      simUs = (simUs * 7 + (micros() - t0)) / 8;
      drawOverlay();
      Leds::show(settings.brightness());
      return;
    }
    uint32_t t0 = micros();
    Sand::step(gx, gy, dt, Sand::count() / (float)sandDurationS());
    simUs = (simUs * 7 + (micros() - t0)) / 8;
    // Ohne Sensor (Prototyp) dreht sich die Sanduhr selbst um, sobald oben alles durchgelaufen ist
    // (spätestens nach doppelter Laufzeit, falls ein Korn oben hängen bleibt)
    static uint32_t emptySince = 0, lastTurn = 0;
    if (!Imu::ok() && !manualPose) {
      bool empty = Sand::upperCount() == 0;
      if (empty && !emptySince) emptySince = now;
      if (!empty) emptySince = 0;
      if ((emptySince && now - emptySince > 3000) || now - lastTurn > 2000UL * sandDurationS() + 10000) {
        Sand::turn();
        emptySince = 0;
        lastTurn = now;
      }
    }
    Leds::clear();
    Sand::render();
    drawOverlay();
  }
  Leds::show(settings.brightness());
}
