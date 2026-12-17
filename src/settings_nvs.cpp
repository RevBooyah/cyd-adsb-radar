#include "settings_nvs.h"

#include <Preferences.h>

#include <cstring>

namespace radar {

namespace {
const char* NS = "cydradar";
const char* K_CFG = "cfg";
const char* K_SSID = "ssid";
const char* K_PASS = "pass";
const char* K_URL = "feedurl";
const char* K_RANGE = "range";
const char* K_TOUCH = "touch";
const char* K_UTC = "utc";
const char* K_FLIP = "flip";
const char* K_WX = "wx";
const char* K_METRIC = "metric";
} // namespace

bool loadSettings(Settings& out) {
  out = Settings{};
  Preferences p;
  if (!p.begin(NS, /*readOnly=*/true)) return false;
  const bool cfg = p.getBool(K_CFG, false);
  if (cfg) {
    p.getString(K_SSID, out.ssid, sizeof(out.ssid));
    p.getString(K_PASS, out.pass, sizeof(out.pass));
    p.getString(K_URL, out.feedUrl, sizeof(out.feedUrl));
    out.range = p.getUInt(K_RANGE, 30);
    out.touchEnabled = p.getBool(K_TOUCH, true);
    out.utcOffsetMinutes = static_cast<int>(p.getInt(K_UTC, 0));
    out.flip180 = p.getBool(K_FLIP, false);
    out.weatherEnabled = p.getBool(K_WX, false);
    out.metricUnits = p.getBool(K_METRIC, false);
  }
  out.configured = cfg;
  p.end();
  return cfg;
}

bool saveSettings(const Settings& s) {
  Preferences p;
  if (!p.begin(NS, /*readOnly=*/false)) return false;
  const bool ok = p.putString(K_SSID, s.ssid) &&
                  // Returns the length written, which is 0 for an open network.
                  p.putString(K_PASS, s.pass) == std::strlen(s.pass) &&
                  p.putString(K_URL, s.feedUrl) &&
                  p.putUInt(K_RANGE, s.range) &&
                  p.putInt(K_UTC, s.utcOffsetMinutes) &&
                  p.putBool(K_TOUCH, s.touchEnabled) &&
                  p.putBool(K_FLIP, s.flip180) &&
                  p.putBool(K_WX, s.weatherEnabled) &&
                  p.putBool(K_METRIC, s.metricUnits) &&
                  p.putBool(K_CFG, true);
  p.end();
  return ok;
}

void clearSettings() {
  Preferences p;
  if (p.begin(NS, /*readOnly=*/false)) p.clear();
  p.end();
}

} // namespace radar
