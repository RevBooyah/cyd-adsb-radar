#include "provisioning.h"

#include <ESPmDNS.h>
#include <WiFi.h>
#include <WebServer.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "settings_nvs.h"

namespace radar {

namespace {
const char* AP_SSID = "CYD-Radar-Setup";
WebServer server(80);
Settings saved{};         // values the form is pre-filled with
Settings* live = nullptr; // running settings, when serving on the home network
bool apMode = false;      // setup access point: the form also asks for Wi-Fi
bool hasSaved = false;
bool routed = false;
ConfigChange change = ConfigChange::None;

// Minimal HTML-escaping for pre-filled values. No saved password is ever
// echoed back into the form.
void esc(String& out, const char* in) {
  for (const char* p = in; *p; ++p) {
    switch (*p) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += *p; break;
    }
  }
}

void field(String& s, const char* label, const char* name, const char* value,
           const char* extra) {
  s += F("<label>");
  s += label;
  s += F("</label><input name='");
  s += name;
  s += F("' value='");
  esc(s, value);
  s += F("' ");
  s += extra;
  s += '>';
}

void number(String& s, const char* label, const char* name, double value) {
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%g", value);
  field(s, label, name, buf, "maxlength='8'");
}

void checkbox(String& s, const char* label, const char* name, bool on) {
  s += F("<label class='c'><input type='checkbox' name='");
  s += name;
  s += on ? F("' checked> ") : F("'> ");
  s += label;
  s += F("</label>");
}

void handleRoot() {
  const Settings& v = apMode ? saved : *live;
  String s = F(
      "<!doctype html><html><head><meta charset='utf-8'>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<title>CYD Radar</title><style>"
      "body{font-family:system-ui,sans-serif;background:#000;color:#cfc;margin:0;padding:16px;max-width:520px}"
      "input,select{display:block;width:100%;box-sizing:border-box;margin:6px 0 14px;padding:10px;"
      "background:#111;border:1px solid #353;color:#dfd;border-radius:6px;font-size:16px}"
      "button{width:100%;padding:12px;background:#0a0;color:#000;border:0;border-radius:6px;"
      "font-size:17px;font-weight:bold}"
      "label{font-size:13px;color:#8a8}"
      ".c{display:flex;align-items:center;gap:8px;margin:8px 0}.c input{width:auto;margin:0}"
      "</style></head><body><h1>CYD Radar</h1><form method='post' action='/save'>");
  if (apMode) {
    s += F("<p>Connect to your Wi-Fi and local ADS-B receiver. Nothing leaves "
           "your LAN unless you turn on weather below.</p>");
    field(s, "Wi-Fi SSID", "ssid", v.ssid, "maxlength='32' required");
    s += F("<label>Wi-Fi password (empty for open network)</label>"
           "<input name='pass' type='password' maxlength='64'>");
  } else if (server.hasArg("ok")) {
    s += F("<p>Saved.</p>");
  }
  field(s, "Aircraft JSON URL", "feed", v.feedUrl,
        "maxlength='128' placeholder='http://192.168.0.10:8080/data/aircraft.json' required");
  number(s, "Detail distance in miles: the nearest plane inside it gets its "
            "details shown (0 = off)", "detail", v.detailMiles);
  field(s, "Lookup proxy URL for airline and route (optional)", "lookup",
        v.lookupUrl, "maxlength='64' placeholder='http://192.168.0.10:8091'");
  s += F("<label>Color</label><select name='theme'>");
  for (unsigned i = 0; i < THEME_COUNT; ++i) {
    s += F("<option value='");
    s += i;
    s += i == v.theme ? F("' selected>") : F("'>");
    s += THEME_NAMES[i];
    s += F("</option>");
  }
  s += F("</select>");
  checkbox(s, "Color each aircraft by altitude (orange low, green, blue, "
              "purple high)", "altcol", v.altColors);
  s += F("<label>Time zone (follows daylight saving)</label><select name='zone'>");
  for (unsigned i = 0; i < ZONE_COUNT; ++i) {
    s += F("<option value='");
    s += i;
    s += i == v.zone ? F("' selected>") : F("'>");
    s += ZONES[i].name;
    s += F("</option>");
  }
  s += F("</select>");
  number(s, "UTC offset in hours, used only with the fixed time zone (with "
            "weather on, the weather data's offset is used instead)", "utc",
         v.utcOffsetMinutes / 60.0);
  checkbox(s, "Hide aircraft on the ground", "ground", v.hideGround);
  checkbox(s, "Show weather (internet: sends the receiver location, rounded "
              "to ~1 km, to api.open-meteo.com)", "wx", v.weatherEnabled);
  checkbox(s, "Metric units (&deg;C, km/h, km)", "metric", v.metricUnits);
  checkbox(s, "Enable touchscreen (tap to cycle range)", "touch", v.touchEnabled);
  checkbox(s, "Flip screen 180&deg;", "flip", v.flip180);
  s += apMode ? F("<button type='submit'>Save and connect</button>")
              : F("<button type='submit'>Save</button>");
  s += F("</form></body></html>");
  server.send(200, "text/html", s);
}

void handleSave() {
  if (!server.hasArg("feed") || (apMode && !server.hasArg("ssid"))) {
    server.send(400, "text/plain", "missing ssid or feed URL");
    return;
  }
  // On the home network the Wi-Fi name, password and range are kept as they are.
  Settings s = apMode ? Settings{} : *live;
  if (apMode) {
    server.arg("ssid").toCharArray(s.ssid, sizeof(s.ssid));
    server.arg("pass").toCharArray(s.pass, sizeof(s.pass));
  }
  server.arg("feed").toCharArray(s.feedUrl, sizeof(s.feedUrl));
  String lookup = server.arg("lookup");
  lookup.trim();
  while (lookup.endsWith("/")) lookup.remove(lookup.length() - 1);
  lookup.toCharArray(s.lookupUrl, sizeof(s.lookupUrl));
  s.hideGround = server.hasArg("ground");
  s.detailMiles = server.arg("detail").toFloat();
  if (!(s.detailMiles >= 0)) s.detailMiles = 0;
  if (s.detailMiles > 20) s.detailMiles = 20;
  const long theme = server.arg("theme").toInt();
  s.theme = theme >= 0 && theme < static_cast<long>(THEME_COUNT) ? theme : 0;
  s.altColors = server.hasArg("altcol");
  const long zone = server.arg("zone").toInt();
  s.zone = zone >= 0 && zone < static_cast<long>(ZONE_COUNT) ? zone : 0;
  s.touchEnabled = server.hasArg("touch");
  s.flip180 = server.hasArg("flip");
  s.weatherEnabled = server.hasArg("wx");
  s.metricUnits = server.hasArg("metric");
  const float h = server.arg("utc").toFloat();
  s.utcOffsetMinutes = static_cast<int>(std::lround(h * 60.0f));
  if (s.utcOffsetMinutes < -840) s.utcOffsetMinutes = -840;
  if (s.utcOffsetMinutes > 840) s.utcOffsetMinutes = 840;
  if (!validSettings(s)) {
    server.send(400, "text/plain", "invalid SSID, feed URL or lookup URL");
    return;
  }
  if (!saveSettings(s)) {
    server.send(500, "text/plain", "failed to save settings");
    return;
  }
  const char* done =
      "<!doctype html><meta charset='utf-8'><body style='background:#000;color:#cfc;"
      "font-family:system-ui'><h1>Saved</h1><p>Restarting the radar.</p></body>";
  if (apMode) {
    hasSaved = true;
    server.send(200, "text/html", done);
    return;
  }
  // These are read while in use, or only at boot: restart instead of swapping live.
  const bool restart = std::strcmp(s.feedUrl, live->feedUrl) ||
                       std::strcmp(s.lookupUrl, live->lookupUrl) ||
                       s.flip180 != live->flip180 || s.touchEnabled != live->touchEnabled;
  if (restart) {
    change = ConfigChange::Restart;
    server.send(200, "text/html", done);
    return;
  }
  *live = s;
  change = ConfigChange::Applied;
  server.sendHeader("Location", "/?ok=1");
  server.send(303, "text/plain", "saved");
}

void route() {
  if (routed) return;
  routed = true;
  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
}

} // namespace

bool runProvisioning(Settings& out, const Settings& current) {
  saved = current;
  hasSaved = false;
  apMode = true;

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1),
                    IPAddress(255, 255, 255, 0));
  WiFi.softAP(AP_SSID);

  route();
  server.begin();

  const unsigned long deadline = millis() + 10UL * 60UL * 1000UL; // 10 minutes
  while (!hasSaved && millis() < deadline) {
    server.handleClient();
    delay(2);
  }

  server.stop();
  WiFi.softAPdisconnect(true);

  if (hasSaved) return loadSettings(out);
  return false;
}

void beginConfigServer(Settings& current) {
  live = &current;
  apMode = false;
  route();
  server.begin();
  MDNS.begin("cydradar");
  MDNS.addService("http", "tcp", 80);
}

ConfigChange pollConfigServer() {
  server.handleClient();
  const ConfigChange c = change;
  change = ConfigChange::None;
  return c;
}

} // namespace radar
