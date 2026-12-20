#ifndef CYD_FEED_JSON_H
#define CYD_FEED_JSON_H
#include <ArduinoJson.h>
#include <cmath>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <string>
namespace feed {
struct Observation {
    char hex[9] = {};
    char callsign[9] = {};
    double lat = 0, lon = 0, positionEpoch = 0;
    float track = 0;
    bool hasTrack = false;
    long altFt = 0;
    bool hasAlt = false, onGround = false;
    float gs = 0;
    bool hasGs = false;
    char category[3] = {};
};
// aircraft.json exceeds 100 KB on busy receivers, so it is parsed straight from
// the stream keeping only the fields used here. 32 KB holds 130+ aircraft.
constexpr size_t SNAPSHOT_DOC_BYTES = 32768;
constexpr size_t FILTER_DOC_BYTES =
    JSON_OBJECT_SIZE(2) + JSON_ARRAY_SIZE(1) + JSON_OBJECT_SIZE(9);
inline void snapshotFilter(JsonDocument& filter) {
    filter["now"] = true;
    for (const char* key : {"hex", "flight", "lat", "lon", "track", "seen_pos", "alt_baro", "gs", "category"})
        filter["aircraft"][0][key] = true;
}
// Running out of document space still leaves the aircraft that did fit.
inline bool usable(DeserializationError e) {
    return !e || e == DeserializationError::NoMemory;
}
inline bool snapshotEpoch(const JsonDocument& doc, double& epoch) {
    if (!doc["now"].is<double>() || !doc["aircraft"].is<JsonArrayConst>()) return false;
    epoch = doc["now"].as<double>();
    return std::isfinite(epoch) && epoch > 0;
}
inline bool parseObservation(JsonObjectConst obj, double epoch, Observation& out) {
    out = Observation{};
    if (!std::isfinite(epoch) || epoch <= 0 || !obj["hex"].is<const char*>() ||
        !obj["lat"].is<double>() || !obj["lon"].is<double>() || !obj["seen_pos"].is<double>()) return false;
    const char* id = obj["hex"];
    const size_t start = id[0] == '~' ? 1 : 0;
    if (std::strlen(id) != 6 + start) return false;
    for (size_t i = start; i < 6 + start; ++i)
        if (!std::isxdigit(static_cast<unsigned char>(id[i]))) return false;
    const double age = obj["seen_pos"].as<double>();
    if (!std::isfinite(age) || age < 0 || age > 30 || age > epoch) return false;
    std::snprintf(out.hex, sizeof(out.hex), "%s", obj["hex"] | "");
    std::string label = obj["flight"] | "";
    if (label.size() > 8) label.resize(8);
    for (char& c : label) if (c < 32 || c > 126) c = '?';
    while (!label.empty() && label.back() == ' ') label.pop_back();
    std::snprintf(out.callsign, sizeof(out.callsign), "%s", label.c_str());
    out.lat = obj["lat"].as<double>(); out.lon = obj["lon"].as<double>();
    if (!std::isfinite(out.lat) || !std::isfinite(out.lon) ||
        out.lat < -90 || out.lat > 90 || out.lon < -180 || out.lon > 180) return false;
    out.positionEpoch = epoch - age;
    out.track = obj["track"] | 0.0f;
    out.hasTrack = obj["track"].is<double>() && std::isfinite(out.track) && out.track >= 0 && out.track < 360;
    // alt_baro is a number of feet, or the string "ground".
    out.onGround = obj["alt_baro"].is<const char*>();
    const double alt = obj["alt_baro"] | NAN;
    out.hasAlt = obj["alt_baro"].is<double>() && alt > -2000 && alt < 100000;
    if (out.hasAlt) out.altFt = std::lround(alt);
    out.gs = obj["gs"] | 0.0f;
    out.hasGs = obj["gs"].is<double>() && out.gs >= 0 && out.gs < 5000;
    std::snprintf(out.category, sizeof(out.category), "%.2s", obj["category"] | "");
    return true;
}
// Lookup proxy reply: a flat object of short strings, any of them absent.
template <typename D>
inline void parseDetail(JsonObjectConst obj, D& out) {
    auto copy = [&](const char* key, char* dst, size_t cap) {
        const char* v = obj[key] | "";
        size_t n = 0;
        for (; v[n] && n + 1 < cap; ++n) dst[n] = v[n] >= 32 && v[n] < 127 ? v[n] : '?';
        dst[n] = 0;
    };
    copy("airline", out.airline, sizeof(out.airline));
    copy("origin", out.origin, sizeof(out.origin));
    copy("dest", out.dest, sizeof(out.dest));
    copy("type", out.type, sizeof(out.type));
    copy("reg", out.reg, sizeof(out.reg));
    copy("owner", out.owner, sizeof(out.owner));
}
}
#endif
