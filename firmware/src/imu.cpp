#include "imu.h"
#include <Wire.h>
#include <ICM_20948.h>
#include "config.h"

namespace Imu {

// Unterstützt werden BMI160 und ICM-20948. Beide liegen auf 0x68/0x69 und haben ihre
// Kennung in Register 0x00: BMI160 = 0xD1, ICM-20948 = 0xEA.
enum Chip { NONE, BMI160, ICM20948 };
static Chip chip = NONE;
static uint8_t addr = 0;

static ICM_20948_I2C icm;
static float a[3] = {0, 0, 0};        // geglättete Beschleunigung in g (Sensorachsen)
static float m[3] = {0, 1, 0};        // Schwerkraft in Matrix-Richtung
static float last[3] = {0, 0, 0};
static uint32_t motionMs = 0;

static bool readRegs(uint8_t reg, uint8_t *buf, uint8_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

static bool writeReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

// ---------- BMI160 (direkt über Register, keine Bibliothek nötig) ----------
static bool bmiBegin() {
  writeReg(0x7E, 0xB6);               // Soft-Reset
  delay(50);
  writeReg(0x7E, 0x11);               // Beschleunigungssensor: Normalbetrieb
  delay(10);
  writeReg(0x40, 0x28);               // ACC_CONF: 100 Hz, normaler Filter
  writeReg(0x41, 0x03);               // ACC_RANGE: ±2 g
  uint8_t pmu = 0;
  readRegs(0x03, &pmu, 1);            // PMU_STATUS Bits 5:4 = 01 -> läuft
  return ((pmu >> 4) & 0x03) == 1;
}

static bool bmiRead(float raw[3]) {
  uint8_t st = 0;
  if (!readRegs(0x1B, &st, 1) || !(st & 0x80)) return false;   // drdy_acc
  uint8_t b[6];
  if (!readRegs(0x12, b, 6)) return false;
  for (int i = 0; i < 3; i++) raw[i] = (int16_t)(b[2 * i] | (b[2 * i + 1] << 8)) / 16384.0f;   // ±2 g
  return true;
}

bool begin() {
  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(400000);
  const uint8_t addrs[] = {0x68, 0x69};
  for (uint8_t ad : addrs) {
    addr = ad;
    uint8_t id = 0;
    if (!readRegs(0x00, &id, 1)) continue;
    if (id == 0xD1) {
      if (bmiBegin()) { chip = BMI160; break; }
      Serial.printf("BMI160 auf 0x%02X antwortet, startet aber nicht\n", ad);
    } else if (id == 0xEA) {
      icm.begin(Wire, ad & 1);
      if (icm.status == ICM_20948_Stat_Ok) { chip = ICM20948; break; }
    } else {
      Serial.printf("Unbekannter Sensor auf 0x%02X (Kennung 0x%02X)\n", ad, id);
    }
  }
  if (chip == BMI160) Serial.printf("BMI160 gefunden (Adresse 0x%02X)\n", addr);
  else if (chip == ICM20948) Serial.printf("ICM-20948 gefunden (Adresse 0x%02X)\n", addr);
  else Serial.println("Kein Lagesensor gefunden - Sanduhr läuft wie senkrecht stehend");
  motionMs = millis();
  return chip != NONE;
}

static float axis(int i, int sign) { return sign * a[i]; }

void update() {
  float raw[3];
  if (chip == BMI160) {
    if (!bmiRead(raw)) return;
  } else if (chip == ICM20948) {
    if (!icm.dataReady()) return;
    icm.getAGMT();
    raw[0] = icm.accX() / 1000.0f;    // mg -> g
    raw[1] = icm.accY() / 1000.0f;
    raw[2] = icm.accZ() / 1000.0f;
  } else {
    return;
  }
  for (int i = 0; i < 3; i++) a[i] += 0.35f * (raw[i] - a[i]);
  // Der Sensor misst die Gegenkraft zur Schwerkraft (+1 g nach oben) -> Vorzeichen umdrehen
  m[0] = -axis(IMU_MX_AXIS, IMU_MX_SIGN);
  m[1] = -axis(IMU_MY_AXIS, IMU_MY_SIGN);
  int zAxis = 3 - IMU_MX_AXIS - IMU_MY_AXIS;
  m[2] = -a[zAxis];
  float d = fabsf(raw[0] - last[0]) + fabsf(raw[1] - last[1]) + fabsf(raw[2] - last[2]);
  if (d > 0.08f) motionMs = millis();
  for (int i = 0; i < 3; i++) last[i] = raw[i];
}

bool ok() { return chip != NONE; }
float gx() { return m[0]; }
float gy() { return m[1]; }
float gz() { return m[2]; }
uint32_t lastMotionMs() { return motionMs; }

void debugPrint() {
  if (chip == NONE) return;
  Serial.printf("Sensor X=%+.2f Y=%+.2f Z=%+.2f g  ->  Matrix gx=%+.2f gy=%+.2f\n", a[0], a[1], a[2], m[0], m[1]);
}

}  // namespace Imu
