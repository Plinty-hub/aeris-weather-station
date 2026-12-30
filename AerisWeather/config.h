#pragma once
#include <Arduino.h>

// ───────────────────────────── AERIS identity ─────────────────────────────
#define AERIS_VERSION       "1.1.0"
#define AERIS_NAME          "AERIS"
#define SCREEN_W            320
#define SCREEN_H            240
#define TFT_ROTATION        1
#define REFRESH_INTERVAL_MS (10UL * 60UL * 1000UL)
#define WIFI_CONNECT_MS     15000UL
#define WIFI_RETRY_MS       30000UL
#define HTTP_TIMEOUT_MS     9000

// ───────────────────── Sunton ESP32-2432S028 / CYD wiring ─────────────────
// Display: TFT_eSPI User_Setup.h uses ILI9341_2_DRIVER, 240x320, VSPI:
//   MISO 12, MOSI 13, SCLK 14, CS 15, DC 2, RST -1, BL 21, SPI 55 MHz.
// XPT2046 touch has its own dedicated bus on this board family:
#define TOUCH_SCLK          25
#define TOUCH_MISO          39
#define TOUCH_MOSI          32
#define TOUCH_CS            33
#define TOUCH_IRQ           36
#define TOUCH_SPI_HZ        2000000
#define TOUCH_Z_THRESHOLD   320

// ──────────────────────────────── Portal ──────────────────────────────────
#define PORTAL_PASSWORD     "aeris-setup"
#define PORTAL_IP           "192.168.4.1"

// ───────────────────────── Defaults / safety net ──────────────────────────
// Used only if IP-based locating is unavailable when "Use my network location"
// is selected. A city chosen in the setup portal always takes precedence.
#define FALLBACK_LAT        53.3498f
#define FALLBACK_LON        -6.2603f
#define FALLBACK_CITY       "Dublin"
#define FALLBACK_COUNTRY    "IE"

#define CFG_MAGIC           0x41455253UL   // "AERS"
#define CFG_VERSION         4
#define WX_MAGIC            0x57454154UL   // "WEAT"
#define WX_VERSION          2

#define PREF_NS             "aeris"
#define PREF_CFG            "cfg"
#define PREF_CACHE          "cache"

// ───────────────────────── Backlight schedule ─────────────────────────────
// TFT_BL is GPIO 21 on this board. Core 3.x LEDC API: attach the pin once,
// then write an 8-bit duty directly (0..255).
#define BACKLIGHT_GPIO      21
#define BACKLIGHT_FREQ_HZ   5000
#define BACKLIGHT_PWM_MAX   255
#define BACKLIGHT_EVENING   100   // ~40% at 21:00-22:59 and 07:00-07:59
#define NIGHT_PCT_MIN       10
#define NIGHT_PCT_MAX       60
#define NIGHT_PCT_DEFAULT   25
#define NIGHT_PWM_MIN       15
#define NIGHT_PWM_MAX       155
