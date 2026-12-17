#include <cassert>
#include <cstdio>
#include "touch_tap.h"

// Feeds a sample string ('1' touched, '0' not) and counts taps.
static int taps(const char* samples) {
  radar::TapDetector t;
  int n = 0;
  for (const char* p = samples; *p; ++p) n += t.update(*p == '1');
  return n;
}

int main() {
  radar::TapDetector t;
  assert(!t.update(true));          // one sample is not yet a press
  assert(t.update(true));           // fires on touch-down, not release
  for (int i = 0; i < 100; ++i) assert(!t.update(true));  // long hold: once
  assert(taps("0") == 0);
  assert(taps("10101010") == 0);    // isolated noise never fires
  assert(taps("11111111") == 1);
  assert(taps("1111011110111") == 1);  // brief dropouts mid-press: still one
  assert(taps("11100011") == 2);    // real release between presses: two
  assert(taps("11001100") == 1);    // gap too short to count as a release
  std::puts("touch tap: PASS");
}
