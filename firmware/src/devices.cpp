#include "devices.h"
#include <Arduino.h>
#include <esp_mac.h>

namespace Devices {

struct Device {
  uint8_t mac[6];
  const char *nickname;   // printable ASCII only (font in greeting.cpp)
};

// Keep in sync with the table in README.md
static const Device DEVICES[] = {
    {{0x20, 0x50, 0x0D, 0x76, 0xBB, 0x58}, "prototype"},
    {{0xB0, 0x3F, 0xD3, 0x51, 0x01, 0x88}, "Tine"},
    {{0xB0, 0x3F, 0xD3, 0x5C, 0x0C, 0x7C}, "Dagi"},
    {{0x24, 0x0A, 0xC4, 0x5F, 0xDA, 0xB8}, "Beffi"},
    {{0xB0, 0x3F, 0xD3, 0x48, 0x09, 0xCC}, "Sissa"},
};

void macHex(char out[13]) {
  uint8_t m[6] = {0};
  esp_efuse_mac_get_default(m);
  snprintf(out, 13, "%02X%02X%02X%02X%02X%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
}

const char *nickname() {
  uint8_t mac[6];
  if (esp_efuse_mac_get_default(mac) != ESP_OK) return nullptr;
  for (const Device &d : DEVICES)
    if (!memcmp(d.mac, mac, sizeof(mac))) return d.nickname;
  return nullptr;
}

}  // namespace Devices
