# Contributing

## Build and test requirements

- **PlatformIO Core 6.x** (`pio`) with the `espressif32` platform and Arduino
  framework. Library versions are pinned in `platformio.ini` — do not bump them
  casually, and never assume a registry version matches a GitHub tag.
- **A C++11 compiler** on the host for the portable tests. The `radar_core` and
  feed/URL helpers are Arduino-free by design so they can be tested on a laptop.

## Tests

Portable logic (geometry, feed freshness, trails, URL handling, JSON validation)
is host-testable and should be developed test-first:

```bash
tests/run_core.sh
```

Add regression tests for any defect. Keep Arduino I/O and rendering isolated from
the tested logic.

## Build matrix

Every change should pass:

```bash
tests/run_core.sh        # host tests
pio run -e cyd-ili9341   # ILI9341 profile
pio run -e cyd-st7789    # ST7789 profile
```

Device behavior (LCD visibility, touch, Wi-Fi, live feed) is verified by actual
observation, never by a successful compile or flash. State those separately.

## Documentation images

`tools/screenshot/render.sh` regenerates the images in `docs/` by running the real
renderer on your computer with invented traffic. Run it after changing the
display. Do not publish captures of a real receiver: they reveal its location.

## Local-only and privacy

- No hardcoded SSIDs, passwords, receiver addresses, coordinates, feeder IDs, or
  API keys in tracked files. Use generic examples.
- Never commit `.env`, credentials, flash dumps, receiver captures, personal
  research notes, or device photos. Check `.gitignore` before staging.
- Configuration is per-device and lives in NVS. Do not log or return saved
  passwords.

## Scope

This is a local receiver display. Do not add cloud fallback, telemetry, remote
assets, internet enrichment, or an external aircraft API. Optional weather, off
by default, is the only internet request. Do not modify the
receiver container or publish network ports.

## Release hygiene

`tools/release.sh v<version>` builds the release files in `build/release`: one image
per display type, third-party license notices and checksums. Flash the image to a
real board before publishing it, and tag the exact commit it was built from.

Before a public release: scan tracked files for personal configuration, verify
dependency licenses, and confirm the project license with the owner. Do not claim
unsupported boards or untested functionality are verified.
