# CYD 1090 Plotter (Radar)

A small radar scope for the ESP32-2432S028 "Cheap Yellow Display" (CYD). It
draws live aircraft from **your own** dump1090/readsb ADS-B receiver, with a
clock and optional weather beside it. No cloud tracker, account or telemetry.

![CYD 1090 Plotter sweeping over demo traffic](docs/demo.gif)

*Rendered by the project's own display code with invented flights. See
[`tools/screenshot`](tools/screenshot).*

## Features

- North-up scope centered on your receiver, with a green sweep and afterglow.
- Aircraft pointers that follow ground track, callsigns, and ~2 minute trails.
- Ranges of **30 / 50 / 100 / 150 nm**; tap the screen or press BOOT to change.
- Large 12-hour clock and date, taken from the receiver (no NTP).
- Optional local weather: temperature, conditions, high/low and wind.
- Setup from a phone browser. No SD card or code editing needed.
- 180° flip for mounting either way up.

This is a display toy. **Do not use it for navigation or safety.**

## What you need

- An **ESP32-2432S028** board (2.8" 320×240, resistive touch).
- An ADS-B receiver on your network (see the next section).
- A USB data cable and a computer. You can flash a ready-made file or build it
  yourself.

## Getting a receiver

Aircraft broadcast their position on 1090 MHz. To pick that up you need a USB
software-defined radio (RTL-SDR type), a 1090 MHz antenna, and a Raspberry Pi or
other always-on computer running decoder software. The decoder writes the two
files this project reads: `aircraft.json` and `receiver.json`.

**Already sharing data with Flightradar24 or FlightAware?** You may have
everything you need. Find your setup below, or look for a local map page on your
feeder. Your Flightradar24 account and sharing key are not used here, and data
cannot be pulled from the Flightradar24 website or app.

| Receiver software | Aircraft JSON URL to try |
|---|---|
| [docker-fr24feed-piaware-dump1090](https://github.com/Thom-x/docker-fr24feed-piaware-dump1090): one container that feeds Flightradar24, FlightAware and others | `http://<host>:8080/data/aircraft.json` |
| [PiAware / dump1090-fa](https://www.flightaware.com/adsb/piaware/build): FlightAware's Raspberry Pi image | `http://<host>:8080/data/aircraft.json` |
| [readsb](https://github.com/wiedehopf/adsb-scripts/wiki/Automatic-installation-for-readsb) with [tar1090](https://github.com/wiedehopf/tar1090) | `http://<host>/tar1090/data/aircraft.json` |
| [docker-adsb-ultrafeeder](https://github.com/sdr-enthusiasts/docker-adsb-ultrafeeder): readsb and tar1090 in a container | `http://<host>:<mapped port>/data/aircraft.json` |

Only the first one has been tested with this project. The others use the same
file format; their URLs come from each project's documentation or web server
configuration. With Docker, use whichever host port you mapped.

Open the URL in a browser before going further. You should see text containing
`"aircraft"`. Then change `aircraft.json` to `receiver.json` and check that `lat`
and `lon` are there and correct: **the scope centers on them, and weather uses
them.** Set them in the receiver software, not on this device. In the first
container above they are `HTML_SITE_LAT` and `HTML_SITE_LON`, and if left unset
they default to a point in Italy.

## Which display do you have?

The board is sold with two different display controllers. Pick the matching
version; if the screen stays blank or the colors look wrong, try the other one.

| Controller | Usually found on | Release file ends in | Build profile |
|---|---|---|---|
| ILI9341 | Older boards with one USB port | `ili9341.bin` | `cyd-ili9341` |
| ST7789 | Newer boards with two USB ports (USB-C and micro) | `st7789.bin` | `cyd-st7789` |

## Flash a ready-made file

Download the `.bin` for your display from the
[latest release](https://github.com/aerocraftlabs/CYD-1090-plotter/releases).
It is one complete image that goes at address `0x0`. **Flashing it erases the
saved settings**, so you go through [Setup](#setup) again, including after an
update.

**From a browser** (Chrome or Edge on a computer), using
[Espressif's web flasher](https://espressif.github.io/esptool-js/):

1. Plug in the board and close any other program using its serial port.
2. Under **Program**, set the baud rate to `115200`, click **Connect** and choose
   the board's port.
3. Set **Flash Address** to `0x0`, choose the `.bin` file, and click **Program**.
4. When it finishes, press **RST** on the board.

**From a terminal**, using [esptool](https://docs.espressif.com/projects/esptool/):

```bash
pip install esptool
python -m esptool --chip esp32 --baud 115200 write_flash 0x0 <file>.bin
```

If it cannot connect, hold **BOOT**, tap **RST**, release **BOOT**, and try again.

## Build it yourself

You need [PlatformIO](https://platformio.org/) 6.x. From a copy of this
repository:

```bash
pio run -e cyd-st7789 -t upload
```

PlatformIO normally finds the port. If you have several serial devices, add
`--upload-port <port>` (`pio device list` shows them). If the upload cannot
connect, hold **BOOT**, tap **RST**, release **BOOT**, and try again. The upload
speed is set to 115200 because faster speeds were unreliable in testing.

## Setup

1. Power the board. The first time, it opens a Wi-Fi network named
   `CYD-Radar-Setup`.
2. Join it from a phone or laptop and open `http://192.168.4.1`.
3. Fill in the form:
   - **Wi-Fi name and password.** The ESP32 supports 2.4 GHz networks only.
   - **Aircraft JSON URL**, for example
     `http://192.168.0.10:8080/data/aircraft.json`. This is the URL you checked
     above.
   - **UTC offset** in hours, such as `-5`, `0` or `5.5`. It does not follow
     daylight saving, but with weather on the clock does so automatically.
   - **Enable touchscreen** and **Flip screen 180°**, as you like.
   - **Show weather**: tick this to turn weather on. See below.
4. Save. The board restarts and connects.

### Turning on weather

Weather is off until you tick **Show weather** on the setup page. There is no API
key, account or location to enter: it uses the `lat` and `lon` from your
receiver. Tick **Metric weather units** for °C and km/h instead of °F and mph.

The first reading appears under the date a few seconds after the aircraft feed
connects. To turn weather on or off later, hold BOOT for 3 seconds to reopen setup.
[Weather](#weather) explains exactly what is sent and how often.

### Good to know

The setup network is open and unencrypted, so run setup somewhere you trust.
When you open it from the radar
(hold BOOT), it closes after 10 minutes. On a new board it stays available until
you save.

## Controls

| Action | Result |
|---|---|
| Tap the screen, or press BOOT briefly | Next range |
| Hold BOOT for 3 seconds, then release | Reopen setup |

The setup form never shows the saved password, so type it again whenever you
change a setting.

## Troubleshooting

| On screen | Meaning |
|---|---|
| `CONNECTING` | Not on Wi-Fi. Check the name, password and that it is 2.4 GHz. |
| `NO FEED` | The aircraft URL is not answering, or has stopped updating. |
| `NO CENTER` | `receiver.json` has no location. Set latitude and longitude in your receiver software. |
| `NO WX` | No weather reading in the last hour. The board needs internet access for weather. |
| `LIVE`, no aircraft | Nothing in range right now. Try a longer range. |

To change settings, let the board start normally and then hold BOOT for 3
seconds. Do not hold BOOT while powering on: that starts the ESP32's flashing
mode and the screen stays blank until you reset it.

## Privacy

Aircraft data stays on your network. The only internet request the board can make
is for weather, which is **off by default**. Wi-Fi credentials are stored on the
board in unencrypted flash, so erase it before giving it away:
`python -m esptool --chip esp32 erase_flash` or `pio run -e <profile> -t erase`.

## Weather

When **Show weather** is enabled, the device requests
`http://api.open-meteo.com/v1/forecast` every 15 minutes (2 minutes after a
failure) for the receiver location from `receiver.json`, rounded to 0.01°
(about 1 km). No API key or account. Notes:

- It uses plain HTTP to avoid the TLS memory cost on this no-PSRAM ESP32, so
  the rounded location and the response are not encrypted.
- Weather waits until `receiver.json` has given a location; with no receiver
  location there is no weather.
- A reading older than one hour is hidden and the panel shows `NO WX`, so old
  weather never looks current.
- The fetch runs on the network core and does not pause the sweep, but aircraft
  updates wait while it runs (up to about 9 s on a slow connection).

Weather data by [Open-Meteo.com](https://open-meteo.com/)
([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)); its free service is
for non-commercial use.

## Limits

- Feeds must be plain `http://`; HTTPS and IPv6 addresses are not supported.
- Shows up to 48 aircraft, choosing those nearest the receiver.
- Landscape only.

## What has been tested

| Item | Status |
|---|---|
| ST7789 board with two USB ports | Display, touch, Wi-Fi, live feed and weather work |
| ILI9341 boards | Compiles; **not tested on hardware** |
| Receiver software | One fr24feed/PiAware container (`thomx/fr24feed-piaware`) |
| Busy feeds | Simulated 200-aircraft, 110 KB feed works on the ST7789 board |

Reports from other boards and receivers are welcome.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for tests and project scope, and
[FEATURE_REQUESTS.md](FEATURE_REQUESTS.md) for ideas.

## License

[GNU General Public License v3.0](LICENSE). You can use, change and share this
project, including commercially; if you distribute it or firmware built from it,
you must provide the source under the same license. The touch library it uses,
XPT2046_Bitbang_Slim, is also GPL-3.0. Open-Meteo's free weather service has its
own non-commercial terms.
