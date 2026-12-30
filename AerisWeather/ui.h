#pragma once
#include <TFT_eSPI.h>
#include "app_state.h"

enum PageId : uint8_t {
  PAGE_NOW = 0,
  PAGE_HOURLY = 1,
  PAGE_WEEK = 2,
  PAGE_AIR = 3,
  PAGE_SETTINGS = 4,
  PAGE_COUNT = 5
};

enum SettingsAction : uint8_t {
  SA_NONE = 0,
  SA_UNITS,
  SA_CLOCK,
  SA_AUTO_DIM,
  SA_NIGHT_SLIDER,
  SA_REFRESH,
  SA_PORTAL,
  SA_CALIBRATE
};

namespace UI {
  void begin();
  void setBacklightPwm(uint8_t duty);
  void refreshLightingControl();
  void drawBoot();
  void drawConnecting(const char *ssid, uint8_t percent);
  void drawLoading(const char *headline);
  void drawSetupPortal(const char *apSsid);
  void drawEmptyError(const char *message);

  void drawPage(PageId page);
  void refreshTopbar();
  void animateNow();

  int navHit(int x, int y);                 // PageId or -1
  int hourIndexAt(int x, int y);             // 0..hourlyCount-1 or -1
  SettingsAction settingsActionAt(int x, int y);
  uint8_t nightBrightnessAt(int x);         // maps slider touch X to 10..60 %

  // Calibration wizard drawing helpers (input lives in the main sketch).
  void drawCalibrationTarget(uint8_t index, uint16_t rawX, uint16_t rawY);
  void drawCalibrationDone(bool success);
}
