#include "feed_client.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

#include "feed_json.h"

namespace radar {

namespace {
const int MAX_BODY = 512 * 1024;  // aircraft.json, streamed and never buffered whole
const uint32_t MAX_BODY_MS = 8000;
const int MAX_RECEIVER_BODY = 2048;
const int MAX_WEATHER_BODY = 4096;
const int MAX_DETAIL_BODY = 1024;

const uint32_t STALL_MS = 3000;  // longest wait for the next byte

// Caps bytes, total time and the wait for each byte, for servers that send no
// Content-Length. It waits with delay(), not Stream::readBytes(): that one
// spins without yielding, and a stalled or cut-off download then starved the
// idle task on this core until the task watchdog restarted the board.
struct BoundedReader {
  WiFiClient& in;
  size_t left;
  uint32_t start;
  int read() {
    char c;
    return readBytes(&c, 1) == 1 ? static_cast<unsigned char>(c) : -1;
  }
  size_t readBytes(char* out, size_t n) {
    size_t got = 0;
    uint32_t lastData = millis();
    while (got < n && left > 0) {
      const int ready = in.available();
      if (ready > 0) {
        const int k = in.read(reinterpret_cast<uint8_t*>(out) + got,
                              std::min({n - got, static_cast<size_t>(ready), left}));
        if (k <= 0) break;
        got += k;
        left -= k;
        lastData = millis();
        continue;
      }
      // Nothing buffered: stop at the end of the body or on a timeout.
      if (!in.connected() || millis() - start > MAX_BODY_MS || millis() - lastData > STALL_MS)
        break;
      delay(2);
    }
    return got;
  }
};
} // namespace

FetchResult fetchAircraft(const char* url, const Geo* center, bool hideGround) {
  FetchResult r;
  HTTPClient client;
  client.setConnectTimeout(3000);
  client.setTimeout(4000);
  client.useHTTP10(true);  // no chunked encoding: the body is read as a raw stream
  if (!client.begin(url)) return r;
  const int code = client.GET();
  if (code != HTTP_CODE_OK) {
    client.end();
    return r;
  }
  const int len = client.getSize();
  if (len > MAX_BODY) {  // Content-Length unknown (-1) is allowed; checked below.
    client.end();
    return r;
  }
  StaticJsonDocument<feed::FILTER_DOC_BYTES> filter;
  feed::snapshotFilter(filter);
  // Take the full size when the heap has it, otherwise what is free.
  const size_t room = ESP.getMaxAllocHeap();
  DynamicJsonDocument doc(std::min(size_t{feed::SNAPSHOT_DOC_BYTES},
                                   room > 8192 ? room - 4096 : room / 2));
  BoundedReader body{client.getStream(), static_cast<size_t>(MAX_BODY), millis()};
  const DeserializationError err =
      deserializeJson(doc, body, DeserializationOption::Filter(filter));
  client.end();
  if (!feed::usable(err)) return r;

  double epoch = 0;
  if (!feed::snapshotEpoch(doc, epoch)) return r;

  JsonArrayConst arr = doc["aircraft"];
  size_t n = 0;
  float distances[MAX_AIRCRAFT];
  for (JsonObjectConst o : arr) {
    feed::Observation fo;
    if (feed::parseObservation(o, epoch, fo) && !(hideGround && fo.onGround)) {
      Observation ro;  // zero-filled, so the copies below stay terminated
      std::strncpy(ro.hex, fo.hex, 8);
      std::strncpy(ro.callsign, fo.callsign, 8);
      ro.pos.lat = fo.lat;
      ro.pos.lon = fo.lon;
      ro.track = fo.track;
      ro.hasTrack = fo.hasTrack;
      ro.positionEpoch = fo.positionEpoch;
      ro.altFt = static_cast<int32_t>(fo.altFt);
      ro.hasAlt = fo.hasAlt;
      ro.gs = fo.gs;
      ro.hasGs = fo.hasGs;
      ro.shape = shapeFor(fo.category);
      float distance = 0;  // without a center, keep the first that fit
      if (center) {
        const Point p = project(*center, ro.pos);
        distance = std::hypot(p.east, p.north);
      }
      keepNearest(r.obs, distances, n, ro, distance);
    }
  }
  r.ok = true;
  r.epoch = epoch;
  r.count = n;
  return r;
}

bool fetchReceiverCenter(const char* url, Geo& center) {
  HTTPClient client;
  client.setConnectTimeout(3000);
  client.setTimeout(3000);
  if (!client.begin(url)) return false;
  const int code = client.GET();
  if (code != HTTP_CODE_OK) {
    client.end();
    return false;
  }
  if (client.getSize() > MAX_RECEIVER_BODY) {
    client.end();
    return false;
  }
  String body = client.getString();
  client.end();

  DynamicJsonDocument doc(512);
  if (deserializeJson(doc, body)) return false;
  if (!doc["lat"].is<double>() || !doc["lon"].is<double>()) return false;
  center.lat = doc["lat"].as<double>();
  center.lon = doc["lon"].as<double>();
  return validGeo(center);
}

bool fetchDetail(const char* base, const char* hex, const char* callsign, Detail& out) {
  // hex and callsign come off the air: pass on only letters and digits.
  char cs[9] = {};
  size_t n = 0;
  for (const char* p = callsign; *p && n < 8; ++p)
    if (std::isalnum(static_cast<unsigned char>(*p))) cs[n++] = *p;
  char url[128];
  if (std::snprintf(url, sizeof(url), "%s/lookup?hex=%s&cs=%s", base,
                    hex[0] == '~' ? hex + 1 : hex, cs) >= static_cast<int>(sizeof(url)))
    return false;
  HTTPClient client;
  client.setConnectTimeout(3000);
  client.setTimeout(8000);  // the proxy may be asking the internet
  if (!client.begin(url)) return false;
  const int code = client.GET();
  if (code != HTTP_CODE_OK || client.getSize() > MAX_DETAIL_BODY) {
    client.end();
    return false;
  }
  String body = client.getString();
  client.end();
  if (body.length() > static_cast<size_t>(MAX_DETAIL_BODY)) return false;
  DynamicJsonDocument doc(1024);
  if (deserializeJson(doc, body) || !doc.is<JsonObjectConst>()) return false;
  out = Detail{};
  feed::parseDetail(doc.as<JsonObjectConst>(), out);
  std::strncpy(out.hex, hex, 8);
  std::strncpy(out.callsign, callsign, 8);
  return true;
}

bool fetchWeather(Geo location, bool metric, wx::Weather& out) {
  char url[320];
  if (!wx::buildUrl(location.lat, location.lon, metric, url, sizeof(url))) return false;
  HTTPClient client;
  client.setConnectTimeout(4000);
  client.setTimeout(5000);
  if (!client.begin(url)) return false;
  const int code = client.GET();
  if (code != HTTP_CODE_OK || client.getSize() > MAX_WEATHER_BODY) {
    client.end();
    return false;
  }
  String body = client.getString();
  client.end();
  if (body.length() > static_cast<size_t>(MAX_WEATHER_BODY)) return false;

  DynamicJsonDocument doc(3072);
  if (deserializeJson(doc, body)) return false;
  return wx::parse(doc, out);
}

} // namespace radar
