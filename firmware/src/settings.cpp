#include "settings.h"
#include <Preferences.h>
#include "config.h"

Settings settings;

void Settings::load() {
  Preferences p;
  p.begin("sanduhr", true);
  brightIdx = p.getUChar("bright", brightIdx);
  durIdx = p.getUChar("dur1", durIdx);   // neuer Schlüssel seit 0.1.9: Standard jetzt 1 min
  ssid = p.getString("ssid", "");
  pass = p.getString("pass", "");
  channel = p.getString("channel", "stabil");
  bool hasMinute = p.isKey("otamin");
  bool hasDur = p.isKey("dur1");
  otaMinute = p.getUChar("otamin", 0);
  height = p.getUChar("height", 0);
  swapKeys = p.getBool("swapkeys", false);
  rotate180 = p.getBool("rot180", true);
  mountSet = p.isKey("mount") && p.getBytes("mount", mount, sizeof(mount)) == sizeof(mount);
  p.end();
  bool changed = !hasDur;
  if (!hasMinute) {
    otaMinute = esp_random() % OTA_MINUTES;   // 0-179 Minuten nach Beginn des Nachtfensters
    changed = true;
  }
  // Matrixhöhe beim ersten Start festhalten, damit spätere Updates sie nicht ändern
  if (height != 16 && height != 32) {
    height = MATRIX_H;
    changed = true;
  }
  if (changed) save();
}

void Settings::save() {
  Preferences p;
  p.begin("sanduhr", false);
  p.putUChar("bright", brightIdx);
  p.putUChar("dur1", durIdx);
  p.putString("ssid", ssid);
  p.putString("pass", pass);
  p.putString("channel", channel);
  p.putUChar("otamin", otaMinute);
  p.putUChar("height", height);
  p.putBool("swapkeys", swapKeys);
  p.putBool("rot180", rotate180);
  if (mountSet) p.putBytes("mount", mount, sizeof(mount));
  else if (p.isKey("mount")) p.remove("mount");
  p.end();
}

bool Settings::rewrite() {
  Preferences p;
  if (!p.begin("sanduhr", false)) return false;
  bool ok = p.clear();
  p.end();
  save();
  if (!p.begin("sanduhr", true)) return false;
  ok = ok && p.getUChar("bright", 255) == brightIdx && p.getUChar("dur1", 255) == durIdx;
  ok = ok && p.getString("ssid", "") == ssid && p.getString("pass", "") == pass && p.getString("channel", "") == channel;
  ok = ok && p.getUChar("otamin", 255) == otaMinute && p.getUChar("height", 255) == height;
  ok = ok && p.isKey("swapkeys") && p.getBool("swapkeys") == swapKeys && p.isKey("rot180") && p.getBool("rot180") == rotate180 && p.isKey("mount") == mountSet;
  if (ok && mountSet) {
    float m[9];
    ok = p.getBytes("mount", m, sizeof(m)) == sizeof(m) && !memcmp(m, mount, sizeof(m));
  }
  p.end();
  return ok;
}

void Settings::factoryDefaults() {
  *this = Settings();
  height = MATRIX_H;
  otaMinute = esp_random() % OTA_MINUTES;
}
