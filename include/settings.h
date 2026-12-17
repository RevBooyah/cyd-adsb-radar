#pragma once

#include <cstddef>

#include "radar_core.h"

namespace radar {

// Per-device configuration. Stored in NVS; never hardcoded in tracked files.
// Sizes bound NVS reads/writes; do not grow without a reason.
struct Settings {
  char ssid[33] = {};      // station SSID (required)
  char pass[65] = {};      // station password (may be empty for open networks)
  char feedUrl[129] = {};  // aircraft.json URL, e.g. http://host:1090/data/aircraft.json
  unsigned range = 30;     // 30 / 50 / 100 / 150 nm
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
  return s.ssid[0] != '\0' && validFeedUrl(s.feedUrl);
}

} // namespace radar
