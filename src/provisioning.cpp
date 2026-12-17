#include "provisioning.h"

#include <WiFi.h>
#include <WebServer.h>

#include <cmath>
#include <cstdio>

#include "settings_nvs.h"

namespace radar {

namespace {
const char* AP_SSID = "CYD-Radar-Setup";
WebServer server(80);
Settings saved{};
bool hasSaved = false;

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

void handleRoot() {
  String s = F(
      "<!doctype html><html><head><meta charset='utf-8'>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<title>CYD Radar setup</title><style>"
      "body{font-family:system-ui,sans-serif;background:#000;color:#cfc;margin:0;padding:16px}"
      "input{display:block;width:100%;box-sizing:border-box;margin:6px 0 14px;padding:10px;"
      "background:#111;border:1px solid #353;color:#dfd;border-radius:6px;font-size:16px}"
      "button{width:100%;padding:12px;background:#0a0;color:#000;border:0;border-radius:6px;"
      "font-size:17px;font-weight:bold}"
      "label{font-size:13px;color:#8a8}"
      "</style></head><body><h1>CYD Radar</h1>"
      "<p>Connect to your Wi-Fi and local ADS-B receiver. Nothing leaves your LAN unless you turn on weather below.</p>"
      "<form method='post' action='/save'>"
      "<label>Wi-Fi SSID</label><input name='ssid' maxlength='32' value='");
  esc(s, saved.ssid);
  s += F("' required>"
         "<label>Wi-Fi password (empty for open network)</label>"
         "<input name='pass' type='password' maxlength='64'>"
         "<label>Aircraft JSON URL</label><input name='feed' maxlength='128' value='");
  esc(s, saved.feedUrl);
  s += F("' placeholder='http://192.168.0.10:8080/data/aircraft.json' required>"
         "<label>UTC offset (hours, e.g. -6 = US Central standard time, 0 = UTC). "
         "With weather on, the clock uses the location's offset from the weather "
         "data instead, which follows daylight saving.</label>"
         "<input name='utc' maxlength='8' value='");
  {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%g", saved.utcOffsetMinutes / 60.0);
    esc(s, buf);
  }
  s += F("'>"
         "<label style='display:flex;align-items:center;gap:8px;margin:8px 0 6px'>"
         "<input type='checkbox' name='touch'");
  if (saved.touchEnabled) s += F(" checked");
  s += F(" style='width:auto;margin:0'> Enable touchscreen (tap to cycle range)</label>"
         "<label style='display:flex;align-items:center;gap:8px;margin:6px 0 6px'>"
         "<input type='checkbox' name='flip'");
  if (saved.flip180) s += F(" checked");
  s += F(" style='width:auto;margin:0'> Flip screen 180&deg;</label>"
         "<label style='display:flex;align-items:center;gap:8px;margin:6px 0 6px'>"
         "<input type='checkbox' name='wx'");
  if (saved.weatherEnabled) s += F(" checked");
  s += F(" style='width:auto;margin:0'> Show weather (internet: sends the receiver "
         "location, rounded to ~1 km, to api.open-meteo.com)</label>"
         "<label style='display:flex;align-items:center;gap:8px;margin:6px 0 14px'>"
         "<input type='checkbox' name='metric'");
  if (saved.metricUnits) s += F(" checked");
  s += F(" style='width:auto;margin:0'> Metric weather units (&deg;C, km/h)</label>"
         "<button type='submit'>Save and connect</button></form></body></html>");
  server.send(200, "text/html", s);
}

void handleSave() {
  if (!server.hasArg("ssid") || !server.hasArg("feed")) {
    server.send(400, "text/plain", "missing ssid or feed URL");
    return;
  }
  Settings s{};
  server.arg("ssid").toCharArray(s.ssid, sizeof(s.ssid));
  server.arg("pass").toCharArray(s.pass, sizeof(s.pass));
  server.arg("feed").toCharArray(s.feedUrl, sizeof(s.feedUrl));
  s.range = 30;
  s.touchEnabled = server.hasArg("touch");
  s.flip180 = server.hasArg("flip");
  s.weatherEnabled = server.hasArg("wx");
  s.metricUnits = server.hasArg("metric");
  const float h = server.arg("utc").toFloat();
  s.utcOffsetMinutes = static_cast<int>(std::lround(h * 60.0f));
  if (s.utcOffsetMinutes < -840) s.utcOffsetMinutes = -840;
  if (s.utcOffsetMinutes > 840) s.utcOffsetMinutes = 840;
  if (!validSettings(s)) {
    server.send(400, "text/plain", "invalid SSID or feed URL");
    return;
  }
  if (!saveSettings(s)) {
    server.send(500, "text/plain", "failed to save settings");
    return;
  }
  hasSaved = true;
  server.send(200, "text/html",
              "<!doctype html><meta charset='utf-8'><body style='background:#000;color:#cfc;"
              "font-family:system-ui'><h1>Saved</h1><p>Rebooting into radar mode.</p></body>");
}

} // namespace

bool runProvisioning(Settings& out, const Settings& current) {
  saved = current;
  hasSaved = false;

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1),
                    IPAddress(255, 255, 255, 0));
  WiFi.softAP(AP_SSID);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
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

} // namespace radar
