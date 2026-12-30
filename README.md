# AERIS — a tactile ESP32 weather station

A polished, touch-driven weather dashboard for the classic **ESP32‑2432S028 / “CYD”** family: a 2.8‑inch 240×320 TFT, XPT2046 resistive touch, 4 MB flash, no PSRAM, no API key, no cloud account.

![AERIS screens rendered on the actual ESP32](docs/gallery.png)

Every app screen in that gallery is composed from pixels read back from the ESP32's own ILI9341 GRAM — not a desktop mock-up. The full-size captures are in [docs/screenshots](docs/screenshots).

## v1.1.0 — scheduled backlight dimming + Night Brightness

The backlight on **GPIO 21** is now driven by an automatic, persisted schedule using the existing NTP-synchronised clock and the ESP32 Arduino core 3.x LEDC API.

| Local time | Schedule | Hardware PWM |
|---|---|---:|
| 08:00–20:59 | Daytime | **255** (100%) |
| 21:00–22:59 and 07:00–07:59 | Evening / morning transition | **100** (~40%) |
| 23:00–06:59 | Night — user **Night Brightness** slider | **15–155** |
| Any time, **Auto-Dim OFF** | Stay at daytime brightness | **255** |

- `UI::setBacklightPwm()` calls `ledcAttach(21, 5000, 8)` once and `ledcWrite(21, value)` for every update. No legacy `ledcSetup()`/`ledcAttachPin()` or manual `digitalWrite(21, …)` remains in AERIS application code. TFT_eSPI's init briefly drives the pin high for full illumination; LEDC is attached immediately afterwards and takes ownership for all subsequent brightness control.
- The schedule is checked once per minute in `loop()` and immediately on boot after NTP sync. Checks are pure integer/time arithmetic and never block animations or touch.
- **Night Brightness** is adjustable from **10% to 60%** in 1% steps and maps linearly to **15–155 PWM**: 10%→15, 25%→57, 40%→99, 60%→155. The floor of 15 keeps the screen readable and recoverable; it can never be driven black.
- **Settings** now has a touch-friendly rounded lighting card with an **Auto-Dim** pill switch (the whole row is tappable) and a horizontal **Night Brightness** slider with a live percentage readout. Only the 300×60 lighting card is repainted while dragging, not the whole screen.
- Dragging during an active night period writes each new PWM value immediately as a live preview. During daytime, evening or with Auto-Dim off the slider still updates and saves its value without disturbing the current brightness.
- **Persistence:** `nightBrightness` and `autoDimEnabled` are saved in the same `Preferences` config blob as the other station settings. The config migrates v3→v4 in place without losing Wi‑Fi credentials, city or calibration. Defaults: Auto-Dim **ON**, Night Brightness **25%**.
- The built-in web portal now shows the same **Night brightness** slider (10–60%) and **Auto-dim on schedule** checkbox.

Real hardware captures of the control at both slider limits, default, and with Auto-Dim off:

![Night Brightness slider and Auto-Dim toggle states captured from the ESP32](docs/screenshots/backlight-states.png)

## v1.0.2 — air quality gauge readability

On the Air page, the 60 px hero numeral style was too wide for the 76 px interior of the circular gauge. A real reading of **32** came right up to the arc on both sides.

Fixed in **v1.0.2**:

- Added a dedicated 40 px Outfit numeral face for the AQI gauge. Two-digit readings are now about 44 px wide, leaving roughly 16 px of breathing room on each side, and the number is optically centred inside the ring.
- Readings of **100 or more** automatically step down to the existing compact title face, so even three-digit pollution episodes stay clear of the arc.
- Reclaimed flash space by removing the unused `.` and `/` glyphs from the hero numeral fonts. The build still fits the stock default app partition with no settings changes required.

The actual hardware framebuffer for the reported **32** reading, plus boundary cases stepped on the device:

![Air quality gauge values including the reported 32, verified on hardware](docs/screenshots/air-aqi-cases.png)

The complete Air page:

![AERIS Air page with the new centred AQI readout](docs/screenshots/air.png)

## v1.0.1 — weather orb fix

The first live build animated the weather orb by erasing and redrawing primitives directly on the LCD. A phone camera caught the mid-redraw states: the overcast clouds looked like a white blob, then momentarily lost half their pixels or flashed. The overcast artwork also layered two similar bright clouds so tightly that they read as one irregular shape at 44 px.

Fixed in **v1.0.1**:

- **Buffered animation.** The hero orb now renders into a 45×45 in-RAM canvas, then copies a finished frame into the circle. The canvas only adds ~4 KB of static RAM; it is a purpose-built lightweight buffer rather than TFT_eSprite, so the build stays inside the default flash partition.
- **Clearer overcast icon.** The small cool-blue rear cloud is now separated from the larger white foreground cloud, making the two layers readable at a glance. Other weather kinds were reviewed and re-captured on the hardware through the same buffered path.
- **Smoother cloud float.** Cloud parallax now uses a slower, wider sine wave; rain, snow and lightning follow their parent cloud so layers stay attached.

The frames below were stepped on the physical station with animation paused between steps and read back from its display memory. Every frame is complete; the tiny left/right float is the intended animation.

![Corrected overcast orb animation, actual hardware frames](docs/screenshots/overcast-animation-frames.png)

The real overcast screen:

![Corrected overcast screen from hardware](docs/screenshots/overcast-fixed.png)

## What you get

| | |
|---|---|
| **Today** | Huge adaptive temperature, condition illustration, feels-like, today's high/low, humidity, wind and rain chance. The hero panel changes palette with the weather and day/night. Its weather orb is animated. |
| **Hourly** | A 24-hour temperature curve with a soft area fill, rain-probability bars, and touch/drag scrubbing. The detail strip follows your finger and shows the selected hour's condition, humidity, wind and rain chance. |
| **7 Days** | Seven-day highs/lows, icons, rain chance and a colour-coded range bar for every day, normalised across the week. Today is highlighted. |
| **Air** | European AQI gauge with band colour, plus PM2.5, PM10, ozone and NO₂ readings with scale bars. |
| **Settings** | Toggle °C/km/h ↔ °F/mph and 24-hour ↔ 12-hour, switch **Auto-Dim** on/off, drag **Night Brightness**, refresh immediately, reopen Wi‑Fi/city setup, or run touch calibration. |
| **First-run setup** | A self-hosted captive portal: join the station's temporary Wi‑Fi on a phone, enter your home network and optionally a city, choose units, clock, night brightness and Auto-Dim, save. It restarts into the dashboard. |
| **Resilience** | Forecast/air data are cached in NVS. A Wi‑Fi or API outage keeps the last forecast on screen with an `OFFLINE`/`CACHED` badge. Wi‑Fi is retried automatically; refresh runs every 10 minutes when online. |

### Built-in polish

- Five small, anti-aliased fonts generated from open-licensed **Outfit** and **Manrope**, with three adaptive sizes for the hero temperature.
- Twelve weather-aware palettes and animated vector illustrations: clear day/night, partly cloudy, overcast, fog, drizzle, rain, freezing rain, snow, thunderstorm.
- Ordered dithering on the dark page gradient to eliminate RGB565 banding.
- Scheduled backlight uses 8-bit LEDC PWM on GPIO 21; night brightness and Auto-Dim survive reboots and power loss.
- Every control is sized for fingers on a 320×240 resistive panel.
- No image assets or font filesystems on the SD card; everything lives in flash.

## Hardware this was built and verified on

Probed from the board attached on **COM3** (USB‑serial CH340):

| | |
|---|---|
| SoC | Original ESP32, **ESP32‑D0WD‑V3**, dual core, 240 MHz, rev 301 |
| Flash | 4 MB (`c4 6016`, QIO) |
| Display | 240×320 TFT on VSPI — **TFT_MISO 12, MOSI 13, SCLK 14, CS 15, DC 2, RST ‑1, BL 21** |
| Display driver | Read ID `0x41009341`; fits the ILI9341-class driver already selected in the user's TFT_eSPI config (`ILI9341_2_DRIVER`, 55 MHz write / 20 MHz read) |
| Touch | **XPT2046** resistive controller on its **own HSPI bus**: CLK 25, MISO 39, MOSI 32, CS 33, IRQ 36 |
| Board family | ESP32‑2432S028 / CYD pinout (the touch bus being separate from the display bus is the giveaway) |

TFT_eSPI's built-in touch code assumes touch shares the display SPI bus. The ready-made `TOUCH_CS 33` in [TFT_eSPI's User_Setup.h](hardware/TFT_eSPI_User_Setup.h) is therefore **not** used for input. AERIS includes its own small driver in [touch_xpt.cpp](AerisWeather/touch_xpt.cpp) that talks to the XPT2046 over the correct dedicated pins. Leave the installed TFT_eSPI `User_Setup.h` as-is. (The installed copy on this PC already matches [hardware/TFT_eSPI_User_Setup.h](hardware/TFT_eSPI_User_Setup.h).)

If your board looks identical but has an ST7789 or another panel fitted, check the panel ID/marking; that variant is not covered by this pin/config build.

## It is already on the board — what to do now

The connected board is running the production build and is waiting in **SETUP MODE**.

1. On a phone or laptop, join the Wi‑Fi network shown on the station screen. On this unit it is **`Aeris-Setup-BBB8`**, password **`aeris-setup`**. (The four-character suffix is derived from that board's MAC, so another AERIS will show a different one.)
2. The “Sign in to network” page normally opens by itself. If it does not, browse to **`http://192.168.4.1/`**.
3. Enter your home Wi‑Fi name and password. AERIS only supports **2.4 GHz Wi‑Fi**.
4. Leave **Use my network location** ticked to approximate your city from your internet connection, or untick it and enter a city plus optional two-letter country code (e.g. `Dublin`, `IE`).
5. Pick units, clock format, Auto-Dim and Night Brightness, then tap **Connect & wake the station**.
6. The board restarts, resolves the location, syncs the time, fetches Open‑Meteo forecast + air quality, and shows the dashboard. First load normally takes roughly 10–25 seconds. If the Wi‑Fi password was wrong it comes back to setup mode so you can retry.

If you change network later: **Settings → Wi‑Fi & city**. It brings up the same access point and form. No credentials have been preloaded or extracted from the computer.

When connected, the same setup page is also served at `http://<station-ip>/` on your LAN; the IP is printed in the serial log at 115200 baud. Saving there reboots the station.

## Touchscreen map

- **Bottom bar:** Today · Hourly · 7 Days · Air · Settings.
- **Today:** tap the weather orb at the top-right of the hero card to refresh immediately.
- **Hourly:** tap or drag left/right across the chart to select an hour and update the detail strip.
- **Settings:** **Auto-Dim** switches the schedule on/off. Drag the **Night Brightness** slider horizontally between 10% and 60%; the percentage updates live and at night the physical backlight previews it immediately. During the day the schedule stays at 100%. `Refresh` returns to Today and refetches. `Wi‑Fi & city` opens setup. `Calibrate` launches the four-point affine touch wizard.
- **Touch calibration:** tap Settings → Calibrate touch, then press and hold each cross centre for a moment. The station fits a least-squares affine transform from four captures, verifies the fit residual, and saves it to NVS. A published sample calibration is compiled in as a usable default; the earlier live run on this board detected presses and successfully navigated to Settings using it. Run calibration if taps feel offset for your individual panel.

## Rebuilding in Arduino IDE

1. Open [AerisWeather/AerisWeather.ino](AerisWeather/AerisWeather.ino) in Arduino IDE. A copy of the sketch folder is also in your sketchbook at `C:\Users\plint\Documents\Arduino\AerisWeather`.
2. Required libraries / core:
   - **esp32 by Espressif** — built successfully with **3.3.12**
   - **TFT_eSPI by Bodmer** — **2.5.43**
   - **ArduinoJson by Benoît Blanchon** — **7.4.3**
3. Board settings used for the checked build: **ESP32 Dev Module**, 240 MHz CPU, 80 MHz flash, QIO, 4 MB, default partition scheme, PSRAM disabled, upload 921600, port COM3. The standard library config already present on this PC works with no edits.
4. Board configuration lives in the TFT_eSPI library's [User_Setup.h](hardware/TFT_eSPI_User_Setup.h), not in this sketch. A fresh TFT_eSPI install needs those defines. The display must stay on the default VSPI port; do not add `USE_HSPI_PORT` for the display. No `XPT2046_Touchscreen` library is required.
5. Click **Upload**. With core 3.3.12 the checked v1.1.0 build occupied **1,306,655 bytes (99%)** of the default app partition and **55,956 bytes** of static RAM. The margin is intentionally small; if you add large features, choose a larger app partition (e.g. Huge App) in Arduino IDE.

Command-line equivalent on this PC:

```powershell
.\tools\build_and_flash.ps1 -Port COM3 -Upload
```

### Project layout

```
AerisWeather/                  Arduino sketch (open the .ino inside)
  AerisWeather.ino             boot, state machine, touch/calibration, serial diagnostics
  config.h                     pins, timings, fallback location, firmware identity
  models.h / models.cpp        weather structs, WMO labels, units, time/date formatting
  touch_xpt.h / touch_xpt.cpp  XPT2046 driver on dedicated HSPI + affine calibration
  weather_service.h/.cpp       Wi-Fi, captive portal/web server, geolocation, Open-Meteo, NVS cache
  portal_html.h                self-contained responsive setup web app
  ui.h / ui.cpp                theme system, vector icons, typography, all five screens and onboarding
  fonts/                       compact generated TFT_eSPI VLW arrays
  demo_data.h                  optional fixture used only by verification builds
hardware/                      copy of the known-good TFT_eSPI User_Setup.h
tools/                         font generator, fixture generator, framebuffer capture, build script
assets/fonts-src/              Outfit + Manrope variable TTFs and their OFL licences
docs/screenshots/              actual ESP32 framebuffer captures, 2× nearest neighbour for visibility
docs/gallery.png               composite preview used above
release/                       binary and ready-to-copy source bundle
```

## Data sources and privacy

- **Forecast:** [Open-Meteo Forecast API](https://open-meteo.com/en/docs) — current, 24 hourly slots, 7 daily slots, timezone-aware unix timestamps. No API key.
- **Air quality:** [Open-Meteo Air Quality API](https://open-meteo.com/en/docs/air-quality-api) — European AQI, US AQI, PM2.5/PM10/CO/NO₂/SO₂/O₃. The screen displays the European AQI. No API key.
- **Approximate location:** [ipwho.is](https://ipwho.is/) when “Use my network location” is ticked. Your public IP is sent to that service; nothing else about you is. If it is unavailable the firmware falls back to the compiled fallback (Dublin, IE) so the station can still show weather.
- **Typed city:** [Open-Meteo Geocoding API](https://open-meteo.com/en/docs/geocoding-api) resolves the city name, optionally filtered by the two-letter country code.
- **Wi‑Fi password / config / cache:** stored only in the ESP32's NVS flash. The setup access point is WPA2 protected and exists only while the gesture is in setup mode. No telemetry, accounts, analytics or external assets are contacted.
- **TLS:** HTTPS requests use `WiFiClientSecure::setInsecure()` because no API key or sensitive payload is involved and it avoids embedding expiring root certificates. This does not authenticate the server against a determined network attacker. If that matters on your network, replace it with a pinned CA for `api.open-meteo.com`, `air-quality-api.open-meteo.com`, `geocoding-api.open-meteo.com` and `ipwho.is`.

### Offline behaviour

After a successful fetch the whole parsed forecast (~1.5 KB) is stored as a versioned blob in NVS. On a later boot without Wi‑Fi the watchdog keeps the cached dashboard visible and marks it `OFFLINE`; it retries every 30 s. If the internet is up but a forecast call fails, it retries every minute and marks the data `CACHED`. If boot finds no cache and no connection, it opens setup mode automatically. The station never shows invented numbers except in the separate, non-production `AERIS_DEMO_BUILD` verification mode used to capture UI screenshots.

## Verification performed

- Probed the real board over serial: chip ID/revision, 4 MB flash, TFT ID, and touch controller bus.
- Uploaded a diagnostic, then the demo build, then the production build. Hash verification passed on every upload; the final production firmware starts, initialises the LCD/TFT fonts/touch/backlight, and enters the first-run portal (`softAP=Aeris-Setup-BBB8 ok=1 dns=1 ip=192.168.4.1`).
- **Live end-to-end run:** the on-device setup form was submitted from a client, saved the settings, rebooted the station, joined the supplied 2.4 GHz network, geocoded the typed city, and fetched a real forecast from Open-Meteo — `Overcast, 10.3 C, 24 hours, 7 days` — followed by air quality (`EU AQI 29, PM2.5 5.2`). The cached snapshot survived the next reset; the refetch completed cleanly with ~216 KB free heap. `GET http://<station-ip>/api/status` returned `hasForecast:true`, and the station-served setup page returned HTTP 200.
- Captured and inspected **real framebuffer readbacks** from the ESP32 for Today, Hourly, 7 Days, Air, Settings, boot, loading, empty/error, and setup screens. Fixed real rendering defects found this way: rounded-corner math, clipped labels, overlapping chart title/hint and pollutant headings, overlapping brightness buttons, and background gradient banding.
- Exercised all 12 weather palettes and every icon path on the hardware in a verification build (see `artifacts/hardware/variants/` in this workspace if you want the raw matrix).
- After the user's phone video exposed the orb tearing, captured the stepped animation frames from the ESP32 again (ticks 0–30 individually, then 8, 16 … 56). The white foreground cloud stayed a constant 397 pixels in every captured frame and the rear layer changed only by its intended slide — no blank, half-drawn or flashing frames. Then built, uploaded and confirmed **v1.0.1** live with a real `Overcast, 10.3 C` forecast and ~211 KB free heap.
- After the user's photo showed AQI **32** crowding the Air gauge, rendered and captured the reported value plus **99, 100, 153, 7** and the unavailable `--` state on the real display. Then built, uploaded and confirmed **v1.0.2** live; the Open-Meteo response on the station reported `EU AQI 32` for real, with the new face active.
- v1.1.0 backlight tests on hardware: verified the complete local-time boundary sweep (08, 20 → 255; 21, 22, 07 → 100; 23, 00, 06 → night), all night slider stops (10% → PWM 15, 25% → 57, 40% → 99, 60% → 155), and Auto-Dim OFF → PWM 255. A simulated six-step finger drag produced six intermediate night PWM updates and repainted the lighting card in **94 ms total (~16 ms per redraw)**. Persistence was checked across two ESP32 resets. The production v1.1.0 station came up on NTP-synced local time, logged `DAY -> PWM 255`, fetched live weather, and reported `autoDim:true, nightBrightness:25` from `/api/status`.
- Real touch input was detected on the XPT2046 HSPI bus and navigated from Air to Settings on the actual board. The default calibration mapping lined up with those taps. The four-point calibration workflow itself was compiled and reviewed but not physically completed during this session (it needs four deliberate holds).
- **Still not physically exercised:** the four-hold touch-calibration wizard and measured luminance at each PWM level. Schedule logic, PWM writes, persistence and the drag redraw path were exercised on the board; calibration logic compiled and was reviewed.

## Development / screenshot tools

These are optional and not needed to use the station.

- `python tools/make_fonts.py` regenerates [AerisWeather/fonts](AerisWeather/fonts) from the OFL source fonts using Pillow. Titles and numeric values use small glyph subsets to keep the default-partition build fitting; if you add new title strings, add their characters to `TITLE_TEXTS` and rerun.
- `python tools/make_demo.py` refreshes the sample forecast fixture from live Open-Meteo data.
- `python tools/make_gallery.py` rebuilds the documentation gallery from the latest real framebuffer captures.
- Build with `-DAERIS_DEMO_BUILD=1` (the PS script's `-Demo` switch) to enable `1`–`5` page previews, `w` weather variants, `u` unit toggle, `x` pause animation, `a` advance one animation tick, and `s` screenshot readback at 921600 baud on the USB serial port. **Production ignores all of these commands and stays at 115200 baud.**
- The readback method uses `TFT_eSPI::readRect()` in small bands. It is a development convenience only; nothing extra runs in production. The two capture scripts need `pyserial` (`pip install pyserial`); it is not required by the firmware or build script.

Fonts are distributed under the SIL Open Font License 1.1 (see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)). Built on TFT_eSPI (Bodmer, MIT), ArduinoJson (MIT), and ESP32 Arduino core. Weather data by Open-Meteo.
