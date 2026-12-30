/*
 * AERIS — a calm, tactile weather station for the ESP32-2432S028 family.
 *
 * Hardware expected: classic ESP32 dev/CYD board, 240x320 ILI9341-class TFT
 * (TFT_eSPI, landscape rotation), XPT2046 resistive touch on its own HSPI bus.
 * Services: Open-Meteo forecast + air quality, ipwho.is IP locating, built-in
 * captive portal for Wi-Fi and city setup. No API key is required.
 *
 * Libraries (Arduino Library Manager): TFT_eSPI by Bodmer, ArduinoJson by
 * Benoit Blanchon. Board package: esp32 by Espressif (tested with 3.3.12).
 */
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <time.h>
#include "config.h"
#include "models.h"
#include "touch_xpt.h"
#include "weather_service.h"
#include "ui.h"
#ifdef AERIS_DEMO_BUILD
#include "demo_data.h"
#endif

TFT_eSPI tft = TFT_eSPI();
AerisState gAeris;
WeatherService weather;
XptTouch touch;

enum RunMode : uint8_t { MODE_BOOT, MODE_CONNECTING, MODE_RUN, MODE_PORTAL, MODE_CALIBRATE, MODE_ERROR };
RunMode runMode = MODE_BOOT;
PageId currentPage = PAGE_NOW;
uint32_t lastAnimMs = 0;
uint32_t lastWifiTryMs = 0;
bool lastTouchDown = false;
char lastClockKey[16] = "";
bool clockKeyValid = false;
bool noticeWasVisible = false;

void showPage(PageId p) {
  uint32_t t0 = millis();
  UI::drawPage(p);
  Serial.printf("[ui] page %u rendered in %lu ms; heap=%u\n", (unsigned)p, (unsigned long)(millis() - t0), (unsigned)ESP.getFreeHeap());
}

#ifdef AERIS_DEMO_BUILD
bool demoStaticScreen = false;
// Development-only framebuffer readback. A host can walk every page in the
// real firmware and save the actual pixels from the ILI9341 GRAM over USB.
void dumpFramebuffer() {
  const int band = 16;
  uint16_t *buf = (uint16_t *)malloc((size_t)SCREEN_W * band * 2);
  if (!buf) { Serial.println("[dump] out of memory"); return; }
  Serial.flush();
  Serial.printf("[dump] start %u %u\n", (unsigned)SCREEN_W, (unsigned)SCREEN_H);
  for (int y = 0; y < SCREEN_H; y += band) {
    int rows = min(band, SCREEN_H - y);
    tft.readRect(0, y, SCREEN_W, rows, buf);
    Serial.write((const uint8_t *)buf, (size_t)SCREEN_W * rows * 2);
    yield();
  }
  Serial.flush();
  free(buf);
  Serial.println("\n[dump] end");
}

void handleDebugSerial() {
  while (Serial.available()) {
    int c = Serial.read();
    if (c >= '1' && c <= '5') {
      currentPage = (PageId)(c - '1');
      gAeris.rt.selectedHour = 0;
      demoStaticScreen = false;
      showPage(currentPage);
    } else if (c == 's') {
      dumpFramebuffer();
    } else if (c == 'r') {
      gAeris.rt.selectedHour = 2;
      demoStaticScreen = false;
      showPage(currentPage);
    } else if (c == 'b') {
      demoStaticScreen = true;
      UI::drawBoot();
      Serial.println("[demo] preview=boot");
    } else if (c == 'l') {
      demoStaticScreen = true;
      UI::drawLoading("Updating forecast");
      Serial.println("[demo] preview=loading");
    } else if (c == 'e') {
      demoStaticScreen = true;
      UI::drawEmptyError("Couldn't reach the weather service.");
      Serial.println("[demo] preview=empty");
    } else if (c == 'p') {
      WeatherData backup = gAeris.wx;
      gAeris.wx.dailyCount = 0;   // first-run palette (no cached weather yet)
      UI::drawSetupPortal(weather.portalSsid());
      gAeris.wx = backup;
      demoStaticScreen = true;
      Serial.printf("[demo] preview=portal ssid=%s\n", weather.portalSsid());
    } else if (c == 'w') {
      static const int codes[] = {0, 2, 3, 45, 51, 63, 66, 73, 95, 0, 3, 0};
      static const int days[] = {1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 1};
      static const float temps[] = {22.4f, 18.6f, 14.2f, 9.8f, 12.1f, 11.3f, 0.4f, -3.5f, 27.0f, 4.8f, -12.4f, 41.0f};
      static int variant = -1;
      variant = (variant + 1) % 12;
      gAeris.wx.current.weatherCode = (int16_t)codes[variant];
      gAeris.wx.current.isDay = (int16_t)days[variant];
      gAeris.wx.current.temperatureC = temps[variant];
      gAeris.wx.current.apparentC = temps[variant] - 2.3f;
      currentPage = PAGE_NOW;
      demoStaticScreen = false;
      showPage(currentPage);
      Serial.printf("[demo] variant=%d code=%d day=%d temp=%.1f\n", variant, codes[variant], days[variant], temps[variant]);
    } else if (c == 'u') {
      gAeris.cfg.metric = gAeris.cfg.metric ? 0 : 1;
      demoStaticScreen = false;
      showPage(currentPage);
      Serial.printf("[demo] metric=%u\n", gAeris.cfg.metric);
    } else if (c == 'a') {
      UI::animateNow();
      Serial.printf("[demo] tick=%lu\n", (unsigned long)gAeris.rt.animTick);
    } else if (c == 'x') {
      demoStaticScreen = true;
      Serial.println("[demo] animation paused for frame stepping");
    } else if (c == 'q') {
      static const float aqiCases[] = {32.0f, 99.0f, 100.0f, 153.0f, 7.0f, -1.0f};
      static int aqiCase = 0;
      float aqi = aqiCases[aqiCase++ % 6];
      gAeris.wx.air.valid = aqi >= 0.0f ? 1 : 0;
      if (aqi >= 0.0f) gAeris.wx.air.europeanAqi = aqi;
      currentPage = PAGE_AIR;
      demoStaticScreen = false;
      showPage(currentPage);
      Serial.printf("[demo] aqi=%.0f valid=%u\n", aqi, gAeris.wx.air.valid);
    }
  }
}
#endif

uint32_t appNowUtc() {
  time_t t = time(nullptr);
  if (t > 1700000000) return (uint32_t)t;
  if (gAeris.wx.fetchedAt) return gAeris.wx.fetchedAt + (millis() - gAeris.rt.lastFetchAttemptMs) / 1000;
  return 0;
}

void setNotice(const char *message, uint32_t durationMs) {
  snprintf(gAeris.rt.notice, sizeof(gAeris.rt.notice), "%s", message);
  gAeris.rt.noticeUntil = millis() + durationMs;
  Serial.printf("[notice] %s\n", message);
}

void onWifiProgress(uint8_t pct) {
  UI::drawConnecting(gAeris.cfg.ssid, pct);
}

void enterPortal() {
  runMode = MODE_PORTAL;
  gAeris.rt.loading = false;
  gAeris.rt.noticeUntil = 0;
  noticeWasVisible = false;
  weather.startPortal();
  UI::drawSetupPortal(weather.portalSsid());
  Serial.println("[mode] portal / setup screen");
}

void beginNtp() {
  if (!gAeris.rt.ntpStarted) {
    configTime(0, 0, "pool.ntp.org", "time.cloudflare.com", "time.google.com");
    gAeris.rt.ntpStarted = true;
  }
}

bool waitForNtp(uint32_t timeoutMs) {
  uint32_t start = millis();
  time_t now = time(nullptr);
  while (now < 1700000000 && millis() - start < timeoutMs) {
    delay(60);
    now = time(nullptr);
  }
  gAeris.rt.timeSynced = now > 1700000000;
  Serial.printf("[clock] NTP %s; epoch=%lu\n", gAeris.rt.timeSynced ? "synchronised" : "not ready yet", (unsigned long)now);
  return gAeris.rt.timeSynced;
}

void startWeatherRefresh(bool fullLoader, const char *headline = "Updating forecast") {
  if (gAeris.rt.demoMode) {
    setNotice("Demo mode - sample forecast stays on screen", 4000);
    showPage(currentPage);
    return;
  }
  if (!gAeris.rt.wifiConnected) {
    setNotice("Wi-Fi is offline - showing saved forecast", 6000);
    showPage(currentPage);
    return;
  }
  gAeris.rt.loading = true;
  if (fullLoader) UI::drawLoading(headline);
  else UI::refreshTopbar();
  bool ok = weather.refreshAll();
  gAeris.rt.loading = false;
  gAeris.rt.timeSynced = time(nullptr) > 1700000000;
  if (ok) {
    gAeris.rt.hadFetchError = false;
    gAeris.rt.selectedHour = 0;
    gAeris.rt.noticeUntil = 0;
    noticeWasVisible = false;
  } else {
    setNotice("Forecast update failed - showing last saved data", 7000);
  }
  showPage(currentPage);
}

void startStation() {
  runMode = MODE_CONNECTING;
  gAeris.rt.loading = true;
  gAeris.rt.hadFetchError = false;
  UI::drawConnecting(gAeris.cfg.ssid, 2);
  bool connected = weather.connectStation(WIFI_CONNECT_MS, onWifiProgress);
  gAeris.rt.wifiConnected = connected;
  if (!connected) {
    gAeris.rt.loading = false;
    gAeris.rt.hadFetchError = true;
    if (gAeris.wx.dailyCount > 0) {
      runMode = MODE_RUN;
      currentPage = PAGE_NOW;
      setNotice("No Wi-Fi - showing saved forecast. Settings > Wi-Fi & city to reconnect.", 9000);
      showPage(currentPage);
    } else {
      enterPortal();
    }
    lastWifiTryMs = millis();
    return;
  }
  weather.startStationWeb();
  UI::drawLoading("Syncing the clock");
  waitForNtp(1800);

  if (gAeris.cfg.locationDirty || gAeris.cfg.place[0] == 0) {
    UI::drawLoading("Finding your sky");
    weather.resolveLocation();
  }
  UI::drawLoading("Updating forecast");
  bool ok = weather.refreshAll();
  gAeris.rt.loading = false;
  if (ok) {
    gAeris.rt.hadFetchError = false;
    gAeris.rt.selectedHour = 0;
    gAeris.rt.noticeUntil = 0;
    noticeWasVisible = false;
    runMode = MODE_RUN;
    currentPage = PAGE_NOW;
    gAeris.rt.animTick = 0;
    showPage(currentPage);
  } else if (gAeris.wx.dailyCount > 0) {
    gAeris.rt.hadFetchError = true;
    runMode = MODE_RUN;
    currentPage = PAGE_NOW;
    setNotice("Couldn't reach Open-Meteo - showing saved forecast", 8000);
    showPage(currentPage);
  } else {
    runMode = MODE_ERROR;
    UI::drawEmptyError("Couldn't reach the weather service.");
    Serial.println("[mode] error / empty forecast");
  }
}

// ───────────────────────── Wi-Fi recovery while running ───────────────────
void tickConnectivity() {
  if (gAeris.rt.demoMode || gAeris.rt.portalActive) return;
  bool link = WiFi.status() == WL_CONNECTED;
  if (!link && gAeris.rt.wifiConnected) {
    gAeris.rt.wifiConnected = false;
    gAeris.rt.hadFetchError = true;
    UI::refreshTopbar();
    Serial.println("[net] Wi-Fi link lost; keeping cached forecast");
  }
  if (link && !gAeris.rt.wifiConnected) {
    gAeris.rt.wifiConnected = true;
    Serial.printf("[net] Wi-Fi restored  IP=%s\n", WiFi.localIP().toString().c_str());
    weather.startStationWeb();
    beginNtp();
    waitForNtp(800);
    if (gAeris.cfg.locationDirty) weather.resolveLocation();
    gAeris.rt.loading = true;
    UI::refreshTopbar();
    bool ok = weather.refreshAll();
    gAeris.rt.loading = false;
    if (ok) {
      gAeris.rt.hadFetchError = false;
      gAeris.rt.selectedHour = 0;
    } else {
      setNotice("Still offline - cached forecast retained", 6000);
    }
    showPage(currentPage);
    return;
  }
  if (!link && !gAeris.rt.wifiConnected) {
    if (lastWifiTryMs == 0 || millis() - lastWifiTryMs >= WIFI_RETRY_MS) {
      lastWifiTryMs = millis();
      Serial.println("[net] retrying saved Wi-Fi network");
      WiFi.reconnect();
    }
  }
}

// ────────────────────────────── touch calibration ─────────────────────────
bool captureCalibrationPoint(uint16_t &rawX, uint16_t &rawY) {
  uint32_t start = millis();
  // Wait for a press (or a release carried over from the Settings tap).
  while (touch.isDown() && millis() - start < 2500) { touch.update(); delay(4); }
  start = millis();
  while (!touch.isDown() && millis() - start < 30000) { touch.update(); delay(2); }
  if (!touch.isDown()) return false;
  uint32_t sumX = 0, sumY = 0;
  int count = 0;
  uint32_t sampleStart = millis();
  while (millis() - sampleStart < 260) {
    touch.update();
    if (touch.isDown()) {
      sumX += touch.rawX();
      sumY += touch.rawY();
      count++;
    }
    delay(3);
  }
  uint32_t release = millis();
  while (touch.isDown() && millis() - release < 3500) { touch.update(); delay(3); }
  if (count < 8) return false;
  rawX = (uint16_t)(sumX / count);
  rawY = (uint16_t)(sumY / count);
  Serial.printf("[touchcal] raw=%u,%u samples=%d\n", rawX, rawY, count);
  return true;
}

void runTouchCalibration() {
  runMode = MODE_CALIBRATE;
  gAeris.rt.loading = false;
  const int16_t sx[4] = {32, 288, 288, 32};
  const int16_t sy[4] = {63, 63, 195, 195};
  uint16_t rx[4], ry[4];
  bool capturedAll = true;
  for (uint8_t i = 0; i < 4; i++) {
    UI::drawCalibrationTarget(i, 0, 0);
    uint16_t a, b;
    if (!captureCalibrationPoint(a, b)) {
      capturedAll = false;
      Serial.printf("[touchcal] point %u timed out\n", (unsigned)i);
      break;
    }
    rx[i] = a;
    ry[i] = b;
    UI::drawCalibrationTarget(i, a, b);
    delay(100);
  }
  bool ok = capturedAll && touch.calibrateFromPoints(rx, ry, sx, sy);
  Serial.printf("[touchcal] %s; idle pressure=%u\n", ok ? "success" : "failed", touch.pressure());
  UI::drawCalibrationDone(ok);
  delay(ok ? 1300 : 2200);
  runMode = MODE_RUN;
  currentPage = PAGE_SETTINGS;
  showPage(currentPage);
}

// ──────────────────────────────── settings ────────────────────────────────
void handleSetting(SettingsAction action) {
  switch (action) {
    case SA_UNITS:
      gAeris.cfg.metric = gAeris.cfg.metric ? 0 : 1;
      weather.saveConfig();
      showPage(PAGE_SETTINGS);
      break;
    case SA_CLOCK:
      gAeris.cfg.use24h = gAeris.cfg.use24h ? 0 : 1;
      weather.saveConfig();
      showPage(PAGE_SETTINGS);
      break;
    case SA_BRIGHT_DOWN:
    case SA_BRIGHT_UP: {
      int b = (int)gAeris.cfg.brightness + (action == SA_BRIGHT_UP ? 5 : -5);
      gAeris.cfg.brightness = (uint8_t)constrain(b, 15, 100);
      weather.saveConfig();
      UI::applyBrightness(gAeris.cfg.brightness);
      showPage(PAGE_SETTINGS);
      break;
    }
    case SA_REFRESH:
      currentPage = PAGE_NOW;
      startWeatherRefresh(true, "Updating forecast");
      break;
    case SA_PORTAL:
      enterPortal();
      break;
    case SA_CALIBRATE:
      runTouchCalibration();
      break;
    default: break;
  }
}

void handleTouchDown(int x, int y) {
  int nav = UI::navHit(x, y);
  if (nav >= 0) {
    if (currentPage != (PageId)nav) {
      currentPage = (PageId)nav;
      showPage(currentPage);
    }
    return;
  }
  if (currentPage == PAGE_SETTINGS) {
    SettingsAction act = UI::settingsActionAt(x, y);
    if (act != SA_NONE) handleSetting(act);
    return;
  }
  if (currentPage == PAGE_HOURLY) {
    int idx = UI::hourIndexAt(x, y);
    if (idx >= 0 && idx != gAeris.rt.selectedHour) {
      gAeris.rt.selectedHour = idx;
      showPage(PAGE_HOURLY);
    }
    return;
  }
  if (currentPage == PAGE_NOW) {
    int dx = x - 157, dy = y - 74;
    if (dx * dx + dy * dy <= 30 * 30) {
      Serial.println("[touch] weather orb tapped: refresh");
      startWeatherRefresh(false);
    }
  }
}

// ─────────────────────────────── main loop ────────────────────────────────
void tickClock() {
  uint32_t now = appNowUtc();
  if (!now) return;
  char key[16];
  formatClock(now, gAeris.wx.utcOffsetSeconds, gAeris.cfg.use24h, key, sizeof(key));
  if (!clockKeyValid || strcmp(key, lastClockKey) != 0) {
    strcpy(lastClockKey, key);
    clockKeyValid = true;
    UI::refreshTopbar();
  }
}

void tickNotice() {
  bool visible = gAeris.rt.noticeUntil && (int32_t)(millis() - gAeris.rt.noticeUntil) < 0;
  if (noticeWasVisible && !visible) {
    gAeris.rt.noticeUntil = 0;
    if (runMode == MODE_RUN) showPage(currentPage);
  }
  noticeWasVisible = visible;
}

void setup() {
#ifdef AERIS_DEMO_BUILD
  Serial.begin(921600);
#else
  Serial.begin(115200);
#endif
  delay(250);
  Serial.println();
  Serial.println("============================================================");
  Serial.printf(" AERIS weather station  v%s  -  ESP32 / ILI9341 / XPT2046\n", AERIS_VERSION);
  Serial.println("============================================================");

  tft.init();
  tft.setRotation(TFT_ROTATION);
  tft.fillScreen(TFT_BLACK);
  Serial.printf("[tft] TFT_eSPI init: %dx%d, rotation %u\n", tft.width(), tft.height(), tft.getRotation());

  UI::begin();
  weather.begin();
  Serial.printf("[boot] config saved=%s, ssid='%s', metric=%u, brightness=%u, cache=%s\n",
                gAeris.cfg.ssid[0] ? "yes" : "no", gAeris.cfg.ssid, gAeris.cfg.metric, gAeris.cfg.brightness,
                gAeris.wx.dailyCount > 0 ? "hit" : "empty");
  UI::applyBrightness(gAeris.cfg.brightness);

  touch.begin();
  Serial.printf("[touch] XPT2046 on dedicated HSPI (CLK25/MISO39/MOSI32/CS33), calibration=%s, idleZ=%u\n",
                touch.calibrated ? "custom" : "default", touch.pressure());

  UI::drawBoot();
  delay(700);

#ifdef AERIS_DEMO_BUILD
  loadDemoForecast();
  gAeris.rt.demoMode = true;
  gAeris.rt.wifiConnected = true;   // visual only: draws the signal bars, no radio work is done
  gAeris.rt.lastFetchAttemptMs = millis();
  runMode = MODE_RUN;
  currentPage = PAGE_NOW;
  Serial.printf("[demo] AERIS_DEMO_BUILD: showing sample forecast (%u hourly, %u daily), heap=%u\n", gAeris.wx.hourlyCount, gAeris.wx.dailyCount, (unsigned)ESP.getFreeHeap());
  showPage(currentPage);
  return;
#endif

  if (gAeris.cfg.ssid[0] == 0) {
    Serial.println("[boot] first run: no Wi-Fi credentials, launching setup portal");
    enterPortal();
  } else {
    startStation();
  }
}

void loop() {
  weather.handleWeb();

  if (runMode == MODE_PORTAL) {
    static uint32_t lastDots = 0;
    if (millis() - lastDots > 5000) {
      lastDots = millis();
      Serial.printf("[portal] waiting for setup  heap=%u  clients=%u\n", (unsigned)ESP.getFreeHeap(), (unsigned)WiFi.softAPgetStationNum());
    }
    return;
  }

#ifdef AERIS_DEMO_BUILD
  handleDebugSerial();
  if (demoStaticScreen) { delay(2); return; }
#endif

  touch.update();
  bool down = touch.isDown();
  bool fresh = down && !lastTouchDown;
  lastTouchDown = down;
  int tx = -1, ty = -1;
  bool point = down && touch.screenPoint(tx, ty);

  if (runMode == MODE_ERROR) {
    if (fresh) enterPortal();
    return;
  }
  if (runMode != MODE_RUN) return;

  if (fresh && point) {
    Serial.printf("[touch] press x=%d y=%d z=%u raw=%u,%u page=%u\n", tx, ty, touch.pressure(), touch.rawX(), touch.rawY(), (unsigned)currentPage);
    handleTouchDown(tx, ty);
    if (runMode != MODE_RUN) return;
  } else if (down && point && currentPage == PAGE_HOURLY) {
    int idx = UI::hourIndexAt(tx, ty);
    if (idx >= 0 && idx != gAeris.rt.selectedHour) {
      gAeris.rt.selectedHour = idx;
      showPage(PAGE_HOURLY);
    }
  }

  tickConnectivity();
  if (runMode != MODE_RUN) return;

  if (!gAeris.rt.demoMode && gAeris.rt.wifiConnected) {
    uint32_t due = gAeris.rt.hadFetchError ? 60000UL : REFRESH_INTERVAL_MS;
    if (millis() - gAeris.rt.lastFetchAttemptMs >= due && !gAeris.rt.loading) {
      startWeatherRefresh(false);
    }
  }

  tickClock();
  tickNotice();

  if (currentPage == PAGE_NOW && gAeris.wx.dailyCount > 0 && millis() - lastAnimMs >= 105) {
    lastAnimMs = millis();
    UI::animateNow();
  }
  delay(2);
}
