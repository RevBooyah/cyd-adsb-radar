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
const char* K_LOOKUP = "lookup";
const char* K_DETAIL = "detail";
const char* K_GROUND = "ground";
const char* K_THEME = "theme";
const char* K_ALTCOL = "altcol";
const char* K_ZONE = "zone";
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
    out.range = p.getUInt(K_RANGE, 10);
    out.touchEnabled = p.getBool(K_TOUCH, true);
    out.utcOffsetMinutes = static_cast<int>(p.getInt(K_UTC, 0));
    out.flip180 = p.getBool(K_FLIP, false);
    out.weatherEnabled = p.getBool(K_WX, false);
    out.metricUnits = p.getBool(K_METRIC, false);
    p.getString(K_LOOKUP, out.lookupUrl, sizeof(out.lookupUrl));
    out.detailMiles = p.getFloat(K_DETAIL, 3);
    out.hideGround = p.getBool(K_GROUND, true);
    out.theme = p.getUChar(K_THEME, 0) % THEME_COUNT;
    out.altColors = p.getBool(K_ALTCOL, true);
    out.zone = p.getUChar(K_ZONE, 0) % ZONE_COUNT;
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
                  p.putString(K_LOOKUP, s.lookupUrl) == std::strlen(s.lookupUrl) &&
                  p.putFloat(K_DETAIL, s.detailMiles) &&
                  p.putBool(K_GROUND, s.hideGround) &&
                  p.putUChar(K_THEME, s.theme) &&
                  p.putBool(K_ALTCOL, s.altColors) &&
                  p.putUChar(K_ZONE, s.zone) &&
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
