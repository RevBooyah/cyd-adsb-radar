#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "weather_json.h"
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)

static const char* GOOD = R"({"latitude":51.5,"longitude":-0.1,"utc_offset_seconds":-21600,
  "current":{"time":"2026-12-14T10:15","temperature_2m":45.3,"weather_code":3,
             "wind_speed_10m":7.2,"wind_direction_10m":225},
  "daily":{"time":["2026-12-14"],"temperature_2m_max":[52.1],"temperature_2m_min":[30.2]}})";

int main() {
    DynamicJsonDocument doc(3072);
    wx::Weather w;
    CHECK(!deserializeJson(doc, GOOD));
    CHECK(wx::parse(doc, w));
    CHECK(std::fabs(w.temp - 45.3f) < 0.01f && w.code == 3);
    CHECK(std::fabs(w.hi - 52.1f) < 0.01f && std::fabs(w.lo - 30.2f) < 0.01f);
    CHECK(w.utcOffsetSeconds == -21600);
    CHECK(std::string(wx::compass8(w.windDir)) == "SW");

    // Zero values are valid (0 deg, calm, clear).
    CHECK(!deserializeJson(doc, R"({"utc_offset_seconds":0,"current":{"temperature_2m":0,
        "weather_code":0,"wind_speed_10m":0,"wind_direction_10m":0},
        "daily":{"temperature_2m_max":[0],"temperature_2m_min":[0]}})"));
    CHECK(wx::parse(doc, w) && w.temp == 0 && w.code == 0);

    // Failure leaves the previous reading untouched.
    w.temp = 99;
    for (const char* bad : {
        R"({})",
        R"({"utc_offset_seconds":0,"current":{"temperature_2m":"45","weather_code":0,"wind_speed_10m":0,"wind_direction_10m":0},"daily":{"temperature_2m_max":[1],"temperature_2m_min":[0]}})",
        R"({"utc_offset_seconds":0,"current":{"temperature_2m":45,"weather_code":0,"wind_speed_10m":0,"wind_direction_10m":0},"daily":{"temperature_2m_max":[],"temperature_2m_min":[0]}})",
        R"({"utc_offset_seconds":0,"current":{"temperature_2m":null,"weather_code":0,"wind_speed_10m":0,"wind_direction_10m":0},"daily":{"temperature_2m_max":[1],"temperature_2m_min":[0]}})",
        R"({"current":{"temperature_2m":45,"weather_code":0,"wind_speed_10m":0,"wind_direction_10m":0},"daily":{"temperature_2m_max":[1],"temperature_2m_min":[0]}})",
        R"({"utc_offset_seconds":0,"current":{"temperature_2m":45,"weather_code":120,"wind_speed_10m":0,"wind_direction_10m":0},"daily":{"temperature_2m_max":[1],"temperature_2m_min":[0]}})",
        R"({"utc_offset_seconds":0,"current":{"temperature_2m":45,"weather_code":0,"wind_speed_10m":-1,"wind_direction_10m":0},"daily":{"temperature_2m_max":[1],"temperature_2m_min":[0]}})"}) {
        CHECK(!deserializeJson(doc, bad));
        CHECK(!wx::parse(doc, w));
    }
    CHECK(w.temp == 99);

    CHECK(std::string(wx::conditionText(0)) == "Clear");
    CHECK(std::string(wx::conditionText(63)) == "Rain");
    CHECK(std::string(wx::conditionText(96)) == "Thunderstorm");
    CHECK(std::string(wx::conditionText(42)) == "--");
    CHECK(std::string(wx::compass8(0)) == "N");
    CHECK(std::string(wx::compass8(359)) == "N");
    CHECK(std::string(wx::compass8(90)) == "E");
    CHECK(std::string(wx::compass8(337.4f)) == "NW");

    char url[320];
    CHECK(wx::buildUrl(51.4769, -0.0051, false, url, sizeof(url)));
    CHECK(std::strstr(url, "latitude=51.48&longitude=-0.01"));
    CHECK(std::strstr(url, "temperature_unit=fahrenheit"));
    CHECK(wx::buildUrl(0, 0, true, url, sizeof(url)));
    CHECK(!std::strstr(url, "fahrenheit"));
    CHECK(!wx::buildUrl(NAN, 0, false, url, sizeof(url)));
    CHECK(!wx::buildUrl(91, 0, false, url, sizeof(url)));
    CHECK(!wx::buildUrl(0, 0, false, url, 32));  // truncated is refused
    std::puts("weather tests passed");
}
