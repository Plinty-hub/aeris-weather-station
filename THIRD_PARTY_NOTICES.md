# Third-party notices

AERIS application source and generated font subsets are provided for this project. The following components keep their own licences.

## Fonts (SIL Open Font License 1.1)

- **Outfit** — Rodrigo Fuenzalida / The Outfit Project Authors. Used for display numerals, titles and values. Converted subsets are in `AerisWeather/fonts/FontHero.h`, `FontHero60.h`, `FontTitle.h`, `FontValue.h`.
- **Manrope** — Mikhail Sharanda / The Manrope Project Authors. Used for body copy, captions and labels. Converted subsets are in `AerisWeather/fonts/FontBody.h`, `FontSmall.h`.

The full variable-font sources and their licence texts are included in `assets/fonts-src/` (`Outfit-OFL.txt`, `Manrope-OFL.txt`). The generated `.h` files are modified bitmap representations for TFT_eSPI, not the original font software; the same OFL terms apply.

## Libraries used at build time (not vendored in this project)

- **TFT_eSPI** by Bodmer — MIT licence. https://github.com/Bodmer/TFT_eSPI
- **ArduinoJson** by Benoît Blanchon — MIT licence. https://arduinojson.org/
- **Arduino-ESP32 core** by Espressif Systems — LGPL-2.1 (with bundled components under their respective licences). https://github.com/espressif/arduino-esp32

## Touch acquisition sequence

`AerisWeather/touch_xpt.cpp` implements the XPT2046 sample sequence described in Paul Stoffregen's **XPT2046_Touchscreen** library (MIT). It is reimplemented inline for the dedicated HSPI pins so no extra library is needed.

## Data services

Forecast, geocoding and air-quality data are provided by **Open-Meteo** (https://open-meteo.com/), subject to their terms and CC BY 4.0 attribution. Approximate network location uses **ipwho.is**. AERIS is not affiliated with Open-Meteo, ipwho.is, Espressif, or the board manufacturers.
