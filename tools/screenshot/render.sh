#!/bin/sh
# Regenerates docs/screenshot.png and docs/demo.gif from the real renderer with
# invented traffic. Needs a C++ compiler, Python 3 with Pillow (set PYTHON
# to choose the interpreter), and the libraries fetched by
# `pio pkg install -e cyd-ili9341`.
set -eu
cd "$(dirname "$0")/../.."
libs=.pio/libdeps/cyd-ili9341
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"${CXX:-c++}" -std=c++11 -O2 -Itools/screenshot -Iinclude -I"$libs/TFT_eSPI" \
  -I"$libs/ArduinoJson/src" tools/screenshot/main.cpp src/radar_renderer.cpp \
  src/radar_core.cpp -o "$tmp/render"
"$tmp/render" > "$tmp/frames.rgb"
mkdir -p docs
"${PYTHON:-python3}" - "$tmp/frames.rgb" <<'PY'
import sys
from PIL import Image
W, H = 320, 240
data = open(sys.argv[1], "rb").read()
size = W * H * 3
frames = [Image.frombytes("RGB", (W, H), data[i:i + size]) for i in range(0, len(data), size)]
frames[58].resize((W * 3, H * 3), Image.NEAREST).save("docs/screenshot.png", optimize=True)
gif = [f.resize((W * 2, H * 2), Image.NEAREST).quantize(32, dither=Image.Dither.NONE) for f in frames]
gif[0].save("docs/demo.gif", save_all=True, append_images=gif[1:], duration=100, loop=0, optimize=True)
PY
