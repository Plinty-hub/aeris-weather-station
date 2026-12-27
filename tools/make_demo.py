"""Refresh the optional demo fixture with a live Open-Meteo snapshot.

This is only for the UI verification build (AERIS_DEMO_BUILD). The normal
firmware never calls loadDemoForecast().
"""
from __future__ import annotations

import json
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LAT, LON = 53.3331, -6.2489


def get(url: str) -> dict:
    req = urllib.request.Request(url, headers={"User-Agent": "AerisWeatherFixture/1.0"})
    with urllib.request.urlopen(req, timeout=25) as r:
        return json.loads(r.read().decode("utf-8"))


def main() -> None:
    p = {
        "latitude": LAT, "longitude": LON,
        "current": "temperature_2m,relative_humidity_2m,apparent_temperature,is_day,precipitation,weather_code,cloud_cover,surface_pressure,wind_speed_10m,wind_direction_10m,wind_gusts_10m",
        "hourly": "temperature_2m,apparent_temperature,relative_humidity_2m,precipitation_probability,precipitation,weather_code,cloud_cover,wind_speed_10m,wind_direction_10m,surface_pressure,uv_index,is_day",
        "daily": "weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,uv_index_max,precipitation_sum,precipitation_probability_max,wind_speed_10m_max",
        "forecast_days": 7, "forecast_hours": 24, "timezone": "auto", "timeformat": "unixtime",
        "wind_speed_unit": "kmh", "temperature_unit": "celsius",
    }
    d = get("https://api.open-meteo.com/v1/forecast?" + urllib.parse.urlencode(p))
    airp = {"latitude": LAT, "longitude": LON, "current": "european_aqi,us_aqi,pm10,pm2_5,carbon_monoxide,nitrogen_dioxide,sulphur_dioxide,ozone", "timezone": "GMT", "timeformat": "unixtime"}
    a = get("https://air-quality-api.open-meteo.com/v1/air-quality?" + urllib.parse.urlencode(airp))["current"]
    f = lambda x: "0" if x is None else (repr(float(x)))
    cur = d["current"]
    h = d["hourly"]
    n = min(24, len(h["time"]))
    lines = [
        "#pragma once",
        "#include \"app_state.h\"",
        "// Optional verification fixture generated from Open-Meteo by tools/make_demo.py.",
        "inline void loadDemoForecast() {",
        "  WeatherData &w = gAeris.wx; memset(&w, 0, sizeof(w));",
        "  w.magic = WX_MAGIC; w.version = WX_VERSION; w.sequence = 1;",
        f"  w.fetchedAt = {cur['time']}UL; w.utcOffsetSeconds = {d['utc_offset_seconds']};",
        f"  w.current = {{{cur['time']}UL, {f(cur['temperature_2m'])}f, {f(cur['apparent_temperature'])}f, {f(cur['precipitation'])}f, {f(cur['wind_speed_10m'])}f, {f(cur['wind_gusts_10m'])}f, {f(cur['surface_pressure'])}f, {int(round(cur['relative_humidity_2m']))}, {int(round(cur['weather_code']))}, {int(round(cur['cloud_cover']))}, {int(round(cur['wind_direction_10m']))}, {int(round(cur['is_day']))}}};",
        f"  w.hourlyCount = {n}; w.dailyCount = {len(d['daily']['time'])};",
    ]
    for i in range(n):
        lines.append(f"  w.hourly[{i}] = {{{h['time'][i]}UL, {f(h['temperature_2m'][i])}f, {f(h['apparent_temperature'][i])}f, {f(h['wind_speed_10m'][i])}f, {f(h['precipitation'][i])}f, {f(h['surface_pressure'][i])}f, {f(h['uv_index'][i])}f, {int(round(h['weather_code'][i]))}, {int(round(h['relative_humidity_2m'][i]))}, {int(round(h['precipitation_probability'][i] or 0))}, {int(round(h['wind_direction_10m'][i]))}, {int(round(h['cloud_cover'][i]))}, {int(round(h['is_day'][i]))}}};")
    dy = d["daily"]
    for i in range(len(dy["time"])):
        lines.append(f"  w.daily[{i}] = {{{dy['time'][i]}UL, {dy['sunrise'][i]}UL, {dy['sunset'][i]}UL, {f(dy['temperature_2m_max'][i])}f, {f(dy['temperature_2m_min'][i])}f, {f(dy['uv_index_max'][i])}f, {f(dy['precipitation_sum'][i])}f, {f(dy['wind_speed_10m_max'][i])}f, {int(round(dy['weather_code'][i]))}, {int(round(dy['precipitation_probability_max'][i] or 0))}}};")
    lines += [
        f"  w.air = {{{a['time']}UL, {f(a['european_aqi'])}f, {f(a['us_aqi'])}f, {f(a['pm10'])}f, {f(a['pm2_5'])}f, {f(a['carbon_monoxide'])}f, {f(a['nitrogen_dioxide'])}f, {f(a['sulphur_dioxide'])}f, {f(a['ozone'])}f, 1}};",
        "  strlcpy(gAeris.cfg.place, \"Dublin\", sizeof(gAeris.cfg.place));",
        "  strlcpy(gAeris.cfg.region, \"Ireland\", sizeof(gAeris.cfg.region));",
        "}",
        "",
    ]
    (ROOT / "AerisWeather" / "demo_data.h").write_text("\n".join(lines), encoding="utf-8")
    print("demo snapshot:", cur["time"], cur["temperature_2m"], "C code", cur["weather_code"], "hours", n)


if __name__ == "__main__":
    main()
