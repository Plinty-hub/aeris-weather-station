#include "models.h"
#include <math.h>
#include <stdio.h>
#include <time.h>

WeatherKind weatherKindFromCode(int code) {
  if (code == 0) return WK_CLEAR;
  if (code == 1 || code == 2) return WK_PARTLY;
  if (code == 3) return WK_CLOUDY;
  if (code == 45 || code == 48) return WK_FOG;
  if (code >= 51 && code <= 55) return WK_DRIZZLE;
  if (code >= 56 && code <= 57) return WK_SLEET;
  if (code >= 61 && code <= 65) return WK_RAIN;
  if (code == 66 || code == 67) return WK_SLEET;
  if (code == 71 || code == 73 || code == 75 || code == 77) return WK_SNOW;
  if (code == 80 || code == 81 || code == 82) return WK_RAIN;
  if (code == 85 || code == 86) return WK_SNOW;
  if (code >= 95) return WK_THUNDER;
  return WK_CLOUDY;
}

const char* weatherLabel(int code) {
  switch (code) {
    case 0:  return "Clear sky";
    case 1:  return "Mainly clear";
    case 2:  return "Partly cloudy";
    case 3:  return "Overcast";
    case 45: return "Fog";
    case 48: return "Rime fog";
    case 51: return "Light drizzle";
    case 53: return "Drizzle";
    case 55: return "Dense drizzle";
    case 56: return "Freezing drizzle";
    case 57: return "Icy drizzle";
    case 61: return "Light rain";
    case 63: return "Rain";
    case 65: return "Heavy rain";
    case 66: return "Freezing rain";
    case 67: return "Icy rain";
    case 71: return "Light snow";
    case 73: return "Snow";
    case 75: return "Heavy snow";
    case 77: return "Snow grains";
    case 80: return "Light showers";
    case 81: return "Rain showers";
    case 82: return "Heavy showers";
    case 85: return "Snow showers";
    case 86: return "Heavy snow showers";
    case 95: return "Thunderstorm";
    case 96: return "Storm with hail";
    case 99: return "Severe hailstorm";
    default: return "Unsettled";
  }
}

const char* windCompass(int d) {
  static const char* dirs[] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                               "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
  if (d < 0) d = 0;
  int i = ((d % 360) + 360) % 360;
  return dirs[(i + 11) / 22 % 16];
}

const char* aqiBand(float aqi) {
  if (aqi <= 20) return "GOOD";
  if (aqi <= 40) return "FAIR";
  if (aqi <= 60) return "MODERATE";
  if (aqi <= 80) return "POOR";
  if (aqi <= 100) return "VERY POOR";
  return "EXTREME";
}

uint16_t aqiColor(float aqi) {
  // RGB565 values for the six European AQI bands.
  if (aqi <= 20) return 0x5F14;   // mint #5DE2A5
  if (aqi <= 40) return 0xCF0B;   // citron #C8E05A
  if (aqi <= 60) return 0xFE4A;   // amber #FFC857
  if (aqi <= 80) return 0xFC4B;   // coral #FF8A5B
  if (aqi <= 100) return 0xF354;  // pink #F06AA6
  return 0xFA6D;                  // crimson #FF4D6D
}

float toDisplayTemp(float c, bool metric) { return metric ? c : c * 9.0f / 5.0f + 32.0f; }
float toDisplayWind(float kph, bool metric) { return metric ? kph : kph * 0.621371f; }
const char* tempUnit(bool metric) { return metric ? "C" : "F"; }
const char* windUnit(bool metric) { return metric ? "km/h" : "mph"; }

void formatTemp(char* out, size_t n, float celsius, bool metric, bool withUnit) {
  int v = (int)lroundf(toDisplayTemp(celsius, metric));
  if (withUnit) snprintf(out, n, "%d\xC2\xB0%c", v, metric ? 'C' : 'F');
  else snprintf(out, n, "%d\xC2\xB0", v);
}

void formatWind(char* out, size_t n, float kph, bool metric) {
  snprintf(out, n, "%d %s", (int)lroundf(toDisplayWind(kph, metric)), windUnit(metric));
}

void formatPressure(char* out, size_t n, float hpa, bool metric) {
  if (metric) snprintf(out, n, "%d hPa", (int)lroundf(hpa));
  else snprintf(out, n, "%.2f inHg", hpa * 0.029529983f);
}

void formatPrecip(char* out, size_t n, float mm, bool metric) {
  if (metric) {
    if (mm < 9.95f) snprintf(out, n, "%.1f mm", mm);
    else snprintf(out, n, "%.0f mm", mm);
  } else {
    float inches = mm / 25.4f;
    if (inches < 9.95f) snprintf(out, n, "%.2f in", inches);
    else snprintf(out, n, "%.0f in", inches);
  }
}

void formatClock(uint32_t utc, int32_t offsetSeconds, bool use24h, char* out, size_t n) {
  time_t local = (time_t)((int64_t)utc + offsetSeconds);
  struct tm t;
  gmtime_r(&local, &t);
  if (use24h) snprintf(out, n, "%02d:%02d", t.tm_hour, t.tm_min);
  else {
    int h = t.tm_hour % 12;
    if (h == 0) h = 12;
    snprintf(out, n, "%d:%02d %s", h, t.tm_min, t.tm_hour >= 12 ? "PM" : "AM");
  }
}

void formatShortTime(uint32_t utc, int32_t offsetSeconds, bool use24h, char* out, size_t n) {
  time_t local = (time_t)((int64_t)utc + offsetSeconds);
  struct tm t;
  gmtime_r(&local, &t);
  if (use24h) snprintf(out, n, "%02d:%02d", t.tm_hour, t.tm_min);
  else {
    int h = t.tm_hour % 12;
    if (h == 0) h = 12;
    snprintf(out, n, "%d %s", h, t.tm_hour >= 12 ? "PM" : "AM");
  }
}

void formatDayLabel(uint32_t shiftedEpoch, bool today, char* out, size_t n) {
  if (today) {
    snprintf(out, n, "Today");
    return;
  }
  static const char* wd[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  time_t local = (time_t)shiftedEpoch;
  struct tm t;
  gmtime_r(&local, &t);
  snprintf(out, n, "%s", wd[t.tm_wday % 7]);
}

void formatShortDate(uint32_t shiftedEpoch, char* out, size_t n) {
  static const char* wd[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  static const char* mo[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                             "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  time_t local = (time_t)shiftedEpoch;
  struct tm t;
  gmtime_r(&local, &t);
  snprintf(out, n, "%s %02d %s", wd[t.tm_wday % 7], t.tm_mday, mo[t.tm_mon % 12]);
}

void formatUpdatedAge(uint32_t nowUtc, uint32_t fetchedAt, char* out, size_t n) {
  if (fetchedAt == 0 || nowUtc < fetchedAt) {
    snprintf(out, n, "Updated recently");
    return;
  }
  uint32_t age = nowUtc - fetchedAt;
  if (age < 60) snprintf(out, n, "Updated just now");
  else if (age < 3600) snprintf(out, n, "Updated %lu min ago", (unsigned long)(age / 60));
  else if (age < 86400) snprintf(out, n, "Updated %lu hr ago", (unsigned long)(age / 3600));
  else snprintf(out, n, "Updated %lu days ago", (unsigned long)(age / 86400));
}
