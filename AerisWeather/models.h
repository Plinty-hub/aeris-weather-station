#pragma once
#include <Arduino.h>

enum WeatherKind : uint8_t {
  WK_CLEAR = 0,
  WK_PARTLY,
  WK_CLOUDY,
  WK_FOG,
  WK_DRIZZLE,
  WK_RAIN,
  WK_SLEET,
  WK_SNOW,
  WK_THUNDER
};

struct CurrentWeather {
  uint32_t time;
  float temperatureC;
  float apparentC;
  float precipitationMm;
  float windKph;
  float gustKph;
  float pressureHpa;
  int16_t humidity;
  int16_t weatherCode;
  int16_t cloudCover;
  int16_t windDir;
  int16_t isDay;
};

struct HourForecast {
  uint32_t time;              // UTC unix time
  float temperatureC;
  float apparentC;
  float windKph;
  float precipitationMm;
  float pressureHpa;
  float uvIndex;
  int16_t weatherCode;
  int16_t humidity;
  int16_t precipProbability;
  int16_t windDir;
  int16_t cloudCover;
  int16_t isDay;
};

struct DayForecast {
  uint32_t date;              // local-midnight timestamp carrying the API timezone offset
  uint32_t sunrise;           // UTC unix time
  uint32_t sunset;            // UTC unix time
  float tempMaxC;
  float tempMinC;
  float uvMax;
  float precipSumMm;
  float windMaxKph;
  int16_t weatherCode;
  int16_t precipProbability;
};

struct AirQuality {
  uint32_t time;
  float europeanAqi;
  float usAqi;
  float pm10;
  float pm25;
  float carbonMonoxide;
  float nitrogenDioxide;
  float sulphurDioxide;
  float ozone;
  uint8_t valid;
};

struct WeatherData {
  uint32_t magic;
  uint16_t version;
  uint16_t reserved;
  CurrentWeather current;
  HourForecast hourly[24];
  uint8_t hourlyCount;
  uint8_t reserved2;
  DayForecast daily[7];
  uint8_t dailyCount;
  uint8_t reserved3;
  AirQuality air;
  uint32_t fetchedAt;         // UTC epoch at the last successful forecast fetch
  int32_t utcOffsetSeconds;   // supplied by Open-Meteo with timezone=auto
  uint32_t sequence;
};

struct Config {
  uint32_t magic;
  uint16_t version;
  uint8_t metric;             // 1: °C & km/h, 0: °F & mph
  uint8_t use24h;             // 1: 24-hour clock
  uint8_t brightness;         // legacy v3 manual brightness (migrated to schedule)
  uint8_t autoLocation;       // 1: locate by public IP, 0: use requested city
  uint8_t locationDirty;      // resolve the city / IP location on next connect
  uint8_t reserved;
  uint8_t nightBrightness;    // 10..60 (%) used during 23:00-06:59
  uint8_t autoDimEnabled;     // 1: schedule active, 0: stay at daytime PWM
  char ssid[33];
  char password[65];
  char requestedCity[48];
  char requestedCountry[8];
  char place[48];             // UTF-8 display name returned by the geocoder
  char region[40];            // country / region, UTF-8
  char timezone[48];          // IANA label, informational
  float lat;
  float lon;
  uint32_t savedAt;
};

struct RuntimeState {
  bool wifiConnected;
  bool portalActive;
  bool loading;
  bool calibrating;
  bool demoMode;
  bool timeSynced;
  bool hadFetchError;
  bool ntpStarted;
  bool cacheDirty;
  char notice[72];
  uint32_t noticeUntil;
  uint32_t lastFetchAttemptMs;
  uint32_t lastRenderMs;
  uint32_t lastAnimMs;
  uint32_t animTick;
  uint8_t selectedHour;
};

WeatherKind weatherKindFromCode(int code);
const char* weatherLabel(int code);
const char* windCompass(int degrees);
const char* aqiBand(float europeanAqi);
uint16_t aqiColor(float europeanAqi);

float toDisplayTemp(float celsius, bool metric);
float toDisplayWind(float kph, bool metric);
const char* tempUnit(bool metric);
const char* windUnit(bool metric);
void formatTemp(char* out, size_t n, float celsius, bool metric, bool withUnit = false);
void formatWind(char* out, size_t n, float kph, bool metric);
void formatPressure(char* out, size_t n, float hpa, bool metric);
void formatPrecip(char* out, size_t n, float mm, bool metric);
void formatClock(uint32_t utc, int32_t offsetSeconds, bool use24h, char* out, size_t n);
void formatShortTime(uint32_t utc, int32_t offsetSeconds, bool use24h, char* out, size_t n);
void formatDayLabel(uint32_t shiftedEpoch, bool today, char* out, size_t n);
void formatShortDate(uint32_t shiftedEpoch, char* out, size_t n);
void formatUpdatedAge(uint32_t nowUtc, uint32_t fetchedAt, char* out, size_t n);
