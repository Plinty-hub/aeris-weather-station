#include "weather_service.h"
#include "config.h"
#include "portal_html.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Preferences.h>
#include <time.h>

namespace {
String trimmed(const String &s) {
  String t = s;
  t.trim();
  return t;
}

String urlEncode(const char *s) {
  static const char *hex = "0123456789ABCDEF";
  String out;
  for (const uint8_t *p = (const uint8_t *)s; *p; ++p) {
    if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
        (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.' || *p == '~') {
      out += (char)*p;
    } else {
      out += '%';
      out += hex[*p >> 4];
      out += hex[*p & 0x0F];
    }
  }
  return out;
}

String htmlEscape(const char *s) {
  String out;
  for (const char *p = s; p && *p; ++p) {
    switch (*p) {
      case '&': out += F("&amp;"); break;
      case '<': out += F("&lt;"); break;
      case '>': out += F("&gt;"); break;
      case '"': out += F("&quot;"); break;
      case '\'': out += F("&#39;"); break;
      default: out += *p; break;
    }
  }
  return out;
}

void copyText(char *dst, size_t n, const char *src) {
  if (!n) return;
  strlcpy(dst, src ? src : "", n);
}

uint32_t epochNowOr(uint32_t fallback) {
  time_t t = time(nullptr);
  return t > 1700000000 ? (uint32_t)t : fallback;
}
}

WeatherService::WeatherService() : server(80) {}

void WeatherService::makeDefaultConfig() {
  memset(&gAeris.cfg, 0, sizeof(gAeris.cfg));
  Config &c = gAeris.cfg;
  c.magic = CFG_MAGIC;
  c.version = CFG_VERSION;
  c.metric = 1;
  c.use24h = 1;
  c.brightness = 100;        // legacy field retained for NVS layout compatibility
  c.nightBrightness = NIGHT_PCT_DEFAULT;
  c.autoDimEnabled = 1;
  c.autoLocation = 1;
  c.locationDirty = 1;
  c.lat = FALLBACK_LAT;
  c.lon = FALLBACK_LON;
  copyText(c.place, sizeof(c.place), "Locating...");
  copyText(c.region, sizeof(c.region), "");
  copyText(c.timezone, sizeof(c.timezone), "UTC");
}

void WeatherService::begin() {
  snprintf(apSsid, sizeof(apSsid), "Aeris-Setup-%04X", (unsigned)(ESP.getEfuseMac() & 0xFFFF));
  if (!loadConfig()) {
    makeDefaultConfig();
    saveConfig();
  }
  if (!loadCache()) {
    memset(&gAeris.wx, 0, sizeof(gAeris.wx));
    gAeris.wx.magic = WX_MAGIC;
    gAeris.wx.version = WX_VERSION;
    gAeris.wx.utcOffsetSeconds = 0;
  }
  gAeris.rt.lastFetchAttemptMs = millis();
}

bool WeatherService::loadConfig() {
  Preferences p;
  if (!p.begin(PREF_NS, true)) return false;
  Config c;
  bool ok = p.getBytesLength(PREF_CFG) == sizeof(c) && p.getBytes(PREF_CFG, &c, sizeof(c)) == sizeof(c);
  p.end();
  if (!ok || c.magic != CFG_MAGIC || (c.version != CFG_VERSION && c.version != 3)) return false;
  bool migrated = c.version == 3;
  c.ssid[sizeof(c.ssid) - 1] = 0;
  c.password[sizeof(c.password) - 1] = 0;
  c.requestedCity[sizeof(c.requestedCity) - 1] = 0;
  c.requestedCountry[sizeof(c.requestedCountry) - 1] = 0;
  c.place[sizeof(c.place) - 1] = 0;
  c.region[sizeof(c.region) - 1] = 0;
  c.timezone[sizeof(c.timezone) - 1] = 0;
  c.brightness = constrain((int)c.brightness, 15, 100);
  if (migrated) {
    // v3 used the two bytes now holding these fields as reserved zeros. Keep
    // Wi-Fi, city and other settings, and give the new schedule safe defaults.
    c.version = CFG_VERSION;
    c.nightBrightness = NIGHT_PCT_DEFAULT;
    c.autoDimEnabled = 1;
  }
  c.nightBrightness = (uint8_t)constrain((int)c.nightBrightness, NIGHT_PCT_MIN, NIGHT_PCT_MAX);
  c.autoDimEnabled = c.autoDimEnabled ? 1 : 0;
  gAeris.cfg = c;
  if (migrated) {
    saveConfig();
    Serial.printf("[cfg] migrated v3 -> v%d: auto-dim ON, night brightness %u%%\n", CFG_VERSION, c.nightBrightness);
  }
  return true;
}

bool WeatherService::saveConfig() {
  gAeris.cfg.magic = CFG_MAGIC;
  gAeris.cfg.version = CFG_VERSION;
  gAeris.cfg.savedAt = epochNowOr(gAeris.cfg.savedAt + 1);
  Preferences p;
  if (!p.begin(PREF_NS, false)) return false;
  size_t n = p.putBytes(PREF_CFG, &gAeris.cfg, sizeof(gAeris.cfg));
  p.end();
  return n == sizeof(gAeris.cfg);
}

bool WeatherService::loadCache() {
  Preferences p;
  if (!p.begin(PREF_NS, true)) return false;
  WeatherData w;
  bool ok = p.getBytesLength(PREF_CACHE) == sizeof(w) && p.getBytes(PREF_CACHE, &w, sizeof(w)) == sizeof(w);
  p.end();
  if (!ok || w.magic != WX_MAGIC || w.version != WX_VERSION) return false;
  if (w.hourlyCount > 24 || w.dailyCount > 7 || w.dailyCount == 0) return false;
  if (!isfinite(w.current.temperatureC) || w.current.temperatureC < -100 || w.current.temperatureC > 70) return false;
  gAeris.wx = w;
  return true;
}

bool WeatherService::saveCache() {
  Preferences p;
  if (!p.begin(PREF_NS, false)) return false;
  size_t n = p.putBytes(PREF_CACHE, &gAeris.wx, sizeof(gAeris.wx));
  p.end();
  return n == sizeof(gAeris.wx);
}

bool WeatherService::connectStation(uint32_t timeoutMs, void (*onProgress)(uint8_t)) {
  if (gAeris.cfg.ssid[0] == 0) return false;
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("aeris-weather");
  WiFi.setSleep(false);
  WiFi.begin(gAeris.cfg.ssid, gAeris.cfg.password);
  uint32_t start = millis();
  uint8_t lastPct = 255;
  while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
    uint8_t pct = (uint8_t)constrain((int)((millis() - start) * 92UL / timeoutMs) + 5, 5, 94);
    if (onProgress && pct != lastPct) {
      lastPct = pct;
      onProgress(pct);
    }
    delay(80);
  }
  if (onProgress && WiFi.status() == WL_CONNECTED) onProgress(100);
  gAeris.rt.portalActive = false;
  gAeris.rt.wifiConnected = WiFi.status() == WL_CONNECTED;
  if (gAeris.rt.wifiConnected) {
    Serial.printf("[net] WiFi connected: %s  RSSI=%d dBm  IP=%s\n", WiFi.SSID().c_str(), WiFi.RSSI(), WiFi.localIP().toString().c_str());
    if (!gAeris.rt.ntpStarted) {
      configTime(0, 0, "pool.ntp.org", "time.cloudflare.com", "time.google.com");
      gAeris.rt.ntpStarted = true;
    }
  } else {
    Serial.printf("[net] WiFi connection timed out after %lu ms (status %d)\n", (unsigned long)timeoutMs, (int)WiFi.status());
  }
  return gAeris.rt.wifiConnected;
}

void WeatherService::startPortal() {
  Serial.println("[portal] switching radio to setup access point");
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
  delay(150);
  WiFi.mode(WIFI_AP);
  delay(100);
  IPAddress ip(192, 168, 4, 1), gateway(192, 168, 4, 1), subnet(255, 255, 255, 0);
  WiFi.softAPConfig(ip, gateway, subnet);
  bool ok = WiFi.softAP(apSsid, PORTAL_PASSWORD, 1, 0, 4);
  delay(200);
  portalDns = dns.start(53, "*", ip);
  if (!started) {
    registerRoutes();
    server.begin();
    started = true;
  }
  gAeris.rt.portalActive = true;
  gAeris.rt.wifiConnected = false;
  gAeris.rt.loading = false;
  restartAt = 0;
  Serial.printf("[portal] softAP=%s ok=%d dns=%d ip=%s\n", apSsid, ok, portalDns, WiFi.softAPIP().toString().c_str());
}

void WeatherService::startStationWeb() {
  if (started) return;
  registerRoutes();
  server.begin();
  started = true;
  portalDns = false;
  Serial.printf("[web] config panel at http://%s/\n", WiFi.localIP().toString().c_str());
}

void WeatherService::handleWeb() {
  if (!started) return;
  if (portalDns) dns.processNextRequest();
  server.handleClient();
  if (restartAt && (int32_t)(millis() - restartAt) >= 0) {
    Serial.println("[portal] settings saved; restarting into station mode");
    Serial.flush();
    delay(80);
    ESP.restart();
  }
}

void WeatherService::registerRoutes() {
  server.on("/", HTTP_GET, [this]() { handleRoot(); });
  server.on("/save", HTTP_POST, [this]() { handleSave(); });
  server.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
  server.on("/favicon.ico", HTTP_GET, [this]() { server.send(204, "text/plain", ""); });
  server.onNotFound([this]() { handleNotFound(); });
}

String WeatherService::renderPage() {
  String page = FPSTR(PORTAL_HTML);
  Config &c = gAeris.cfg;
  page.replace(F("{{SSID}}"), htmlEscape(c.ssid));
  page.replace(F("{{PASS_HINT}}"), c.password[0] ? F("Leave blank to keep saved password") : F("Password (if required)"));
  page.replace(F("{{AUTO_CHECKED}}"), c.autoLocation ? F("checked") : F(""));
  page.replace(F("{{CITY}}"), htmlEscape(c.requestedCity));
  page.replace(F("{{COUNTRY}}"), htmlEscape(c.requestedCountry));
  page.replace(F("{{LOC_DISABLED}}"), c.autoLocation ? F("loc") : F(""));
  page.replace(F("{{METRIC_CHECKED}}"), c.metric ? F("checked") : F(""));
  page.replace(F("{{IMPERIAL_CHECKED}}"), c.metric ? F("") : F("checked"));
  page.replace(F("{{CLOCK24_CHECKED}}"), c.use24h ? F("checked") : F(""));
  page.replace(F("{{CLOCK12_CHECKED}}"), c.use24h ? F("") : F("checked"));
  page.replace(F("{{NIGHT_BRIGHTNESS}}"), String(c.nightBrightness));
  page.replace(F("{{AUTO_DIM_CHECKED}}"), c.autoDimEnabled ? F("checked") : F(""));
  page.replace(F("{{VERSION}}"), F(AERIS_VERSION));
  return page;
}

void WeatherService::handleRoot() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html; charset=utf-8", renderPage());
}

void WeatherService::redirectRoot() {
  server.sendHeader("Location", "http://192.168.4.1/", true);
  server.send(302, "text/plain", "Open http://192.168.4.1/ to set up AERIS.");
}

void WeatherService::handleNotFound() {
  if (gAeris.rt.portalActive) {
    redirectRoot();
  } else {
    server.send(404, "text/plain", "Not found. Open / for AERIS settings.");
  }
}

void WeatherService::sendSavedPage() {
  String html = F("<!doctype html><html lang='en'><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>AERIS · Saved</title><style>body{margin:0;min-height:100vh;display:grid;place-items:center;background:radial-gradient(800px 500px at 20% 0,#164066,transparent 65%),#071321;color:#eef7ff;font:16px/1.55 system-ui,sans-serif}.card{max-width:430px;margin:24px;padding:34px;border:1px solid rgba(170,211,235,.17);border-radius:26px;background:rgba(16,37,56,.8);text-align:center}.tick{width:64px;height:64px;border-radius:50%;display:grid;place-items:center;margin:0 auto 18px;background:rgba(78,226,170,.13);color:#64efbd;font-size:34px}h1{font-size:32px;line-height:1.12;letter-spacing:-.03em;margin:0 0 12px}p{color:#a9c0d4;margin:0}.brand{letter-spacing:.28em;font-weight:700;font-size:13px;color:#ffd166;margin-bottom:24px}</style><div class='card'><div class='brand'>AERIS</div><div class='tick'>✓</div><h1>Settings saved.</h1><p>AERIS is restarting and joining your Wi-Fi now. The forecast will glide onto the display in a moment. If the Wi-Fi password was mistyped, reconnect to the AERIS setup network and try again.</p></div></html>");
  server.send(200, "text/html; charset=utf-8", html);
}

void WeatherService::handleSave() {
  if (!server.hasArg("ssid")) {
    server.send(400, "text/plain", "Missing Wi-Fi network name.");
    return;
  }
  String newSsid = trimmed(server.arg("ssid"));
  String newPass = server.arg("pass");
  String city = trimmed(server.hasArg("city") ? server.arg("city") : "");
  String cc = trimmed(server.hasArg("country") ? server.arg("country") : "");
  bool autoLoc = server.hasArg("autoLoc");
  bool isOpen = server.hasArg("open");
  if (newSsid.length() == 0 || newSsid.length() > 32 || newPass.length() > 64) {
    server.send(400, "text/plain", "Wi-Fi name or password is not the right length.");
    return;
  }
  if (!autoLoc && city.length() == 0) {
    server.send(400, "text/plain", "Enter a city or tick Use my network location.");
    return;
  }
  Config old = gAeris.cfg;
  Config c = gAeris.cfg;
  copyText(c.ssid, sizeof(c.ssid), newSsid.c_str());
  if (newPass.length() > 0) copyText(c.password, sizeof(c.password), newPass.c_str());
  else if (isOpen) c.password[0] = 0;
  else if (strcmp(c.ssid, old.ssid) != 0) c.password[0] = 0;
  c.autoLocation = autoLoc ? 1 : 0;
  if (autoLoc) {
    c.requestedCity[0] = 0;
    c.requestedCountry[0] = 0;
  } else {
    copyText(c.requestedCity, sizeof(c.requestedCity), city.c_str());
    cc.toUpperCase();
    if (cc.length() > 2) cc = cc.substring(0, 2);
    copyText(c.requestedCountry, sizeof(c.requestedCountry), cc.c_str());
  }
  c.metric = server.arg("units") == "metric" ? 1 : 0;
  c.use24h = server.arg("clock") == "24" ? 1 : 0;
  int night = server.hasArg("nightBrightness") ? server.arg("nightBrightness").toInt() : c.nightBrightness;
  c.nightBrightness = (uint8_t)constrain(night, NIGHT_PCT_MIN, NIGHT_PCT_MAX);
  c.autoDimEnabled = server.hasArg("autoDim") ? 1 : 0;
  c.brightness = 100; // legacy field; the scheduled controller owns the backlight now
  c.locationDirty = 1;
  c.place[0] = 0;
  c.region[0] = 0;
  c.lat = FALLBACK_LAT;
  c.lon = FALLBACK_LON;
  gAeris.cfg = c;
  saveConfig();
  Serial.printf("[portal] saved WiFi SSID=%s units=%s location=%s\n", c.ssid, c.metric ? "metric" : "imperial", c.autoLocation ? "auto" : c.requestedCity);
  sendSavedPage();
  restartAt = millis() + 1300;
}

void WeatherService::handleStatus() {
  Config &c = gAeris.cfg;
  String json = F("{\"firmware\":\"");
  json += F(AERIS_VERSION);
  json += F("\",\"ssid\":\"");
  json += htmlEscape(c.ssid);
  json += F("\",\"ip\":\"");
  json += WiFi.localIP().toString();
  json += F("\",\"place\":\"");
  json += htmlEscape(c.place);
  json += F("\",\"latitude\":");
  json += String(c.lat, 4);
  json += F(",\"longitude\":");
  json += String(c.lon, 4);
  json += F(",\"hasForecast\":");
  json += gAeris.wx.dailyCount > 0 ? F("true") : F("false");
  json += F(",\"autoDim\":");
  json += c.autoDimEnabled ? F("true") : F("false");
  json += F(",\"nightBrightness\":");
  json += String(c.nightBrightness);
  json += F(",\"freeHeap\":");
  json += String(ESP.getFreeHeap());
  json += F("}");
  server.send(200, "application/json", json);
}

bool WeatherService::fetchUrl(const String &url, String &payload, int &httpCode, int timeoutMs) {
  WiFiClientSecure client;
  client.setInsecure(); // no secret/API key is involved; see README for the trade-off
  HTTPClient http;
  http.setReuse(false);
  http.setTimeout(timeoutMs);
  http.setConnectTimeout(timeoutMs);
  payload = "";
  httpCode = 0;
  if (!http.begin(client, url)) {
    Serial.println("[net] HTTP begin failed");
    return false;
  }
  http.setUserAgent(F("AerisWeather/" AERIS_VERSION " ESP32"));
  httpCode = http.GET();
  if (httpCode == HTTP_CODE_OK) payload = http.getString();
  http.end();
  client.stop();
  return httpCode == HTTP_CODE_OK;
}

bool WeatherService::fetchForecast() {
  const Config &c = gAeris.cfg;
  String url = F("https://api.open-meteo.com/v1/forecast?latitude=");
  url += String(c.lat, 4);
  url += F("&longitude=");
  url += String(c.lon, 4);
  url += F("&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,precipitation,weather_code,cloud_cover,surface_pressure,wind_speed_10m,wind_direction_10m,wind_gusts_10m");
  url += F("&hourly=temperature_2m,apparent_temperature,relative_humidity_2m,precipitation_probability,precipitation,weather_code,cloud_cover,wind_speed_10m,wind_direction_10m,surface_pressure,uv_index,is_day");
  url += F("&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,uv_index_max,precipitation_sum,precipitation_probability_max,wind_speed_10m_max");
  url += F("&forecast_days=7&forecast_hours=24&timezone=auto&timeformat=unixtime&wind_speed_unit=kmh&temperature_unit=celsius");
  int httpCode = 0;
  String payload;
  Serial.printf("[weather] forecast GET (%u bytes free)\n", (unsigned)ESP.getFreeHeap());
  if (!fetchUrl(url, payload, httpCode, HTTP_TIMEOUT_MS)) {
    Serial.printf("[weather] forecast HTTP error %d\n", httpCode);
    return false;
  }
  Serial.printf("[weather] forecast payload=%u bytes\n", (unsigned)payload.length());

  JsonDocument filter;
  filter["utc_offset_seconds"] = true;
  JsonObject curF = filter["current"].to<JsonObject>();
  for (const char *k : {"temperature_2m", "relative_humidity_2m", "apparent_temperature", "is_day", "precipitation", "weather_code", "cloud_cover", "surface_pressure", "wind_speed_10m", "wind_direction_10m", "wind_gusts_10m"}) curF[k] = true;
  curF["time"] = true;
  JsonObject hrF = filter["hourly"].to<JsonObject>();
  for (const char *k : {"time", "temperature_2m", "apparent_temperature", "relative_humidity_2m", "precipitation_probability", "precipitation", "weather_code", "cloud_cover", "wind_speed_10m", "wind_direction_10m", "surface_pressure", "uv_index", "is_day"}) hrF[k] = true;
  JsonObject dyF = filter["daily"].to<JsonObject>();
  for (const char *k : {"time", "weather_code", "temperature_2m_max", "temperature_2m_min", "sunrise", "sunset", "uv_index_max", "precipitation_sum", "precipitation_probability_max", "wind_speed_10m_max"}) dyF[k] = true;

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
  if (err) {
    Serial.printf("[weather] forecast JSON error: %s\n", err.c_str());
    return false;
  }
  auto num = [](JsonVariant v, float def = 0.0f) -> float { return v.isNull() ? def : v.as<float>(); };
  WeatherData fresh;
  memset(&fresh, 0, sizeof(fresh));
  fresh.magic = WX_MAGIC;
  fresh.version = WX_VERSION;
  fresh.sequence = gAeris.wx.sequence + 1;
  JsonObject cur = doc["current"];
  if (cur.isNull()) {
    Serial.println("[weather] forecast missing current block");
    return false;
  }
  CurrentWeather &cw = fresh.current;
  cw.time = cur["time"] | 0UL;
  cw.temperatureC = num(cur["temperature_2m"]);
  cw.apparentC = num(cur["apparent_temperature"]);
  cw.humidity = (int16_t)lroundf(num(cur["relative_humidity_2m"]));
  cw.precipitationMm = num(cur["precipitation"]);
  cw.weatherCode = (int16_t)lroundf(num(cur["weather_code"]));
  cw.cloudCover = (int16_t)lroundf(num(cur["cloud_cover"]));
  cw.pressureHpa = num(cur["surface_pressure"]);
  cw.windKph = num(cur["wind_speed_10m"]);
  cw.windDir = (int16_t)lroundf(num(cur["wind_direction_10m"]));
  cw.gustKph = num(cur["wind_gusts_10m"]);
  cw.isDay = (int16_t)lroundf(num(cur["is_day"]));

  fresh.hourlyCount = 0;
  JsonObject hr = doc["hourly"];
  if (!hr.isNull() && !hr["time"].isNull()) {
    size_t count = hr["time"].size();
    for (size_t i = 0; i < count && i < 24; i++) {
      HourForecast &h = fresh.hourly[fresh.hourlyCount];
      h.time = hr["time"][i] | 0UL;
      h.temperatureC = num(hr["temperature_2m"][i]);
      h.apparentC = num(hr["apparent_temperature"][i]);
      h.humidity = (int16_t)lroundf(num(hr["relative_humidity_2m"][i]));
      h.precipProbability = (int16_t)lroundf(num(hr["precipitation_probability"][i]));
      h.precipitationMm = num(hr["precipitation"][i]);
      h.weatherCode = (int16_t)lroundf(num(hr["weather_code"][i]));
      h.cloudCover = (int16_t)lroundf(num(hr["cloud_cover"][i]));
      h.windKph = num(hr["wind_speed_10m"][i]);
      h.windDir = (int16_t)lroundf(num(hr["wind_direction_10m"][i]));
      h.pressureHpa = num(hr["surface_pressure"][i]);
      h.uvIndex = num(hr["uv_index"][i]);
      h.isDay = (int16_t)lroundf(num(hr["is_day"][i]));
      fresh.hourlyCount++;
    }
  }
  fresh.dailyCount = 0;
  JsonObject dy = doc["daily"];
  if (!dy.isNull() && !dy["time"].isNull()) {
    size_t count = dy["time"].size();
    for (size_t i = 0; i < count && i < 7; i++) {
      DayForecast &d = fresh.daily[fresh.dailyCount];
      d.date = dy["time"][i] | 0UL;
      d.weatherCode = (int16_t)lroundf(num(dy["weather_code"][i]));
      d.tempMaxC = num(dy["temperature_2m_max"][i]);
      d.tempMinC = num(dy["temperature_2m_min"][i]);
      d.sunrise = dy["sunrise"][i] | 0UL;
      d.sunset = dy["sunset"][i] | 0UL;
      d.uvMax = num(dy["uv_index_max"][i]);
      d.precipSumMm = num(dy["precipitation_sum"][i]);
      d.precipProbability = (int16_t)lroundf(num(dy["precipitation_probability_max"][i]));
      d.windMaxKph = num(dy["wind_speed_10m_max"][i]);
      fresh.dailyCount++;
    }
  }
  if (fresh.dailyCount == 0 || fresh.hourlyCount == 0) {
    Serial.println("[weather] forecast arrays were empty");
    return false;
  }
  fresh.utcOffsetSeconds = doc["utc_offset_seconds"] | 0;
  fresh.fetchedAt = epochNowOr(fresh.current.time);
  gAeris.wx = fresh;
  Serial.printf("[weather] forecast OK: %.1f C, %s, %u hours, %u days, offset=%ld\n", cw.temperatureC, weatherLabel(cw.weatherCode), fresh.hourlyCount, fresh.dailyCount, (long)fresh.utcOffsetSeconds);
  return true;
}

bool WeatherService::fetchAir() {
  const Config &c = gAeris.cfg;
  String url = F("https://air-quality-api.open-meteo.com/v1/air-quality?latitude=");
  url += String(c.lat, 4);
  url += F("&longitude=");
  url += String(c.lon, 4);
  url += F("&current=european_aqi,us_aqi,pm10,pm2_5,carbon_monoxide,nitrogen_dioxide,sulphur_dioxide,ozone&timezone=auto&timeformat=unixtime");
  int httpCode = 0;
  String payload;
  if (!fetchUrl(url, payload, httpCode, 7000)) {
    Serial.printf("[weather] air HTTP error %d\n", httpCode);
    memset(&gAeris.wx.air, 0, sizeof(gAeris.wx.air));
    return false;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err || doc["current"].isNull()) {
    Serial.printf("[weather] air JSON error: %s\n", err ? err.c_str() : "missing current");
    memset(&gAeris.wx.air, 0, sizeof(gAeris.wx.air));
    return false;
  }
  JsonObject cur = doc["current"];
  AirQuality a;
  memset(&a, 0, sizeof(a));
  a.time = cur["time"] | 0UL;
  a.europeanAqi = cur["european_aqi"] | -1.0f;
  a.usAqi = cur["us_aqi"] | -1.0f;
  a.pm10 = cur["pm10"] | 0.0f;
  a.pm25 = cur["pm2_5"] | 0.0f;
  a.carbonMonoxide = cur["carbon_monoxide"] | 0.0f;
  a.nitrogenDioxide = cur["nitrogen_dioxide"] | 0.0f;
  a.sulphurDioxide = cur["sulphur_dioxide"] | 0.0f;
  a.ozone = cur["ozone"] | 0.0f;
  a.valid = (a.europeanAqi >= 0.0f) ? 1 : 0;
  gAeris.wx.air = a;
  Serial.printf("[weather] air OK: EU AQI %.0f, PM2.5 %.1f\n", a.europeanAqi, a.pm25);
  return a.valid != 0;
}

bool WeatherService::refreshAll() {
  gAeris.rt.lastFetchAttemptMs = millis();
  bool ok = fetchForecast();
  if (ok) {
    fetchAir();
    gAeris.wx.fetchedAt = epochNowOr(gAeris.wx.current.time);
    saveCache();
    gAeris.rt.hadFetchError = false;
  } else {
    gAeris.rt.hadFetchError = true;
  }
  Serial.printf("[weather] refresh %s (%u bytes free)\n", ok ? "complete" : "FAILED", (unsigned)ESP.getFreeHeap());
  return ok;
}

bool WeatherService::ipLocate(float &lat, float &lon, char *place, size_t placeN,
                              char *region, size_t regionN, char *tz, size_t tzN) {
  int httpCode = 0;
  String payload;
  if (!fetchUrl(F("https://ipwho.is/"), payload, httpCode, 8000)) {
    Serial.printf("[geo] IP lookup HTTP error %d\n", httpCode);
    return false;
  }
  JsonDocument filter;
  filter["success"] = true;
  filter["city"] = true;
  filter["region"] = true;
  filter["country"] = true;
  filter["country_code"] = true;
  filter["latitude"] = true;
  filter["longitude"] = true;
  filter["timezone"]["id"] = true;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
  if (err || !(doc["success"] | false)) {
    Serial.printf("[geo] IP lookup failed: %s\n", err ? err.c_str() : "service refused");
    return false;
  }
  lat = doc["latitude"] | FALLBACK_LAT;
  lon = doc["longitude"] | FALLBACK_LON;
  if (!isfinite(lat) || !isfinite(lon) || lat < -90 || lat > 90 || lon < -180 || lon > 180) return false;
  const char *city = doc["city"] | "";
  const char *reg = doc["region"] | "";
  const char *country = doc["country"] | "";
  if (city[0] == 0) city = reg[0] ? reg : country;
  copyText(place, placeN, city);
  copyText(region, regionN, country);
  copyText(tz, tzN, doc["timezone"]["id"] | "UTC");
  Serial.printf("[geo] IP location: %s, %s (%.3f, %.3f) tz=%s\n", place, region, lat, lon, tz);
  return true;
}

bool WeatherService::geocodeCity(const char *name, const char *countryCode, float &lat, float &lon,
                                 char *place, size_t placeN, char *region, size_t regionN, char *tz, size_t tzN) {
  String url = F("https://geocoding-api.open-meteo.com/v1/search?name=");
  url += urlEncode(name);
  url += F("&count=5&language=en&format=json");
  if (countryCode && strlen(countryCode) == 2) {
    url += F("&countryCode=");
    url += countryCode;
  }
  int httpCode = 0;
  String payload;
  if (!fetchUrl(url, payload, httpCode, 8000)) {
    Serial.printf("[geo] geocoder HTTP error %d\n", httpCode);
    return false;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    Serial.printf("[geo] geocoder JSON error: %s\n", err.c_str());
    return false;
  }
  JsonArray results = doc["results"].as<JsonArray>();
  if (results.isNull() || results.size() == 0) return false;
  JsonObject chosen = results[0];
  for (JsonObject r : results) {
    const char *cc = r["country_code"] | "";
    if (!countryCode || strlen(countryCode) != 2 || strcasecmp(cc, countryCode) == 0) {
      chosen = r;
      break;
    }
  }
  lat = chosen["latitude"] | FALLBACK_LAT;
  lon = chosen["longitude"] | FALLBACK_LON;
  if (!isfinite(lat) || !isfinite(lon)) return false;
  copyText(place, placeN, chosen["name"] | name);
  const char *country = chosen["country"] | "";
  if (country[0] == 0) country = chosen["country_code"] | "";
  copyText(region, regionN, country);
  copyText(tz, tzN, chosen["timezone"] | "UTC");
  Serial.printf("[geo] geocoded '%s' -> %s, %s (%.3f, %.3f) tz=%s\n", name, place, region, lat, lon, tz);
  return true;
}

bool WeatherService::resolveLocation() {
  Config &c = gAeris.cfg;
  float lat = FALLBACK_LAT, lon = FALLBACK_LON;
  char place[48], region[40], tz[48];
  copyText(place, sizeof(place), FALLBACK_CITY);
  copyText(region, sizeof(region), FALLBACK_COUNTRY);
  copyText(tz, sizeof(tz), "UTC");
  bool ok = false;
  if (c.autoLocation) {
    ok = ipLocate(lat, lon, place, sizeof(place), region, sizeof(region), tz, sizeof(tz));
    if (!ok) {
      gAeris.rt.noticeUntil = millis() + 10000;
      snprintf(gAeris.rt.notice, sizeof(gAeris.rt.notice), "Network location unavailable; using fallback");
    }
  } else if (c.requestedCity[0]) {
    ok = geocodeCity(c.requestedCity, c.requestedCountry, lat, lon, place, sizeof(place), region, sizeof(region), tz, sizeof(tz));
    if (!ok) {
      // A typo should not leave the station without weather. Try IP, then fallback.
      ok = ipLocate(lat, lon, place, sizeof(place), region, sizeof(region), tz, sizeof(tz));
      gAeris.rt.noticeUntil = millis() + 12000;
      snprintf(gAeris.rt.notice, sizeof(gAeris.rt.notice), "City not found - using network location");
    }
  }
  c.lat = lat;
  c.lon = lon;
  copyText(c.place, sizeof(c.place), place);
  copyText(c.region, sizeof(c.region), region);
  copyText(c.timezone, sizeof(c.timezone), tz);
  c.locationDirty = 0;
  saveConfig();
  Serial.printf("[geo] resolved location: %s, %s (%.4f, %.4f)\n", c.place, c.region, c.lat, c.lon);
  return ok;
}
