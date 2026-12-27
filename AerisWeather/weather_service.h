#pragma once
#include <Arduino.h>
#include <FS.h>
// TFT_eSPI defines FS_NO_GLOBALS, so pull fs::FS into scope for WebServer.
using fs::FS;
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include "app_state.h"

class WeatherService {
 public:
  WeatherService();
  void begin();
  void makeDefaultConfig();
  bool loadConfig();
  bool saveConfig();
  bool loadCache();
  bool saveCache();

  bool connectStation(uint32_t timeoutMs, void (*onProgress)(uint8_t) = nullptr);
  void startPortal();
  void startStationWeb();
  void handleWeb();
  bool resolveLocation();
  bool fetchForecast();
  bool fetchAir();
  bool refreshAll();
  bool stationReady() const { return WiFi.status() == WL_CONNECTED; }

  const char* portalSsid() const { return apSsid; }

 private:
  WebServer server;
  DNSServer dns;
  bool started = false;
  bool portalDns = false;
  uint32_t restartAt = 0;
  char apSsid[24] = {0};

  void registerRoutes();
  void handleRoot();
  void handleSave();
  void handleNotFound();
  void handleStatus();
  void redirectRoot();
  String renderPage();
  void sendSavedPage();
  bool fetchUrl(const String &url, String &payload, int &httpCode, int timeoutMs);
  bool geocodeCity(const char *name, const char *countryCode, float &lat, float &lon,
                   char *place, size_t placeN, char *region, size_t regionN, char *tz, size_t tzN);
  bool ipLocate(float &lat, float &lon, char *place, size_t placeN,
                char *region, size_t regionN, char *tz, size_t tzN);
};
