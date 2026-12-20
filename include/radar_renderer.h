#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

// Arduino-free; safe to include in the geometry-only host build. Trail fading
// is driven by the same window the model stores trails over.
#include "radar_core.h"

// Display-independent geometry is kept here so it can be exercised on a host
// without replacing TFT_eSPI with a mock. Coordinates are north-up, in nmi.
namespace radar_visual {
// Scope sits flush right; the strip left of it holds the clock and weather.
constexpr int SCREEN_W = 320, SCREEN_H = 240;
constexpr int RADIUS = 108, CX = SCREEN_W - RADIUS - 2, CY = SCREEN_H / 2;
constexpr int PANEL_W = CX - RADIUS - 4;  // left info panel, clear of the rim
constexpr float RADAR_PI = 3.14159265358979323846f;  // not `PI`: Arduino.h defines a PI macro
struct Pixel { int x, y; };
inline Pixel scopePoint(float east, float north, unsigned range) {
  const float scale = static_cast<float>(RADIUS) / (range ? range : 30);
  return {CX + static_cast<int>(std::lround(east * scale)),
          CY - static_cast<int>(std::lround(north * scale))};
}
inline bool inside(Pixel p) {
  const int dx = p.x - CX, dy = p.y - CY;
  return dx * dx + dy * dy <= RADIUS * RADIUS;
}
constexpr uint32_t SWEEP_PERIOD_MS = 12000;  // one full revolution (12 s)
inline float sweepAngle(uint32_t nowMs) {
  return static_cast<float>(nowMs % SWEEP_PERIOD_MS) *
         (2 * RADAR_PI / SWEEP_PERIOD_MS);
}
inline void arrowOutline(Pixel p, float degrees, Pixel (&out)[4]) {
  const float a = degrees * (RADAR_PI / 180);
  const float s = std::sin(a), c = std::cos(a);
  // Concave dart: nose, left wing, tail notch, right wing.
  constexpr int lateral[4] = {0, -4, 0, 4};
  constexpr int forward[4] = {7, -4, -1, -4};
  for (int i = 0; i < 4; ++i) {
    out[i] = {p.x + static_cast<int>(std::lround(lateral[i]*c + forward[i]*s)),
              p.y + static_cast<int>(std::lround(lateral[i]*s - forward[i]*c))};
  }
}
// Aircraft glyphs as line segments in (lateral, forward) pixels, nose up.
struct Seg { int8_t l1, f1, l2, f2; };
struct Glyph { const Seg* segs; int count; };
inline Glyph glyphFor(uint8_t shape) {
  // Unknown type: the plain dart.
  static const Seg DART[] = {{0,7,-4,-4},{-4,-4,0,-1},{0,-1,4,-4},{4,-4,0,7}};
  // Light single: straight wing well forward, small tail.
  static const Seg LIGHT[] = {{0,6,0,-6},{-7,2,7,2},{-3,-6,3,-6}};
  // Airliner: swept wing and swept tail.
  static const Seg AIRLINER[] = {{0,7,0,-6},{-7,-2,0,2},{0,2,7,-2},{-3,-7,0,-4},{0,-4,3,-7}};
  // Heavy: the same, larger, with a second wing line for weight.
  static const Seg HEAVY[] = {{0,9,0,-8},{-9,-3,0,3},{0,3,9,-3},{-9,-4,0,2},{0,2,9,-4},
                              {-4,-9,0,-5},{0,-5,4,-9}};
  // Rotorcraft: rotor disc and a tail boom.
  static const Seg ROTOR[] = {{-2,5,2,5},{2,5,5,2},{5,2,5,-2},{5,-2,2,-5},{2,-5,-2,-5},
                              {-2,-5,-5,-2},{-5,-2,-5,2},{-5,2,-2,5},{0,-5,0,-10},{-2,-10,2,-10}};
  switch (shape) {
    case radar::SHAPE_LIGHT: return {LIGHT, 3};
    case radar::SHAPE_AIRLINER: return {AIRLINER, 5};
    case radar::SHAPE_HEAVY: return {HEAVY, 7};
    case radar::SHAPE_ROTOR: return {ROTOR, 10};
    default: return {DART, 4};
  }
}
inline Pixel rotated(Pixel p, int lateral, int forward, float degrees) {
  const float a = degrees * (RADAR_PI / 180);
  const float s = std::sin(a), c = std::cos(a);
  return {p.x + static_cast<int>(std::lround(lateral*c + forward*s)),
          p.y + static_cast<int>(std::lround(lateral*s - forward*c))};
}
// Altitude as an RGB332 color, in the order of the usual ADS-B map scale:
// orange low, through yellow, green and blue, to purple high. None is pure
// green, which is reserved for the theme color.
inline uint8_t altitudeColor(long feet) {
  struct Band { long below; uint8_t r, g, b; };
  static const Band BANDS[] = {{1000,7,2,0},{3000,7,4,0},{6000,7,7,0},{10000,2,7,1},
                               {20000,0,7,3},{30000,2,4,3},{40000,5,2,3}};
  for (const Band& band : BANDS)
    if (feet < band.below) return static_cast<uint8_t>(band.r << 5 | band.g << 2 | band.b);
  return 7 << 5 | 2 << 2 | 3;
}
inline bool positionVisible(double positionEpoch, double nowEpoch) {
  return std::isfinite(positionEpoch) && std::isfinite(nowEpoch) &&
         positionEpoch > 0 && nowEpoch >= positionEpoch &&
         nowEpoch - positionEpoch <= 30;
}
// Three RGB332 green steps across the trail window, 4 (newest) down to 2.
// One step above the old 1..3 so the far end still reads on the black scope;
// the cap stays below the callsign label (5) and the target outline (7).
inline uint8_t trailLevel(double epoch, double nowEpoch) {
  const double age = nowEpoch - epoch;
  if (!std::isfinite(age) || epoch <= 0 || age < 0 ||
      age >= radar::TRAIL_SECONDS) return 0;
  return static_cast<uint8_t>(
      2 + (radar::TRAIL_SECONDS - 1 - age) * 3 / radar::TRAIL_SECONDS);
}
struct Box { int x, y, w, h; };
inline bool overlaps(Box a, Box b) {
  return a.x < b.x + b.w && b.x < a.x + a.w &&
         a.y < b.y + b.h && b.y < a.y + a.h;
}
inline bool boxInside(Box b) {
  return inside({b.x,b.y}) && inside({b.x+b.w-1,b.y}) &&
         inside({b.x,b.y+b.h-1}) && inside({b.x+b.w-1,b.y+b.h-1});
}
inline void cleanLabel(const char* source, char (&out)[9]) {
  size_t first = 0, end = 0;
  while (end < 8 && source[end]) ++end;
  while (first < end && source[first] == ' ') ++first;
  while (end > first && source[end-1] == ' ') --end;
  size_t n = 0;
  for (; first < end; ++first) {
    const unsigned char ch = static_cast<unsigned char>(source[first]);
    out[n++] = ch >= 32 && ch < 127 ? static_cast<char>(ch) : '?';
  }
  out[n] = 0;
}
} // namespace radar_visual

#ifndef RADAR_RENDER_GEOMETRY_ONLY
#include <TFT_eSPI.h>
#include "settings.h"
#include "weather_json.h"

class RadarRenderer {
 public:
  explicit RadarRenderer(TFT_eSPI& tft);
  bool begin();
  void draw(const radar::Model& model, unsigned range, uint32_t nowMs,
            bool wifiConnected, bool touchEnabled, int utcOffsetMinutes,
            const wx::Weather* weather, bool weatherEnabled, bool metric,
            bool showRange, float detailNm = 0,
            const radar::Detail* details = nullptr, size_t detailCount = 0);
  // Color theme (index into radar::THEME_RGB) and a small line at the bottom
  // of the panel (the board's address).
  void setTheme(uint8_t theme, bool altitudeColors);
  void setFooter(const char* text);
  void message(const char* title, const char* line1, const char* line2,
               const char* line3 = "");

 private:
  TFT_eSPI& tft_;
  TFT_eSprite frame_;
  bool ready_ = false;
  uint8_t theme_ = 0;
  bool altColors_ = true;
  uint16_t lut_[256] = {};  // RGB332 pixel to panel color (byte-swapped), for non-green themes
  char footer_[20] = {};
  void present();
  void panel(double epoch, int utcOffsetMinutes, unsigned range,
             const wx::Weather* weather, bool weatherEnabled, bool metric,
             bool showWeather);
  void detail(const radar::Observation& plane, float distanceNm,
              const radar::Detail* known, bool metric);
};
#endif
