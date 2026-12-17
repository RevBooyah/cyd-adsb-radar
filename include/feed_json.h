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
};
// aircraft.json exceeds 100 KB on busy receivers, so it is parsed straight from
// the stream keeping only the fields used here. 32 KB holds 200+ aircraft.
constexpr size_t SNAPSHOT_DOC_BYTES = 32768;
constexpr size_t FILTER_DOC_BYTES =
    JSON_OBJECT_SIZE(2) + JSON_ARRAY_SIZE(1) + JSON_OBJECT_SIZE(6);
inline void snapshotFilter(JsonDocument& filter) {
    filter["now"] = true;
    for (const char* key : {"hex", "flight", "lat", "lon", "track", "seen_pos"})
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
    return true;
}
}
#endif
