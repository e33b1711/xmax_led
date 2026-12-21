#include "imu.h"
#include <Wire.h>
#include <ICM_20948.h>
#include "config.h"
#include "settings.h"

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
static float gyro = 0;                // Drehrate um die Sensorachse senkrecht zur Matrix, °/s, roh
static float gyroBias = 0;            // Nullpunkt, wird im Stillstand nachgeführt
static bool biasSet = false;
static float R[3][3];                 // matrix axes (x right, y down, normal into the matrix) in sensor axes
static float upPose[3];               // first calibration pose
static bool upPoseOk = false;          // taken and not used yet
static uint32_t upPoseMs = 0;         // when it was taken
static float w = 0;                   // Drehrate in der Matrixebene, rad/s, geglättet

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
  writeReg(0x7E, 0x15);               // Gyro: Normalbetrieb (braucht bis zu 80 ms)
  delay(100);
  writeReg(0x42, 0x28);               // GYR_CONF: 100 Hz, normaler Filter
  writeReg(0x43, 0x01);               // GYR_RANGE: ±1000 °/s
  uint8_t pmu = 0;
  readRegs(0x03, &pmu, 1);            // PMU_STATUS Bits 5:4 = 01 -> läuft
  return ((pmu >> 4) & 0x03) == 1;
}

static bool bmiRead(float raw[3], float gyr[3]) {
  uint8_t st = 0;
  if (!readRegs(0x1B, &st, 1) || !(st & 0x80)) return false;   // drdy_acc
  uint8_t b[12];                      // 0x0C-0x11 Gyro, 0x12-0x17 Beschleunigung
  if (!readRegs(0x0C, b, 12)) return false;
  for (int i = 0; i < 3; i++) {
    gyr[i] = (int16_t)(b[2 * i] | (b[2 * i + 1] << 8)) / 32.8f;             // ±1000 °/s
    raw[i] = (int16_t)(b[6 + 2 * i] | (b[7 + 2 * i] << 8)) / 16384.0f;      // ±2 g
  }
  return true;
}

static float dot(const float *p, const float *q) { return p[0] * q[0] + p[1] * q[1] + p[2] * q[2]; }
static void cross(const float *p, const float *q, float *r) {
  r[0] = p[1] * q[2] - p[2] * q[1];
  r[1] = p[2] * q[0] - p[0] * q[2];
  r[2] = p[0] * q[1] - p[1] * q[0];
}

static void loadMount() {
  if (settings.mountSet) {
    memcpy(R, settings.mount, sizeof(R));
  } else {
    memset(R, 0, sizeof(R));
    R[0][IMU_MX_AXIS] = IMU_MX_SIGN;
    R[1][IMU_MY_AXIS] = IMU_MY_SIGN;
    cross(R[0], R[1], R[2]);
  }
  biasSet = false;                    // the gyro axis may have changed
}

bool begin() {
  loadMount();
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

static bool readSensor(float raw[3], float gyr[3]) {
  if (chip == BMI160) {
    return bmiRead(raw, gyr);
  } else if (chip == ICM20948) {
    if (!icm.dataReady()) return false;
    icm.getAGMT();
    raw[0] = icm.accX() / 1000.0f;    // mg -> g
    raw[1] = icm.accY() / 1000.0f;
    raw[2] = icm.accZ() / 1000.0f;
    gyr[0] = icm.gyrX();              // °/s
    gyr[1] = icm.gyrY();
    gyr[2] = icm.gyrZ();
    return true;
  }
  return false;
}

void update() {
  float raw[3], gyr[3];
  if (!readSensor(raw, gyr)) return;
  for (int i = 0; i < 3; i++) a[i] += 0.35f * (raw[i] - a[i]);
  // Der Sensor misst die Gegenkraft zur Schwerkraft (+1 g nach oben) -> Vorzeichen umdrehen
  for (int i = 0; i < 3; i++) m[i] = -dot(R[i], a);
  float d = fabsf(raw[0] - last[0]) + fabsf(raw[1] - last[1]) + fabsf(raw[2] - last[2]);
  if (d > 0.08f) motionMs = millis();
  for (int i = 0; i < 3; i++) last[i] = raw[i];

  // Drehung in der Matrixebene: um die Normale (x × y), positiv von Matrix-x nach Matrix-y
  gyro = dot(R[2], gyr);
  if (!biasSet) { gyroBias = gyro; biasSet = true; }
  // Nullpunkt nachführen, solange die Sanduhr ruhig liegt (Gyros driften mit der Temperatur)
  if (millis() - motionMs > 1000 && fabsf(gyro - gyroBias) < 5) gyroBias += 0.02f * (gyro - gyroBias);
  float rate = (gyro - gyroBias) * DEG_TO_RAD;
  if (fabsf(rate) < 0.05f) rate = 0;  // Rauschen unterdrücken
  w += 0.5f * (rate - w);
}

bool ok() { return chip != NONE; }
// Mounting R is stored for the unrotated matrix; a 180° rotated display flips x and y
// (the normal and the spin direction stay the same)
float gx() { return settings.rotate180 ? -m[0] : m[0]; }
float gy() { return settings.rotate180 ? -m[1] : m[1]; }
float gz() { return m[2]; }
float spin() { return w; }
uint32_t lastMotionMs() { return motionMs; }

// ---------- Mounting calibration ----------
static const char *measure(float out[3]) {
  if (chip == NONE) return "Kein Lagesensor gefunden.";
  float sum[3] = {0, 0, 0}, lo[3] = {9, 9, 9}, hi[3] = {-9, -9, -9}, raw[3], gyr[3];
  int n = 0;
  for (uint32_t t0 = millis(); millis() - t0 < 1000; delay(5)) {
    if (!readSensor(raw, gyr)) continue;
    for (int i = 0; i < 3; i++) {
      sum[i] += raw[i];
      lo[i] = min(lo[i], raw[i]);
      hi[i] = max(hi[i], raw[i]);
    }
    n++;
  }
  if (n < 20) return "Der Sensor liefert zu wenige Werte.";
  for (int i = 0; i < 3; i++) {
    if (hi[i] - lo[i] > 0.15f) return "Nicht ruhig genug. Bitte stillhalten und noch einmal.";
    out[i] = sum[i] / n;
  }
  float len = sqrtf(dot(out, out));
  if (len < 0.8f || len > 1.2f) return "Unplausible Sensorwerte. Bitte noch einmal.";
  for (int i = 0; i < 3; i++) out[i] /= len;
  return nullptr;
}

const char *calibrateUpright() {
  const char *err = measure(upPose);
  upPoseOk = !err;
  upPoseMs = millis();
  return err;
}

const char *calibrateFaceDown() {
  if (!upPoseOk || millis() - upPoseMs > 10 * 60000UL) return "Bitte zuerst die aufrechte Lage messen.";
  float face[3];
  if (const char *err = measure(face)) return err;
  // The sensor reads the reaction to gravity. Upright: gravity = matrix y, so y = -reading.
  // On its face gravity points out of the front, so the normal (into the matrix) = reading.
  float y[3] = {-upPose[0], -upPose[1], -upPose[2]}, n[3], x[3];
  float c = dot(face, y);
  if (fabsf(c) > 0.35f) return "Die beiden Lagen passen nicht zusammen (kein rechter Winkel). Bitte von vorne.";
  float len = sqrtf(1 - c * c);
  for (int i = 0; i < 3; i++) n[i] = (face[i] - c * y[i]) / len;
  cross(y, n, x);
  // measured with the arrow on the (possibly rotated) display: store for the unrotated matrix
  if (settings.rotate180)
    for (int i = 0; i < 3; i++) { x[i] = -x[i]; y[i] = -y[i]; }
  for (int i = 0; i < 3; i++) {
    settings.mount[i] = x[i];
    settings.mount[3 + i] = y[i];
    settings.mount[6 + i] = n[i];
  }
  settings.mountSet = true;
  settings.save();
  loadMount();
  upPoseOk = false;
  return nullptr;
}

void resetMount() {
  settings.mountSet = false;
  settings.save();
  loadMount();
  upPoseOk = false;
}

bool calibrated() { return settings.mountSet; }

void debugPrint() {
  if (chip == NONE) return;
  Serial.printf("Sensor X=%+.2f Y=%+.2f Z=%+.2f g  ->  Matrix gx=%+.2f gy=%+.2f  Drehung %+.0f °/s\n", a[0], a[1], a[2],
                gx(), gy(), w * RAD_TO_DEG);
}

}  // namespace Imu
