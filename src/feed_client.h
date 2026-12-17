#pragma once

#include "radar_core.h"
#include "settings.h"
#include "weather_json.h"

namespace radar {

struct FetchResult {
  bool ok = false;
  double epoch = 0;
  Observation obs[MAX_AIRCRAFT];
  size_t count = 0;
};

// Fetches and parses aircraft.json. Returns ok=false on any failure (network,
// HTTP, oversize body, or malformed JSON). Size, time and memory are bounded.
// With more than MAX_AIRCRAFT targets, keeps those nearest center (may be null).
FetchResult fetchAircraft(const char* url, const Geo* center);

// Fetches receiver.json and extracts the receiver location. Returns false if
// the receiver reports no usable lat/lon.
bool fetchReceiverCenter(const char* url, Geo& center);

// Fetches current weather and today's high/low from Open-Meteo for a location.
// Returns false (leaving out unchanged) on any network, size or parse failure.
bool fetchWeather(Geo location, bool metric, wx::Weather& out);

} // namespace radar
