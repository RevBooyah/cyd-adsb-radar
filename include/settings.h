#pragma once

#include <cstddef>
#include <cstdint>

#include "radar_core.h"

namespace radar {

constexpr unsigned THEME_COUNT = 5;
constexpr const char* THEME_NAMES[THEME_COUNT] = {"Green", "Amber", "Blue", "White", "Red (night)"};
// Full-brightness RGB of each theme; every shade on screen is a fraction of it.
constexpr uint8_t THEME_RGB[THEME_COUNT][3] = {
    {0, 255, 0}, {255, 176, 0}, {0, 200, 255}, {255, 255, 255}, {255, 40, 40}};

// Time zones as POSIX TZ rules, so the clock follows daylight saving with no
// internet. Entry 0 uses the fixed UTC offset (or the weather data's offset).
struct Zone { const char* name; const char* tz; };
constexpr Zone ZONES[] = {
    {"Fixed UTC offset (below)", "UTC0"},
    {"US Eastern", "EST5EDT,M3.2.0,M11.1.0"},
    {"US Central", "CST6CDT,M3.2.0,M11.1.0"},
    {"US Mountain (Denver)", "MST7MDT,M3.2.0,M11.1.0"},
    {"US Arizona (no DST)", "MST7"},
    {"US Pacific", "PST8PDT,M3.2.0,M11.1.0"},
    {"US Alaska", "AKST9AKDT,M3.2.0,M11.1.0"},
    {"US Hawaii", "HST10"},
    {"UK / Ireland", "GMT0BST,M3.5.0/1,M10.5.0"},
    {"Central Europe", "CET-1CEST,M3.5.0,M10.5.0/3"},
};
constexpr unsigned ZONE_COUNT = sizeof(ZONES) / sizeof(ZONES[0]);

// Per-device configuration. Stored in NVS; never hardcoded in tracked files.
// Sizes bound NVS reads/writes; do not grow without a reason.
struct Settings {
  char ssid[33] = {};      // station SSID (required)
  char pass[65] = {};      // station password (may be empty for open networks)
  char feedUrl[129] = {};  // aircraft.json URL, e.g. http://host:1090/data/aircraft.json
  char lookupUrl[65] = {}; // lookup proxy base, e.g. http://host:8091; empty = off
  unsigned range = 10;     // one of RANGES, nm
  float detailMiles = 3;   // show details for the nearest plane within this; 0 = off
  bool hideGround = true;  // drop aircraft reporting "ground"
  uint8_t theme = 0;       // index into THEME_NAMES
  bool altColors = true;   // color each aircraft by altitude
  uint8_t zone = 0;         // index into ZONES; 0 = use utcOffsetMinutes
  int utcOffsetMinutes = 0; // local time = feed UTC epoch + this offset
  bool flip180 = false;     // rotate the display 180 degrees (landscape)
  bool touchEnabled = true;
  bool weatherEnabled = false; // opt-in: fetches Open-Meteo over the internet
  bool metricUnits = false;    // weather in C and km/h instead of F and mph
  bool configured = false; // true when a saved config exists in NVS
};

// True when the settings are sufficient to attempt normal operation: a feed URL
// that passes validFeedUrl and a non-empty SSID.
inline bool validSettings(const Settings& s) {
  return s.ssid[0] != '\0' && validFeedUrl(s.feedUrl) &&
         validLookupUrl(s.lookupUrl);
}

} // namespace radar
