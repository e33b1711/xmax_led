#pragma once
// Dauerhaft gespeicherte Einstellungen (NVS, überleben Neustart und Updates).
#include <Arduino.h>

static const uint8_t BRIGHT_STEPS[] = {20, 45, 80, 120, 160};
static const uint16_t DURATIONS_S[] = {60, 180, 300, 600, 900, 1800};   // 1, 3, 5, 10, 15, 30 min
static const uint8_t N_BRIGHT = sizeof(BRIGHT_STEPS);
static const uint8_t N_DUR = sizeof(DURATIONS_S) / sizeof(DURATIONS_S[0]);

// Display names, index = stored value
static const char *const MODE_NAMES[] = {"Claude", "Sanduhr", "Lavalampe", "Demo", "Flächenbrand"};
static const char *const LAVA_NAMES[] = {"Lava", "Grün", "Blau", "Pink", "Lila"};
static const uint8_t N_MODE_NAMES = sizeof(MODE_NAMES) / sizeof(MODE_NAMES[0]);
static const uint8_t N_LAVA_NAMES = sizeof(LAVA_NAMES) / sizeof(LAVA_NAMES[0]);
static const uint8_t OTA_MINUTES = 180;   // length of the nightly update window

struct Settings {
  uint8_t brightIdx = 2;
  uint8_t durIdx = 0;          // Sanduhr-Laufzeit: Index in DURATIONS_S (0 = 1 min)
  String ssid, pass;
  String channel = "stabil";   // Update-Kanal: "stabil" oder "test"
  uint8_t otaMinute = 0;       // zufällige Minute im Nachtfenster, damit nicht alle gleichzeitig laden
  uint8_t mode = 0;            // 0 Claude, 1 Sanduhr, 2 Lavalampe, 3 Demo, 4 Flächenbrand
  uint8_t lavaColor = 0;       // Lavalampe: Farbe (Index in Lava::COLORS)
  uint8_t height = 0;          // Matrixhöhe 16 oder 32; beim ersten Start = MATRIX_H

  // Sensor mounting found by the two-pose calibration: rows = matrix x (right), y (down) and
  // normal (into the matrix) in sensor axes. Not set = default mounting from config.h.
  bool mountSet = false;
  float mount[9] = {0};

  void load();
  void save();
  bool rewrite();              // erase the stored area, write every value and read it back; false = mismatch
  void factoryDefaults();      // all values to their defaults (RAM only, call rewrite() afterwards)
  uint16_t durationS() const { return DURATIONS_S[durIdx % N_DUR]; }
  uint8_t brightness() const { return BRIGHT_STEPS[brightIdx % N_BRIGHT]; }
};

extern Settings settings;
