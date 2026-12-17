#pragma once
#include <cstdint>

namespace radar {

// Turns raw resistive-touch samples (one per frame) into taps. Fires on
// touch-down once PRESS_SAMPLES consecutive touched samples are seen, then
// stays latched until RELEASE_SAMPLES consecutive untouched samples, so a
// noisy reading mid-press neither ends the press nor fires a second tap.
struct TapDetector {
  static constexpr uint8_t PRESS_SAMPLES = 2;
  static constexpr uint8_t RELEASE_SAMPLES = 3;
  uint8_t on = 0, off = 0;
  bool latched = false;

  bool update(bool touching) {
    if (touching) {
      off = 0;
      if (on < PRESS_SAMPLES) ++on;
      if (!latched && on >= PRESS_SAMPLES) {
        latched = true;
        return true;
      }
    } else {
      on = 0;
      if (off < RELEASE_SAMPLES) ++off;
      if (off >= RELEASE_SAMPLES) latched = false;
    }
    return false;
  }
};

} // namespace radar
