# Changelog

All notable user-facing changes to this project are documented here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- Detail ring: configurable distance (miles); the nearest aircraft inside it is
  bracketed and described in the left panel (callsign, altitude, speed, distance).
- Optional LAN lookup proxy (`tools/lookup_proxy`) adding airline, route, type,
  registration and owner from adsbdb.com.
- Feed parser reads `alt_baro` and `gs`; aircraft on the ground are hidden by
  default (setup option).

- Settings page on the home network (`http://cydradar.local/`), so options can
  be changed without setup mode or retyping the Wi-Fi password.
- Color themes: green, amber, blue, white, red (night).
- Time zone setting with daylight-saving rules, no internet needed.
- Lookup proxy: hexdb.io as a second source, routes checked against the
  receiver's location and dropped when implausible, airline name taken from the
  airframe's operator when it matches the callsign, optional AeroAPI key.
- Lookup proxy: Virtual Radar Server standing data as the first route source,
  including multi-leg routes.
- Aircraft colored by altitude (optional) and drawn in a shape that follows
  the ADS-B emitter category.

### Fixed

- Random restarts: the aircraft feed was read with a call that waits without
  yielding, so a stalled or cut-off download starved the idle task and the task
  watchdog restarted the board. The reader now waits with a delay and stops at
  the end of the body.

### Changed

- Added 5 / 10 / 20 nm ranges ahead of 30 / 50 / 100 / 150; the default is now 10.
- `tools/screenshot` renders a 10 nm demo scene showing the detail panel.

## [0.1.0] - 2026-12-17

First public release.

### Added

- Portable, host-testable radar data core (`radar_core`) with bounded target and
  trail storage, receiver-centered projection, and stale-position handling.
- Feed JSON parser for dump1090/readsb `aircraft.json` with malformed/nonfinite
  value rejection.
- Cinematic radar renderer: green sweep with afterglow, rings, crosshairs,
  ground-track-oriented aircraft pointers, callsign labels, and fading trails.
- ILI9341 and ST7789 PlatformIO build profiles.
- First-boot browser provisioning (Wi-Fi + aircraft JSON URL) stored in NVS.
- Application layer: NVS settings, HTTP fetch task on a separate core, and BOOT
  button handling (short = cycle range, long = re-provision).
- Recovery: BOOT button re-enters setup without a touchscreen or SD card.
- Resistive touch (XPT2046, bitbang on the CYD's separate SPI bus): tap to cycle
  range, with a provisioning toggle to disable.
- Local time (HH:MM) and date shown on the scope, derived from the receiver's
  `now` timestamp plus a configurable UTC offset (no NTP).
- 180° screen flip option (landscape) for mounting orientation.

- Optional weather (Open-Meteo, off by default) below the clock: current
  temperature and condition, today's high/low, and wind, for the receiver's
  location. With weather on, the clock follows daylight saving using the
  location's offset from the weather data.

- Ready-made firmware files for both display types, and `tools/release.sh` to
  build them. Firmware no longer contains the builder's home folder path.
- GPL-3.0 license.
- README demo image, and a tool that renders it from the real display code.

### Fixed

- Busy receivers: `aircraft.json` is now read as a stream, so files over 16 KB no
  longer show `NO FEED`. Above 48 aircraft, the nearest ones are kept.
- Saving setup for a Wi-Fi network with no password no longer fails.
- Reopening setup and letting it time out no longer leaves Wi-Fi off.
- On a new board, the setup network no longer disappears after 10 minutes while
  the screen still says to join it.

### Changed

- The scope now sits flush right; a left panel shows a larger, brighter
  12-hour clock with AM/PM, and the date. The range label moved into that panel and the E/W markers
  moved just inside the outer ring.
- Touch responds on press instead of release, ignores brief contact flicker,
  and no longer drops long presses. A range change (touch or BOOT) shows the
  new range in large text for 1.5 s, and is saved 3 s after the last change
  instead of on every press.
- Range rings, crosshairs and bezel ticks are brighter (still well below the
  sweep) so they read on the panel.

- Aircraft trails now reach back ~2 minutes instead of ~1 minute, and fade over
  a slightly brighter green range so the older end stays visible without
  competing with the aircraft pointers.
- Range presets changed from 30/75/150 nm to 30/50/100/150 nm.
- Sweep redrawn as a bright beam with a true temporal fade (past beam positions
  decay over successive frames) instead of a static gradient, and slowed to ~12 s
  per revolution.

### Verified on device

- LCD visibility (ST7789, dual-USB v3 board), Wi-Fi provisioning, live feed, and
  touch-to-cycle-range all confirmed working on the development board.
