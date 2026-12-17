#ifndef CYD_WEATHER_JSON_H
#define CYD_WEATHER_JSON_H
// Open-Meteo forecast parsing, host-testable. Optional feature: the only
// internet request the device makes, and only when enabled in setup.
#include <ArduinoJson.h>
#include <cmath>
#include <cstddef>
#include <cstdio>

namespace wx {

struct Weather {
    float temp = 0, hi = 0, lo = 0, windSpeed = 0, windDir = 0;
    int code = 0;
    int utcOffsetSeconds = 0;  // location's current offset, DST included
};

// Plain HTTP keeps TLS buffers off this no-PSRAM board; the request carries
// only the receiver location rounded to 0.01 deg (about 1 km).
inline bool buildUrl(double lat, double lon, bool metric, char* out, size_t cap) {
    if (!std::isfinite(lat) || !std::isfinite(lon) || lat < -90 || lat > 90 ||
        lon < -180 || lon > 180) return false;
    const int n = std::snprintf(out, cap,
        "http://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"
        "&current=temperature_2m,weather_code,wind_speed_10m,wind_direction_10m"
        "&daily=temperature_2m_max,temperature_2m_min&forecast_days=1&timezone=auto%s",
        lat, lon, metric ? "" : "&temperature_unit=fahrenheit&wind_speed_unit=mph");
    return n > 0 && static_cast<size_t>(n) < cap;
}

namespace detail {
inline bool num(JsonVariantConst v, float& out) {
    if (!v.is<double>()) return false;
    const double d = v.as<double>();
    if (!std::isfinite(d) || std::fabs(d) > 1000) return false;
    out = static_cast<float>(d);
    return true;
}
} // namespace detail

inline bool parse(const JsonDocument& doc, Weather& out) {
    Weather w;
    JsonObjectConst cur = doc["current"];
    JsonObjectConst daily = doc["daily"];
    float code = 0;
    if (cur.isNull() || daily.isNull() ||
        !detail::num(cur["temperature_2m"], w.temp) ||
        !detail::num(cur["weather_code"], code) ||
        !detail::num(cur["wind_speed_10m"], w.windSpeed) ||
        !detail::num(cur["wind_direction_10m"], w.windDir) ||
        !detail::num(daily["temperature_2m_max"][0], w.hi) ||
        !detail::num(daily["temperature_2m_min"][0], w.lo)) return false;
    if (!doc["utc_offset_seconds"].is<int>()) return false;
    const int offset = doc["utc_offset_seconds"].as<int>();
    if (offset < -14 * 3600 || offset > 14 * 3600 || code < 0 || code > 99 ||
        w.windSpeed < 0 || w.windDir < 0 || w.windDir > 360) return false;
    w.code = static_cast<int>(code);
    w.utcOffsetSeconds = offset;
    out = w;
    return true;
}

// WMO weather interpretation codes, short enough for the ~96 px panel in font 2.
inline const char* conditionText(int code) {
    if (code == 0) return "Clear";
    if (code == 1) return "Mostly clear";
    if (code == 2) return "Partly cloudy";
    if (code == 3) return "Overcast";
    if (code == 45 || code == 48) return "Fog";
    if (code >= 51 && code <= 55) return "Drizzle";
    if (code == 56 || code == 57 || code == 66 || code == 67) return "Freezing rain";
    if (code >= 61 && code <= 65) return "Rain";
    if (code >= 71 && code <= 77) return "Snow";
    if (code >= 80 && code <= 82) return "Showers";
    if (code == 85 || code == 86) return "Snow showers";
    if (code >= 95) return "Thunderstorm";
    return "--";
}

// Meteorological wind direction (where it blows from) to 8-point compass.
inline const char* compass8(float degrees) {
    static const char* const NAMES[8] = {"N","NE","E","SE","S","SW","W","NW"};
    if (!std::isfinite(degrees)) return "";
    const int i = static_cast<int>(std::floor(std::fmod(degrees + 22.5f, 360.0f) / 45.0f));
    return NAMES[(i % 8 + 8) % 8];
}

} // namespace wx
#endif
