#include "touch_xpt.h"
#include <Preferences.h>

namespace {
struct TouchCal {
  uint32_t magic;
  uint16_t version;
  uint16_t pad;
  float c[6];
};
constexpr uint32_t CAL_MAGIC = 0x43414C31UL;
}

XptTouch::XptTouch() : bus(HSPI) { resetCalibration(); }

void XptTouch::resetCalibration() {
  // Landscape-rotation calibration published for an ESP32-2432S028 panel,
  // converted to this driver's raw (unrotated) sensor coordinates. It gives a
  // usable default; Settings > Calibrate refines it for this individual panel.
  const float ex_ax = 0.00003874f, ex_bx = 0.08726453f, ex_cx = -13.03474426f;
  const float ex_ay = -0.06659155f, ex_by = 0.00032632f, ex_cy = 256.75961304f;
  ax = ex_bx;
  bx = -ex_ax;
  cx = 4095.0f * ex_ax + ex_cx;
  ay = ex_by;
  by = -ex_ay;
  cy = 4095.0f * ex_ay + ex_cy;
  calibrated = false;
}

bool XptTouch::begin() {
  bus.begin(TOUCH_SCLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
  pinMode(TOUCH_CS, OUTPUT);
  digitalWrite(TOUCH_CS, HIGH);
  pinMode(TOUCH_IRQ, INPUT);
  // The first conversion wakes the controller; give its reference time to settle.
  delay(20);
  for (int i = 0; i < 3; i++) {
    readRaw();
    delay(6);
  }
  zraw = 0; // force a fresh reading on first update()
  lastReadMs = millis() - 20;
  calibrated = loadCalibration();
  return true;
}

int16_t XptTouch::bestTwo(int16_t a, int16_t b, int16_t c) {
  int16_t da = abs(a - b), db = abs(a - c), dc = abs(b - c);
  if (da <= db && da <= dc) return (a + b) >> 1;
  if (db <= da && db <= dc) return (a + c) >> 1;
  return (b + c) >> 1;
}

void XptTouch::readRaw() {
  int16_t data[6] = {0, 0, 0, 0, 0, 0};
  int16_t z;
  bus.beginTransaction(SPISettings(TOUCH_SPI_HZ, MSBFIRST, SPI_MODE0));
  digitalWrite(TOUCH_CS, LOW);
  bus.transfer(0xB1);                             // Z1, 12-bit, differential
  int16_t z1 = bus.transfer16(0xC1) >> 3;        // start Z2
  z = z1 + 4095;
  int16_t z2 = bus.transfer16(0x91) >> 3;        // start X
  z -= z2;
  if (z >= TOUCH_Z_THRESHOLD) {
    bus.transfer16(0x91);                         // dummy first X is noisy
    data[0] = bus.transfer16(0xD1) >> 3;           // Y
    data[1] = bus.transfer16(0x91) >> 3;           // X
    data[2] = bus.transfer16(0xD1) >> 3;           // Y
    data[3] = bus.transfer16(0x91) >> 3;           // X
  }
  data[4] = bus.transfer16(0xD0) >> 3;             // final Y, power down
  data[5] = bus.transfer16(0x0000) >> 3;           // final X
  digitalWrite(TOUCH_CS, HIGH);
  bus.endTransaction();

  if (z < 0) z = 0;
  if (z < TOUCH_Z_THRESHOLD) {
    zraw = 0;
    rx = 0;
    ry = 0;
    return;
  }
  zraw = (uint16_t)z;
  // data[0], data[2], data[4] are all Y-axis readings; data[1],data[3],data[5] X.
  rx = (uint16_t)bestTwo(data[0], data[2], data[4]);
  ry = (uint16_t)bestTwo(data[1], data[3], data[5]);
}

void XptTouch::update() {
  uint32_t now = millis();
  if (now - lastReadMs < 8) return;
  lastReadMs = now;
  readRaw();
}

bool XptTouch::screenPoint(int &x, int &y) const {
  if (!isDown()) return false;
  float fx = ax * rx + bx * ry + cx;
  float fy = ay * rx + by * ry + cy;
  if (fx < -20 || fx > SCREEN_W + 20 || fy < -20 || fy > SCREEN_H + 20) return false;
  x = constrain((int)(fx + 0.5f), 0, SCREEN_W - 1);
  y = constrain((int)(fy + 0.5f), 0, SCREEN_H - 1);
  return true;
}

bool XptTouch::calibrateFromPoints(const uint16_t *rxp, const uint16_t *ryp,
                                   const int16_t *sxp, const int16_t *syp) {
  // Least-squares affine fit through the four target centres. This also
  // averages out pressure-dependent raw jitter much better than a 3-point fit.
  constexpr int N = 4;
  double Sxx = 0, Sxy = 0, Syy = 0, Sx = 0, Sy = 0;
  double TxsX = 0, TysX = 0, SsX = 0;
  double TxsY = 0, TysY = 0, SsY = 0;
  for (int i = 0; i < N; i++) {
    double x = rxp[i], y = ryp[i];
    Sxx += x * x; Sxy += x * y; Syy += y * y; Sx += x; Sy += y;
    TxsX += x * sxp[i]; TysX += y * sxp[i]; SsX += sxp[i];
    TxsY += x * syp[i]; TysY += y * syp[i]; SsY += syp[i];
  }
  double A = Sxx, B = Sxy, C = Sx, D = Syy, E = Sy, n = N;
  double det = A * (D * n - E * E) - B * (B * n - E * C) + C * (B * E - D * C);
  if (fabs(det) < 1e5) return false;
  auto solve = [&](double tx, double ty, double ts, double &a, double &b, double &c) {
    a = (tx * (D * n - E * E) - B * (ty * n - E * ts) + C * (ty * E - D * ts)) / det;
    b = (A * (ty * n - E * ts) - tx * (B * n - E * C) + C * (B * ts - ty * C)) / det;
    c = (A * (D * ts - E * ty) - B * (B * ts - C * ty) + tx * (B * E - D * C)) / det;
  };
  double fax, fbx, fcx, fay, fby, fcy;
  solve(TxsX, TysX, SsX, fax, fbx, fcx);
  solve(TxsY, TysY, SsY, fay, fby, fcy);
  if (!isfinite(fax) || !isfinite(fay) || fabs(fax) > 0.5 || fabs(fby) > 0.5) return false;
  // Reject obviously bad touches: all four captured points must land near their targets.
  double maxErr = 0;
  for (int i = 0; i < N; i++) {
    double ex = fax * rxp[i] + fbx * ryp[i] + fcx - sxp[i];
    double ey = fay * rxp[i] + fby * ryp[i] + fcy - syp[i];
    maxErr = max(maxErr, sqrt(ex * ex + ey * ey));
  }
  if (!isfinite(maxErr) || maxErr > 42.0) {
    Serial.printf("[touchcal] rejected calibration: max residual %.1f px\n", maxErr);
    return false;
  }
  ax = (float)fax; bx = (float)fbx; cx = (float)fcx;
  ay = (float)fay; by = (float)fby; cy = (float)fcy;
  Serial.printf("[touchcal] affine fit max residual %.1f px\n", maxErr);
  calibrated = true;
  saveCalibration();
  return true;
}

bool XptTouch::loadCalibration() {
  Preferences p;
  if (!p.begin(PREF_NS, true)) return false;
  TouchCal c;
  bool ok = p.getBytesLength("touchcal") == sizeof(c) && p.getBytes("touchcal", &c, sizeof(c)) == sizeof(c);
  p.end();
  if (!ok || c.magic != CAL_MAGIC || c.version != 1) return false;
  ax = c.c[0]; bx = c.c[1]; cx = c.c[2]; ay = c.c[3]; by = c.c[4]; cy = c.c[5];
  return true;
}

void XptTouch::saveCalibration() {
  Preferences p;
  if (!p.begin(PREF_NS, false)) return;
  TouchCal c{CAL_MAGIC, 1, 0, {ax, bx, cx, ay, by, cy}};
  p.putBytes("touchcal", &c, sizeof(c));
  p.end();
}
