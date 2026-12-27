#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "config.h"

// Dedicated XPT2046 driver for the ESP32-2432S028 touch bus.
// The acquisition sequence follows Paul Stoffregen's XPT2046_Touchscreen
// algorithm (MIT), inlined here so the project needs only TFT_eSPI + ArduinoJson.
class XptTouch {
 public:
  XptTouch();
  bool begin();
  void update();
  bool isDown() const { return zraw >= TOUCH_Z_THRESHOLD; }
  bool screenPoint(int &x, int &y) const;
  uint16_t pressure() const { return zraw; }
  uint16_t rawX() const { return rx; }
  uint16_t rawY() const { return ry; }

  void resetCalibration();
  bool loadCalibration();
  void saveCalibration();
  bool calibrateFromPoints(const uint16_t *rawXv, const uint16_t *rawYv,
                           const int16_t *screenXv, const int16_t *screenYv);
  bool calibrated = false;

 private:
  SPIClass bus;
  uint16_t rx = 0, ry = 0, zraw = 0;
  uint32_t lastReadMs = 0;
  float ax, bx, cx, ay, by, cy;

  static int16_t bestTwo(int16_t a, int16_t b, int16_t c);
  void readRaw();
};
