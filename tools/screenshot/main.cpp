// Runs the real renderer over invented traffic around 0,0 (open ocean) and
// writes raw 320x240 RGB24 frames, one sweep long, to stdout.
#include <cmath>
#include <cstdio>
#include <cstring>

#include "radar_renderer.h"

namespace {
constexpr double START = 1781525100;  // an arbitrary afternoon
constexpr int WARMUP_S = 120;         // long enough to grow full trails
constexpr int FPS = 30;               // the device's target frame rate
constexpr int EMIT_EVERY = 3;         // 10 fps output keeps the GIF small

struct Demo { const char* callsign; float east, north, track, knots; };  // nmi at WARMUP_S
const Demo DEMO[] = {
    {"DEMO101", -5.7f, 4, 72, 430},  {"DEMO202", 4.7f, 5.7f, 205, 390},
    {"DEMO303", 2.7f, -3, 318, 250}, {"DEMO404", -3.7f, -5, 25, 310},
    {"N0DEMO", -1.2f, 1.2f, 140, 105}, {"DEMO505", 7.3f, -1, 265, 440},
};

void feed(radar::Model& model, int second) {
  constexpr size_t N = sizeof(DEMO) / sizeof(DEMO[0]);
  radar::Observation obs[N];
  for (size_t i = 0; i < N; ++i) {
    const double a = DEMO[i].track * M_PI / 180;
    const double moved = DEMO[i].knots * (second - WARMUP_S) / 3600.0;
    std::snprintf(obs[i].hex, sizeof(obs[i].hex), "%06x", static_cast<unsigned>(i + 1));
    std::snprintf(obs[i].callsign, sizeof(obs[i].callsign), "%s", DEMO[i].callsign);
    obs[i].pos.lat = (DEMO[i].north + std::cos(a) * moved) / 60;
    obs[i].pos.lon = (DEMO[i].east + std::sin(a) * moved) / 60;
    obs[i].track = DEMO[i].track;
    obs[i].hasTrack = true;
    static const int ALT[] = {36000, 24000, 4500, 12000, 7500, 41000};
    static const uint8_t SHAPE[] = {radar::SHAPE_HEAVY, radar::SHAPE_AIRLINER, radar::SHAPE_ROTOR,
                                    radar::SHAPE_AIRLINER, radar::SHAPE_LIGHT, radar::SHAPE_UNKNOWN};
    obs[i].altFt = ALT[i]; obs[i].hasAlt = true; obs[i].shape = SHAPE[i];
    obs[i].gs = DEMO[i].knots; obs[i].hasGs = true;
    obs[i].positionEpoch = START + second;
  }
  model.update(obs, N, START + second, second * 1000);
}
}  // namespace

int main() {
  TFT_eSPI tft;
  RadarRenderer renderer(tft);
  static radar::Model model;
  model.setCenter(radar::Geo{});
  renderer.begin();

  wx::Weather weather;
  weather.temp = 72; weather.hi = 78; weather.lo = 59;
  weather.code = 2; weather.windSpeed = 8; weather.windDir = 225;

  radar::Detail known;
  std::strcpy(known.hex, "000005"); std::strcpy(known.callsign, "N0DEMO");
  std::strcpy(known.owner, "Demo Flying Club"); std::strcpy(known.type, "C172");
  std::strcpy(known.reg, "N0DEMO");

  const int warmup = WARMUP_S * FPS;
  const int frames = radar_visual::SWEEP_PERIOD_MS * FPS / 1000;
  for (int i = 0; i < warmup + frames; ++i) {
    if (i % FPS == 0) feed(model, i / FPS);
    renderer.draw(model, 10, i * 1000 / FPS, true, true, 0, &weather, true, false, false,
                  3 * 0.868976f, &known, 1);
    if (i < warmup || i % EMIT_EVERY) continue;
    for (uint8_t p : TFT_eSprite::pushed()) {
      const unsigned char rgb[3] = {static_cast<unsigned char>((p >> 5) * 255 / 7),
                                    static_cast<unsigned char>((p >> 2 & 7) * 255 / 7),
                                    static_cast<unsigned char>((p & 3) * 85)};
      std::fwrite(rgb, 1, 3, stdout);
    }
  }
}
