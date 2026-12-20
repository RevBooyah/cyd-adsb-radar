#include "radar_renderer.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
using namespace radar_visual;
// Deliberate RGB332-safe green steps. Sub-32 green vanishes in an 8-bit
// TFT_eSprite; a 16-bit-looking palette would silently lose the faint grid.
constexpr uint16_t BLACK = 0x0000;
constexpr uint16_t GRID = 0x0300;  // G3: rings/ticks readable, well under the beam (G7)
constexpr uint16_t DIM = 0x0200;
constexpr uint16_t LABEL = 0x0500;
constexpr uint16_t TARGET = 0x07E0;
constexpr uint16_t BEAM = 0x0700;  // brightest green in RGB332 (G7)

Pixel polar(float angle, int radius) {
  return {CX + static_cast<int>(std::lround(std::sin(angle) * radius)),
          CY - static_cast<int>(std::lround(std::cos(angle) * radius))};
}

void text(TFT_eSprite& s, const char* value, int x, int y,
          uint16_t color, uint8_t datum = TL_DATUM, uint8_t font = 1) {
  s.setTextDatum(datum);
  s.setTextColor(color); // Transparent: never cut a black box in the sweep.
  s.drawString(value, x, y, font);
}

// Pixel-level clipping also handles aircraft glyphs straddling the rim.
// Trail endpoints are checked before this, so no outside-to-outside chord
// can cut across the scope. Bresenham is bounded to the small display.
void scopeLine(TFT_eSprite& s, Pixel a, Pixel b, uint16_t color) {
  const int dx = std::abs(b.x-a.x), sx = a.x < b.x ? 1 : -1;
  const int dy = -std::abs(b.y-a.y), sy = a.y < b.y ? 1 : -1;
  int error = dx + dy;
  for (;;) {
    if (inside(a)) s.drawPixel(a.x,a.y,color);
    if (a.x == b.x && a.y == b.y) break;
    const int twice = error * 2;
    if (twice >= dy) { error += dy; a.x += sx; }
    if (twice <= dx) { error += dx; a.y += sy; }
  }
}

bool projected(radar::Geo center, radar::Geo position, unsigned range, Pixel& p) {
  const radar::Point local = radar::project(center,position);
  if (!std::isfinite(local.east) || !std::isfinite(local.north) ||
      !radar::inRange(local,static_cast<float>(range))) return false;
  p = scopePoint(local.east,local.north,range);
  return inside(p);
}

// Dim every pixel one RGB332 step per channel. Called periodically so the
// beam leaves a trail that fades over successive frames — a true temporal
// afterglow rather than a redrawn static gradient (which bands at 8-bit depth).
// Red and blue fade too, so altitude-colored aircraft leave no residue.
void decayGreen(TFT_eSprite& s) {
  uint8_t* p = static_cast<uint8_t*>(s.getPointer());
  if (!p) return;
  constexpr size_t pixels = 320u * 240u;
  for (size_t i = 0; i < pixels; ++i) {
    const uint8_t v = p[i];
    if (!v) continue;
    const uint8_t r = v & 0xE0, g = v & 0x1C, b = v & 0x03;
    p[i] = static_cast<uint8_t>((r ? r - 0x20 : 0) | (g ? g - 0x04 : 0) | (b ? b - 1 : 0));
  }
}

void backdrop(TFT_eSprite& s, unsigned range, uint32_t nowMs) {
  // Fade the previous frame's pixels, then draw the beam at its current angle.
  // Past beam positions stay in the buffer and dim over later frames.
  static uint32_t lastDecay = 0;
  if (nowMs - lastDecay >= 150) {  // fade one step every 150 ms, independent of fps
    lastDecay = nowMs;
    decayGreen(s);
  }

  const Pixel beam = polar(sweepAngle(nowMs), RADIUS - 1);
  s.drawLine(CX, CY, beam.x, beam.y, BEAM);  // hard leading edge

  // Grid and labels drawn fresh after the decay so they never fade with the beam.
  for (int r = RADIUS/3; r <= RADIUS; r += RADIUS/3)
    s.drawCircle(CX,CY,r,GRID);
  for (int d = -RADIUS+4; d <= RADIUS-4; d += 8) {
    s.drawFastHLine(CX+d,CY,3,GRID);
    s.drawFastVLine(CX,CY+d,3,GRID);
  }
  for (int degree = 0; degree < 360; degree += 10) {
    const float a = degree * (RADAR_PI/180);
    const Pixel outer = polar(a,RADIUS);
    const Pixel inner = polar(a,RADIUS-(degree % 30 == 0 ? 5 : 2));
    s.drawLine(inner.x,inner.y,outer.x,outer.y,GRID);
  }
  s.drawPixel(CX,CY,DIM);
  text(s,"N",CX,2,GRID,TC_DATUM);
  text(s,"S",CX,230,GRID,TC_DATUM);
  // E/W sit just inside the rim: the scope is flush with the screen's right edge.
  text(s,"W",CX-RADIUS+8,CY-4,GRID);
  text(s,"E",CX+RADIUS-8,CY-4,GRID,TR_DATUM);
}
} // namespace

RadarRenderer::RadarRenderer(TFT_eSPI& tft) : tft_(tft), frame_(&tft) {}

bool RadarRenderer::begin() {
  if (ready_) return true;
  frame_.setColorDepth(8);
  // Explicitly one 76,800-byte frame (+ library bookkeeping). Never fall
  // back to 16-bit allocation on this no-PSRAM ESP32.
  ready_ = frame_.createSprite(320,240,1) != nullptr;
  if (ready_) {
    frame_.setTextFont(1);
    frame_.setTextSize(1);
    frame_.setTextWrap(false,false);
    frame_.fillSprite(BLACK);
  }
  return ready_;
}

void RadarRenderer::setTheme(uint8_t theme, bool altitudeColors) {
  theme_ = theme < radar::THEME_COUNT ? theme : 0;
  altColors_ = altitudeColors;
  const uint8_t* rgb = radar::THEME_RGB[theme_];
  for (int v = 0; v < 256; ++v) {
    // Green-only pixels are a brightness level of the theme color; anything
    // with red or blue in it (an altitude color) is shown as it is.
    const int level = v >> 2 & 7;
    const bool own = v & 0xE3;
    const int r = own ? (v >> 5) * 255 / 7 : rgb[0] * level / 7;
    const int g = own ? level * 255 / 7 : rgb[1] * level / 7;
    const int b = own ? (v & 3) * 85 : rgb[2] * level / 7;
    const uint16_t c = static_cast<uint16_t>((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
    lut_[v] = static_cast<uint16_t>(c << 8 | c >> 8);
  }
}

void RadarRenderer::setFooter(const char* value) {
  std::snprintf(footer_,sizeof(footer_),"%s",value);
}

// Everything but altitude-colored aircraft is drawn in shades of green
// (RGB332 bits 4:2 hold the level). The green theme goes to the panel as it
// is; other themes map each pixel through lut_.
void RadarRenderer::present() {
  if (theme_ == 0) {
    frame_.pushSprite(0,0);
    return;
  }
  const uint8_t* pixel = static_cast<const uint8_t*>(frame_.getPointer());
  uint16_t line[SCREEN_W];
  tft_.startWrite();
  tft_.setAddrWindow(0,0,SCREEN_W,SCREEN_H);
  for (int y = 0; y < SCREEN_H; ++y) {
    for (int x = 0; x < SCREEN_W; ++x) line[x] = lut_[*pixel++];
    tft_.pushPixels(line,SCREEN_W);
  }
  tft_.endWrite();
}

void RadarRenderer::draw(const radar::Model& model, unsigned range,
                         uint32_t nowMs, bool wifiConnected, bool touchEnabled,
                         int utcOffsetMinutes, const wx::Weather* weather,
                         bool weatherEnabled, bool metric, bool showRange,
                         float detailNm, const radar::Detail* details,
                         size_t detailCount) {
  if (!ready_) return;
  if (!radar::validRange(range)) range = 10;
  backdrop(frame_,range,nowMs);
  // Detail zone: a dotted ring, and the nearest aircraft inside it takes over
  // the weather part of the panel.
  const int ring = static_cast<int>(std::lround(detailNm * RADIUS / range));
  if (ring > 2 && ring < RADIUS)
    for (int degree = 0; degree < 360; degree += 6) {
      const Pixel dot = polar(degree * (RADAR_PI/180),ring);
      frame_.drawPixel(dot.x,dot.y,LABEL);
    }
  float focusNm = 0;
  const int focus = radar::nearestWithin(model,detailNm,&focusNm);
  panel(model.nowEpoch(nowMs),utcOffsetMinutes,range,weather,weatherEnabled,metric,
        focus < 0);
  if (focus >= 0) {
    const radar::Observation& plane = model.aircraft[focus].current;
    const radar::Detail* known = nullptr;
    for (size_t i = 0; i < detailCount; ++i)
      if (!std::strcmp(details[i].hex,plane.hex) &&
          !std::strcmp(details[i].callsign,plane.callsign)) known = &details[i];
    detail(plane,focusNm,known,metric);
  }
  const char* status = !wifiConnected ? "CONNECTING" :
      (!model.hasCenter ? "NO CENTER" : (!model.feedFresh(nowMs) ? "NO FEED" : "LIVE"));
  text(frame_,status,315,5,model.feedFresh(nowMs) && wifiConnected ? LABEL : DIM,TR_DATUM);
  text(frame_,"N UP",315,218,DIM,TR_DATUM);
  if (touchEnabled) text(frame_,"TAP RANGE",315,230,DIM,TR_DATUM);

  if (model.hasCenter) {
    const double epoch = model.nowEpoch(nowMs);
    // Cache projections for glyphs and label collision tests. No heap work
    // during frames; the bounded arrays stay comfortably below 4KB stack.
    Pixel targets[radar::MAX_AIRCRAFT];
    bool visible[radar::MAX_AIRCRAFT] = {};
    Box occupied[radar::MAX_AIRCRAFT];
    size_t occupiedCount = 0;

    // All trails precede all aircraft, not per-aircraft, so a later trail
    // never dims another aircraft's outline or callsign.
    for (size_t i = 0; i < radar::MAX_AIRCRAFT; ++i) {
      const radar::Aircraft& aircraft = model.aircraft[i];
      if (!aircraft.active) continue;
      const size_t count = aircraft.trailCount < radar::MAX_TRAIL ?
                           aircraft.trailCount : radar::MAX_TRAIL;
      Pixel previous = {0,0};
      bool havePrevious = false;
      uint8_t previousLevel = 0;
      for (size_t j = 0; j < count; ++j) {
        const radar::Fix& fix = aircraft.trail[j];
        const uint8_t level = trailLevel(fix.epoch,epoch);
        Pixel p;
        if (!level || !projected(model.center,fix.pos,range,p)) {
          havePrevious = false;
          continue;
        }
        if (havePrevious) {
          const uint8_t shade = level < previousLevel ? level : previousLevel;
          scopeLine(frame_,previous,p,static_cast<uint16_t>(shade << 8));
        }
        frame_.drawPixel(p.x,p.y,static_cast<uint16_t>(level << 8));
        previous = p;
        previousLevel = level;
        havePrevious = true;
      }
      visible[i] = positionVisible(aircraft.current.positionEpoch,epoch) &&
          projected(model.center,aircraft.current.pos,range,targets[i]);
      if (visible[i] && havePrevious)
        scopeLine(frame_,previous,targets[i],static_cast<uint16_t>(previousLevel << 8));
    }

    for (size_t i = 0; i < radar::MAX_AIRCRAFT; ++i) {
      if (!visible[i]) continue;
      const radar::Observation& aircraft = model.aircraft[i].current;
      const Pixel p = targets[i];
      // RGB332 color as the 565 value the 8-bit sprite maps back to it.
      uint16_t color = TARGET;
      if (altColors_ && aircraft.hasAlt) {
        const uint8_t c = altitudeColor(aircraft.altFt);
        color = static_cast<uint16_t>((c & 0xE0) << 8 | (c & 0x1C) << 6 | (c & 0x03) << 3);
      }
      if (aircraft.hasTrack && std::isfinite(aircraft.track)) {
        const Glyph glyph = glyphFor(aircraft.shape);
        for (int i2 = 0; i2 < glyph.count; ++i2) {
          const Seg& seg = glyph.segs[i2];
          scopeLine(frame_,rotated(p,seg.l1,seg.f1,aircraft.track),
                    rotated(p,seg.l2,seg.f2,aircraft.track),color);
        }
      } else {
        // Unknown heading is an unambiguous diamond, never a north arrow.
        const Pixel outline[4] = {{p.x,p.y-3},{p.x+3,p.y},{p.x,p.y+3},{p.x-3,p.y}};
        for (int edge = 0; edge < 4; ++edge)
          scopeLine(frame_,outline[edge],outline[(edge+1)%4],color);
      }
      if (static_cast<int>(i) == focus)  // bracket the aircraft the panel describes
        for (int degree = 0; degree < 360; degree += 15) {
          const Pixel dot = {p.x + static_cast<int>(std::lround(11*std::sin(degree*(RADAR_PI/180)))),
                             p.y - static_cast<int>(std::lround(11*std::cos(degree*(RADAR_PI/180))))};
          if (inside(dot)) frame_.drawPixel(dot.x,dot.y,TARGET);
        }
    }

    for (size_t i = 0; i < radar::MAX_AIRCRAFT; ++i) {
      if (!visible[i]) continue;
      char label[9];
      cleanLabel(model.aircraft[i].current.callsign,label);
      if (!label[0]) continue; // Do not invent flight identifiers.
      const Pixel p = targets[i];
      const int width = static_cast<int>(std::strlen(label)) * 6;
      // Four close positions, then omit if dense. Suppressing one label is
      // preferable to piling text over another aircraft or outside scope.
      const Box options[] = {{p.x+9,p.y-4,width,8}, {p.x-width-9,p.y-4,width,8},
                             {p.x-width/2,p.y+10,width,8}, {p.x-width/2,p.y-18,width,8}};
      for (Box box : options) {
        const Box padded = {box.x-1,box.y-1,box.w+2,box.h+2};
        if (!boxInside(padded)) continue;
        bool collision = false;
        for (size_t j = 0; j < occupiedCount && !collision; ++j)
          collision = overlaps(padded,occupied[j]);
        for (size_t j = 0; j < radar::MAX_AIRCRAFT && !collision; ++j) {
          if (visible[j]) collision = overlaps(padded,{targets[j].x-7,targets[j].y-7,15,15});
        }
        if (collision) continue;
        text(frame_,label,box.x,box.y,LABEL);
        occupied[occupiedCount++] = padded;
        break;
      }
    }
  }
  if (showRange) {  // brief large readout so a range change is obvious
    char buf[12];
    std::snprintf(buf,sizeof(buf),"%u NM",range);
    text(frame_,buf,CX,CY+20,TARGET,TC_DATUM,4);
  }
  present();
}

// Left strip: large local time, date, then weather. Cleared every frame
// because the afterglow decay only dims green and would leave ghosts.
void RadarRenderer::panel(double epoch, int utcOffsetMinutes, unsigned range,
                          const wx::Weather* weather, bool weatherEnabled,
                          bool metric, bool showWeather) {
  constexpr int MID = PANEL_W / 2;
  frame_.fillRect(0,0,PANEL_W,SCREEN_H,BLACK);

  char timeBuf[9], dateBuf[12];
  radar::formatLocalTime(epoch,utcOffsetMinutes,timeBuf,sizeof(timeBuf),
                         dateBuf,sizeof(dateBuf));
  // "h:MM AM": digits in font 4, the AM/PM suffix smaller in font 2, centered
  // together and bottom-aligned with the digits.
  char* suffix = std::strchr(timeBuf,' ');
  if (suffix) {
    *suffix++ = 0;
    const int digits = frame_.textWidth(timeBuf,4);
    const int left = MID - (digits + 3 + frame_.textWidth(suffix,2)) / 2;
    text(frame_,timeBuf,left,8,TARGET,TL_DATUM,4);
    text(frame_,suffix,left+digits+3,16,TARGET,TL_DATUM,2);
  } else {
    text(frame_,"--:--",MID,8,DIM,TC_DATUM,4);
  }
  if (dateBuf[0]) text(frame_,dateBuf,MID,38,LABEL,TC_DATUM,2);

  char buf[24];
  std::snprintf(buf,sizeof(buf),"%u NM",range);
  text(frame_,buf,5,218,LABEL);
  text(frame_,footer_,5,230,DIM);

  if (!weatherEnabled || !showWeather) return;
  frame_.drawFastHLine(10,62,PANEL_W-20,GRID);
  if (!weather) {  // never fetched, or too old to show as current
    text(frame_,"NO WX",MID,74,DIM,TC_DATUM,2);
    return;
  }
  // Temperature: digits in font 4, a drawn degree ring (fonts 2/4 are ASCII
  // only), then the unit letter in font 2.
  std::snprintf(buf,sizeof(buf),"%ld",std::lround(weather->temp));
  const char* unit = metric ? "C" : "F";
  const int digits = frame_.textWidth(buf,4);
  const int left = MID - (digits + 6 + frame_.textWidth(unit,2)) / 2;
  text(frame_,buf,left,70,TARGET,TL_DATUM,4);
  frame_.drawCircle(left+digits+3,74,2,TARGET);
  text(frame_,unit,left+digits+6,72,TARGET,TL_DATUM,2);

  text(frame_,wx::conditionText(weather->code),MID,100,LABEL,TC_DATUM,2);
  std::snprintf(buf,sizeof(buf),"H %ld  L %ld",std::lround(weather->hi),
                std::lround(weather->lo));
  text(frame_,buf,MID,120,LABEL,TC_DATUM,2);
  const long wind = std::lround(weather->windSpeed);
  if (wind < 1) std::snprintf(buf,sizeof(buf),"Calm");
  else std::snprintf(buf,sizeof(buf),"%s %ld %s",wx::compass8(weather->windDir),
                     wind,metric ? "km/h" : "mph");
  text(frame_,buf,MID,140,LABEL,TC_DATUM,2);
}

// Replaces the weather while an aircraft is inside the detail ring. Live
// values come from the feed; airline, route and type from the lookup proxy.
void RadarRenderer::detail(const radar::Observation& plane, float distanceNm,
                           const radar::Detail* known, bool metric) {
  constexpr int MID = PANEL_W / 2, WIDTH = PANEL_W - 4;
  frame_.drawFastHLine(10,62,PANEL_W-20,GRID);
  // Centered, in font 4 when it fits (and big is asked), else font 2, cut to width.
  auto line = [&](const char* value, int y, uint16_t color, bool big = false) {
    char fit[28];
    std::snprintf(fit,sizeof(fit),"%s",value);
    const uint8_t font = big && frame_.textWidth(fit,4) <= WIDTH ? 4 : 2;
    for (size_t n = std::strlen(fit); n && frame_.textWidth(fit,font) > WIDTH;) fit[--n] = 0;
    text(frame_,fit,MID,y,color,TC_DATUM,font);
  };
  char buf[28], label[9];
  cleanLabel(plane.callsign,label);
  line(label[0] ? label : plane.hex,68,TARGET,true);
  if (known) {
    line(known->airline[0] ? known->airline : known->owner,96,LABEL);
    if (known->origin[0] && known->dest[0]) {
      std::snprintf(buf,sizeof(buf),"%s > %s",known->origin,known->dest);
      line(buf,114,TARGET);
    }
    std::snprintf(buf,sizeof(buf),"%s%s%s",known->type,
                  known->type[0] && known->reg[0] ? " " : "",known->reg);
    line(buf,132,LABEL);
  }
  if (plane.hasAlt) {
    if (plane.altFt >= 1000 || plane.altFt <= -1000)
      std::snprintf(buf,sizeof(buf),"%ld,%03ld ft",static_cast<long>(plane.altFt/1000),
                    std::labs(static_cast<long>(plane.altFt%1000)));
    else std::snprintf(buf,sizeof(buf),"%ld ft",static_cast<long>(plane.altFt));
    line(buf,152,LABEL);
  }
  if (plane.hasGs) {
    std::snprintf(buf,sizeof(buf),"%ld kt",std::lround(plane.gs));
    line(buf,170,LABEL);
  }
  std::snprintf(buf,sizeof(buf),"%.1f %s",distanceNm * (metric ? 1.852f : 1.15078f),
                metric ? "km" : "mi");
  line(buf,188,LABEL);
}

void RadarRenderer::message(const char* title, const char* line1,
                            const char* line2, const char* line3) {
  // Allocation failure is still legible on the physical TFT, with no
  // secondary buffer allocation. TFT init/rotation belong to the caller.
  if (!ready_) {
    tft_.fillScreen(BLACK);
    tft_.setTextFont(1);
    tft_.setTextSize(1);
    tft_.setTextWrap(false,false);
    tft_.setTextDatum(TL_DATUM);
    tft_.setTextColor(TARGET,BLACK);
    const char* lines[] = {title,line1,line2,line3};
    for (int i = 0; i < 4; ++i)
      tft_.drawString(lines[i] ? lines[i] : "",12,78+i*20,1);
    return;
  }
  frame_.fillSprite(BLACK);
  text(frame_,title ? title : "",SCREEN_W/2,86,TARGET,TC_DATUM);
  text(frame_,line1 ? line1 : "",SCREEN_W/2,109,LABEL,TC_DATUM);
  text(frame_,line2 ? line2 : "",SCREEN_W/2,125,DIM,TC_DATUM);
  text(frame_,line3 ? line3 : "",SCREEN_W/2,141,DIM,TC_DATUM);
  present();
}
