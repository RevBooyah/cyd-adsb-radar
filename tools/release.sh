#!/usr/bin/env bash
# Build one flashable image per display type, plus license notices and checksums,
# in build/release.
# Usage: tools/release.sh v0.1.0
set -euo pipefail
cd "$(dirname "$0")/.."
version="${1:?usage: tools/release.sh <version>}"
pio="${PIO:-pio}"
packages="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages"
out="build/release"
mkdir -p "$out"

files=()
for display in st7789 ili9341; do
  env="cyd-$display"
  dir=".pio/build/$env"
  name="cyd-1090-plotter-$version-$display.bin"
  "$pio" run -e "$env" -t clean
  "$pio" run -e "$env"
  "$pio" pkg exec -p tool-esptoolpy -- esptool.py --chip esp32 merge_bin \
    -o "$out/$name" --flash_mode dio --flash_freq 40m --flash_size 4MB \
    0x1000 "$dir/bootloader.bin" \
    0x8000 "$dir/partitions.bin" \
    0xe000 "$packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" \
    0x10000 "$dir/firmware.bin"
  if LC_ALL=C grep -aqF "$HOME" "$out/$name"; then
    echo "error: $name contains your home folder path" >&2
    exit 1
  fi
  files+=("$name")
done

# The libraries' licenses ask for their notices to travel with the binary.
notices="THIRD_PARTY_LICENSES.txt"
libs=".pio/libdeps/cyd-st7789"
{
  echo "CYD 1090 Plotter $version is licensed under GPL-3.0. Source code:"
  echo "https://github.com/aerocraftlabs/CYD-1090-plotter/tree/$version"
  echo
  echo "The firmware also contains Arduino core for the ESP32 (LGPL-2.1-or-later,"
  echo "https://github.com/espressif/arduino-esp32) and ESP-IDF (Apache-2.0,"
  echo "https://github.com/espressif/esp-idf), plus these libraries:"
  for license in "$libs"/{TFT_eSPI/license.txt,ArduinoJson/LICENSE.txt,XPT2046_Bitbang_Slim/LICENSE}; do
    printf '\n\n===== %s =====\n\n' "$(basename "$(dirname "$license")")"
    cat "$license"
  done
} > "$out/$notices"
files+=("$notices")

(cd "$out" && shasum -a 256 "${files[@]}" | tee SHA256SUMS.txt)
