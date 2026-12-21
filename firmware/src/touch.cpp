#include "touch.h"
#include "config.h"

namespace Touch {

static const int PINS[4] = {TOUCH_A, TOUCH_B, TOUCH_C, TOUCH_D};
static float base[4];
static uint16_t val[4];                // last reading
static bool held[4];
static uint32_t since[4];
static uint32_t relSince[4];          // seit wann der Wert über der Loslass-Schwelle liegt (0 = nicht)
static uint8_t pressCnt[4];           // wie viele Messungen in Folge unter der Druck-Schwelle
static bool longFired = false;
static const uint32_t LONG_MS = 5000;
// Ein einzelner Ausreißer darf einen gehaltenen Druck nicht beenden - sonst beginnt die 5-s-Zeit
// immer wieder von vorn (passiert vor allem an USB ohne Erdung, da schwankt der Messwert stärker).
static const uint32_t RELEASE_MS = 150;
static const uint8_t PRESS_COUNT = 2;

static uint16_t readPin(int p) { return p < 0 ? 0 : touchRead(p); }

void begin() {
  for (int i = 0; i < 4; i++) {
    held[i] = false;
    relSince[i] = 0;
    pressCnt[i] = 0;
    if (PINS[i] < 0) continue;
    uint32_t sum = 0;
    for (int k = 0; k < 16; k++) { sum += readPin(PINS[i]); delay(5); }
    base[i] = sum / 16.0f;
  }
}

Event update() {
  uint32_t now = millis();
  Event ev = NONE;
  bool before[4];
  for (int i = 0; i < 4; i++) {
    before[i] = held[i];
    if (PINS[i] < 0) continue;
    float v = val[i] = readPin(PINS[i]);
    // Berührung senkt den Messwert deutlich (ESP32). Mit Abstand zum Grundwert entprellen.
    if (!held[i]) {
      pressCnt[i] = v < base[i] * 0.70f ? pressCnt[i] + 1 : 0;
      if (pressCnt[i] >= PRESS_COUNT) { held[i] = true; since[i] = now; relSince[i] = 0; pressCnt[i] = 0; }
    } else if (v > base[i] * 0.85f) {
      if (!relSince[i]) relSince[i] = now | 1;
      if (now - relSince[i] >= RELEASE_MS) { held[i] = false; relSince[i] = 0; }
    } else {
      relSince[i] = 0;
    }
    // Grundwert langsam nachführen, solange nicht berührt (Temperatur, Feuchte)
    if (!held[i]) base[i] += 0.01f * (v - base[i]);
  }
  // A + B lange zusammen: WLAN-Einrichtung
  if (held[0] && held[1]) {
    if (!longFired && now - max(since[0], since[1]) > LONG_MS) { longFired = true; return AB_LONG; }
    return NONE;
  }
  // A allein lange: derzeit ohne Funktion
  if (held[0] && !held[1] && !longFired && now - since[0] > LONG_MS) { longFired = true; return A_LONG; }
  // B allein lange: jetzt nach Updates suchen
  if (held[1] && !held[0] && !longFired && now - since[1] > LONG_MS) { longFired = true; return B_LONG; }
  // kurzer Druck = beim Loslassen, wenn kein langer Druck ausgelöst wurde
  for (int i = 0; i < 4; i++) {
    if (before[i] && !held[i]) {
      bool other = false;
      for (int k = 0; k < 4; k++) if (k != i && held[k]) other = true;
      if (!longFired && !other && now - since[i] < 1500) ev = (Event)(A_SHORT + i);
    }
  }
  if (!anyHeld()) longFired = false;
  return ev;
}

bool isHeld(int i) { return held[i]; }
uint16_t value(int i) { return val[i]; }
uint16_t baseline(int i) { return (uint16_t)base[i]; }

bool anyHeld() { return held[0] || held[1] || held[2] || held[3]; }

void debugPrint() {
  Serial.print("Touch:");
  for (int i = 0; i < 4; i++)
    if (PINS[i] >= 0) Serial.printf(" %c=%u/%.0f%s", 'A' + i, readPin(PINS[i]), base[i], held[i] ? "*" : "");
  Serial.println();
}

}  // namespace Touch
