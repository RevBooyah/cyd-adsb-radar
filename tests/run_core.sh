#!/bin/sh
# Host test runner. Requires only a C++11 compiler for the core and geometry
# tests. The feed-JSON test additionally needs ArduinoJson (header-only),
# available after `pio pkg install`; it is skipped when absent.
set -eu
cd "$(dirname "$0")/.."
CXX=${CXX:-c++}
run() { # name [sources...] [-- args...]
  name="$1"; shift
  tmp=$(mktemp "${TMPDIR:-/tmp}/radar-$name.XXXXXX")
  trap 'rm -f "$tmp"' EXIT HUP INT TERM
  "$CXX" -std=c++11 -Wall -Wextra -Werror -pedantic ${CXXFLAGS:-} "$@" -o "$tmp"
  "$tmp"
  echo "PASS $name"
}
run core -Iinclude tests/test_core.cpp src/radar_core.cpp
run visual -Iinclude tests/test_visual.cpp
run touch -Iinclude tests/test_touch.cpp
if [ -d ".pio/libdeps/cyd-ili9341/ArduinoJson/src" ]; then
  run feed -Iinclude -I.pio/libdeps/cyd-ili9341/ArduinoJson/src tests/test_feed.cpp
  run weather -Iinclude -I.pio/libdeps/cyd-ili9341/ArduinoJson/src tests/test_weather.cpp
else
  echo "SKIP feed, weather (ArduinoJson not installed; run 'pio pkg install' first)"
fi
