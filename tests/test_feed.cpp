#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <sstream>
#include <string>
#if __has_include("feed_json.h")
#include "feed_json.h"
#else
int main() { std::fputs("FAIL: feed JSON adapter is not implemented\n", stderr); return 1; }
#endif
#ifdef CYD_FEED_JSON_H
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)
int main() {
    DynamicJsonDocument doc(4096);
    CHECK(!deserializeJson(doc, R"({"now":1000,"aircraft":[{"hex":"abc123","flight":"TEST1   ","lat":0,"lon":0,"track":90,"seen_pos":1}]})"));
    feed::Observation obs; double epoch=0;
    CHECK(feed::snapshotEpoch(doc, epoch));
    CHECK(feed::parseObservation(doc["aircraft"][0], epoch, obs));
    CHECK(epoch==1000 && obs.positionEpoch==999);
    CHECK(std::string(obs.callsign)=="TEST1");
    CHECK(obs.hasTrack && obs.track==90);
    for (const char* bad : {R"({"now":"1000","aircraft":[]})", R"({"now":1000})", R"({"now":0,"aircraft":[]})"}) {
        CHECK(!deserializeJson(doc,bad)); CHECK(!feed::snapshotEpoch(doc,epoch));
    }
    for (const char* bad : {
        R"({"hex":"abc123","lon":0,"seen_pos":1})",
        R"({"hex":"abc123","lat":"0","lon":0,"seen_pos":1})",
        R"({"hex":"abc123","lat":0,"lon":0})",
        R"({"hex":"abc123","lat":91,"lon":0,"seen_pos":1})",
        R"({"hex":"abc123","lat":0,"lon":0,"seen_pos":31})",
        R"({"hex":"abc123","lat":0,"lon":0,"seen_pos":-1})",
        R"({"hex":"bad","lat":0,"lon":0,"seen_pos":1})"}) {
        CHECK(!deserializeJson(doc,bad)); CHECK(!feed::parseObservation(doc.as<JsonObjectConst>(),1000,obs));
    }
    CHECK(!deserializeJson(doc, R"({"hex":"~abc123","lat":0,"lon":0,"seen_pos":1,"track":"90"})"));
    CHECK(feed::parseObservation(doc.as<JsonObjectConst>(),1000,obs)); CHECK(!obs.hasTrack);

    // A busy receiver: 200 aircraft with readsb's many extra fields.
    std::string big = R"({"now":1000,"messages":5,"aircraft":[)";
    for (int i = 0; i < 200; ++i) {
        char row[400];
        std::snprintf(row, sizeof(row), "%s{\"hex\":\"%06x\",\"type\":\"adsb_icao\",\"flight\":\"TEST%-4d\","
            "\"alt_baro\":35000,\"gs\":450.1,\"track\":90.5,\"squawk\":\"1200\",\"nav_modes\":[\"autopilot\",\"vnav\"],"
            "\"lat\":51.123456,\"lon\":-0.123456,\"nic\":8,\"rc\":186,\"seen_pos\":0.5,\"version\":2,"
            "\"mlat\":[],\"tisb\":[],\"messages\":1234,\"seen\":0.1,\"rssi\":-20.1}", i ? "," : "", i, i);
        big += row;
    }
    big += "]}";
    CHECK(big.size() > 50000);
    StaticJsonDocument<feed::FILTER_DOC_BYTES> filter; feed::snapshotFilter(filter);
    CHECK(!filter.overflowed());
    // ArduinoJson slots scale with pointer size; match the 32-bit ESP32.
    DynamicJsonDocument busy(feed::SNAPSHOT_DOC_BYTES * sizeof(void*) / 4);
    std::istringstream in(big);
    CHECK(feed::usable(deserializeJson(busy, in, DeserializationOption::Filter(filter))));
    CHECK(feed::snapshotEpoch(busy, epoch));
    int parsed = 0;
    for (JsonObjectConst o : busy["aircraft"].as<JsonArrayConst>()) parsed += feed::parseObservation(o, epoch, obs);
    CHECK(parsed == 200);
    // Beyond capacity, keep the aircraft that fit instead of losing the feed.
    DynamicJsonDocument tiny(4096);
    std::istringstream again(big);
    CHECK(feed::usable(deserializeJson(tiny, again, DeserializationOption::Filter(filter))));
    CHECK(feed::snapshotEpoch(tiny, epoch));
    parsed = 0;
    for (JsonObjectConst o : tiny["aircraft"].as<JsonArrayConst>()) parsed += feed::parseObservation(o, epoch, obs);
    CHECK(parsed > 10 && parsed < 200);
    CHECK(!feed::usable(deserializeJson(tiny, "{\"now\":1000,\"aircr")));  // cut-off download
    std::puts("feed tests passed");
}
#endif
