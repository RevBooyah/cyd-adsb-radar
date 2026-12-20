#pragma once
// Host stand-in for the few TFT_eSPI calls radar_renderer.cpp makes. It draws
// into the same 8-bit RGB332 frame with TFT_eSPI's own font data, so the real
// renderer can produce documentation images without a board.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#define PROGMEM
#include "Fonts/Font16.c"
#include "Fonts/Font32rle.c"
#include "Fonts/glcdfont.c"

enum { TL_DATUM = 0, TC_DATUM = 1, TR_DATUM = 2 };

class TFT_eSPI {
 public:
  virtual ~TFT_eSPI() {}
  void startWrite() {}
  void endWrite() {}
  void setAddrWindow(int, int, int, int) {}
  void pushPixels(const void*, unsigned) {}
  void setTextFont(int) {}
  void setTextSize(int) {}
  void setTextWrap(bool, bool) {}
  void setTextDatum(int d) { datum_ = d; }
  void setTextColor(uint16_t c) { color_ = c; }
  void setTextColor(uint16_t c, uint16_t) { color_ = c; }
  void fillScreen(uint16_t c) { fillRect(0, 0, w_, h_, c); }

  void drawPixel(int x, int y, uint16_t c) {
    if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
    px_[y * w_ + x] = (c & 0xE000) >> 8 | (c & 0x0700) >> 6 | (c & 0x0018) >> 3;
  }
  void fillRect(int x, int y, int w, int h, uint16_t c) {
    for (int j = y; j < y + h; ++j)
      for (int i = x; i < x + w; ++i) drawPixel(i, j, c);
  }
  void drawFastHLine(int x, int y, int w, uint16_t c) { fillRect(x, y, w, 1, c); }
  void drawFastVLine(int x, int y, int h, uint16_t c) { fillRect(x, y, 1, h, c); }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) {
    const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    for (int e = dx + dy;;) {
      drawPixel(x0, y0, c);
      if (x0 == x1 && y0 == y1) break;
      const int e2 = 2 * e;
      if (e2 >= dy) { e += dy; x0 += sx; }
      if (e2 <= dx) { e += dx; y0 += sy; }
    }
  }
  void drawCircle(int cx, int cy, int r, uint16_t c) {
    for (int x = 0, y = r, d = 1 - r; x <= y; ++x) {
      for (int sx = -1; sx <= 1; sx += 2)
        for (int sy = -1; sy <= 1; sy += 2) {
          drawPixel(cx + sx * x, cy + sy * y, c);
          drawPixel(cx + sx * y, cy + sy * x, c);
        }
      if (d < 0) d += 2 * x + 3;
      else { d += 2 * (x - y) + 5; --y; }
    }
  }

  int textWidth(const char* s, int f) {
    int w = 0;
    for (; *s; ++s) w += charWidth(*s, f);
    return w;
  }
  void drawString(const char* s, int x, int y, int f) {
    if (datum_ == TC_DATUM) x -= textWidth(s, f) / 2;
    if (datum_ == TR_DATUM) x -= textWidth(s, f);
    for (; *s; ++s) { drawChar(*s, x, y, f); x += charWidth(*s, f); }
  }

 protected:
  int w_ = 0, h_ = 0;
  std::vector<uint8_t> px_;

 private:
  int datum_ = TL_DATUM;
  uint16_t color_ = 0;
  static int charWidth(char ch, int f) {
    return f == 1 ? 6 : f == 2 ? widtbl_f16[ch - 32] : widtbl_f32[ch - 32];
  }
  void drawChar(char ch, int x, int y, int f) {
    const int w = charWidth(ch, f);
    if (f == 1) {  // 5 column bytes, least significant bit at the top
      for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 8; ++j)
          if (font[ch * 5 + i] >> j & 1) drawPixel(x + i, y + j, color_);
    } else if (f == 2) {  // 16 rows of packed bits
      const int bytes = (w + 6) / 8;
      for (int j = 0; j < 16; ++j)
        for (int i = 0; i < bytes * 8; ++i)
          if (chrtbl_f16[ch - 32][j * bytes + i / 8] & 0x80 >> i % 8)
            drawPixel(x + i, y + j, color_);
    } else {  // font 4: run-length encoded, top bit set means ink
      const unsigned char* p = chrtbl_f32[ch - 32];
      for (int n = 0; n < w * 26; ++p)
        for (int run = (*p & 0x7F) + 1; run--; ++n)
          if (*p & 0x80) drawPixel(x + n % w, y + n / w, color_);
    }
  }
};

class TFT_eSprite : public TFT_eSPI {
 public:
  explicit TFT_eSprite(TFT_eSPI*) {}
  void setColorDepth(int) {}
  void* createSprite(int w, int h, int) {
    w_ = w; h_ = h;
    px_.assign(w * h, 0);
    return px_.data();
  }
  void fillSprite(uint16_t c) { fillScreen(c); }
  void* getPointer() { return px_.data(); }
  void pushSprite(int, int) { pushed() = px_; }
  static std::vector<uint8_t>& pushed() { static std::vector<uint8_t> f; return f; }
};
