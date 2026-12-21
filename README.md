# CYD 1090 Plotter (Radar), detail fork

> **This is a fork of [aerocraftlabs/CYD-1090-plotter](https://github.com/aerocraftlabs/CYD-1090-plotter).**
> The radar scope, sweep, trails, feed parser, setup flow, weather and test
> tooling are that project's work, and this README is largely its README.
> See [About this fork](#about-this-fork) for what was added and what has and
> has not been tested.

A small radar scope for the ESP32-2432S028 "Cheap Yellow Display" (CYD). It
draws live aircraft from **your own** dump1090/readsb ADS-B receiver, with a
clock and optional weather beside it. No cloud tracker, account or telemetry.

![CYD 1090 Plotter sweeping over demo traffic](docs/demo.gif)

*Rendered by the project's own display code with invented flights. See
[`tools/screenshot`](tools/screenshot).*

## About this fork

Added on top of upstream v0.1.0:

- A **detail ring** and panel for the nearest aircraft, with an optional
  **lookup proxy** for airline, route, type, registration and owner.
- **Altitude colors** and **aircraft shapes** by ADS-B category.
- A **settings page** on the home network, so nothing needs retyping.
- **Color themes**, a **time zone** setting with daylight-saving rules, closer
  **5 / 10 / 20 nm** ranges, and hiding aircraft on the ground.

Tested on a 2.8" ESP32-2432S028 with two USB ports and an ILI9341 panel, fed by
a PiAware (SkyAware 11.1) receiver. See [What has been tested](#what-has-been-tested)
for the parts that have not been run on hardware.

## Screens

| | |
|---|---|
| ![Scope with a light aircraft inside the detail ring](docs/screenshot.png) | ![Detail panel for an airline flight](docs/detail-airline.png) |
| A light aircraft inside the detail ring: owner, type, registration, altitude, speed and distance. Aircraft are colored by altitude and shaped by category. | An airline flight with the lookup proxy running: airline, route, type and registration. |

![The five color themes](docs/themes.png)

*Green, amber, blue, white and red (night). Altitude colors stay the same in
every theme.*

![Settings page](docs/settings-page.png)

*The settings page, served by the board on the home network. First-time setup
shows the same form with Wi-Fi name and password fields added at the top.*

*The scope images are rendered by the display code with invented flights; the
settings page is a browser capture of the page a real board served, with the
receiver address replaced by an example.*

## Features

- North-up scope centered on your receiver, with a green sweep and afterglow.
- Aircraft pointers that follow ground track, callsigns, and ~2 minute trails.
- Ranges of **5 / 10 / 20 / 30 / 50 / 100 / 150 nm**; tap the screen or press BOOT
  to change.
- **Detail ring**: the nearest aircraft inside a distance you choose gets its
  callsign, altitude, speed and distance shown in the left panel. With the
  optional lookup proxy it also shows airline, route, type and registration.
- Aircraft on the ground are hidden (can be turned off in settings).
- **Altitude colors** (optional): orange below 3,000 ft, yellow to 6,000, green
  to 10,000, cyan to 20,000, blue to 30,000, purple above.
- **Shapes** from the ADS-B category: light aircraft, airliner, heavy,
  rotorcraft (a circle with a tail), and a plain dart when the type is unknown.
- Large 12-hour clock and date, taken from the receiver (no NTP), with a time
  zone setting that follows daylight saving.
- Color themes: green, amber, blue, white, red (night).
- Optional local weather: temperature, conditions, high/low and wind.
- Setup from a phone browser, and a settings page on your network afterwards.
  No SD card or code editing needed.
- 180° flip for mounting either way up.

This is a display toy. **Do not use it for navigation or safety.**

## What you need

- An **ESP32-2432S028** board (2.8" 320×240, resistive touch).
- An ADS-B receiver on your network (see the next section).
- A USB data cable and a computer with [PlatformIO](https://platformio.org/).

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

Upstream tested the first one; this fork was tested with PiAware, where
`http://<host>/skyaware/data/aircraft.json` also works. The others use the same
file format; their URLs come from each project's documentation or web server
configuration. With Docker, use whichever host port you mapped.

**Starting from nothing with PiAware.** FlightAware's
[PiAware build guide](https://www.flightaware.com/adsb/piaware/build) covers it:
write their SD card image, boot a Raspberry Pi with an RTL-SDR dongle and a
1090 MHz antenna attached, and claim the receiver on your FlightAware account.
Its local map (SkyAware) is then at `http://<pi address>/skyaware/`, and the
aircraft file this project reads is at
`http://<pi address>/skyaware/data/aircraft.json`. With PiAware the receiver
location normally comes from the site location set on your FlightAware stats
page, so set it there.

Open the URL in a browser before going further. You should see text containing
`"aircraft"`. Then change `aircraft.json` to `receiver.json` and check that `lat`
and `lon` are there and correct: **the scope centers on them, and weather uses
them.** Set them in the receiver software, not on this device. In the first
container above they are `HTML_SITE_LAT` and `HTML_SITE_LON`, and if left unset
they default to a point in Italy.

## Which display do you have?

The board is sold with two different display controllers. Pick the matching
build profile; if the screen stays white or the colors look wrong, try the other.

| Controller | Usually found on | Build profile |
|---|---|---|
| ILI9341 | Older boards with one USB port | `cyd-ili9341` |
| ST7789 | Newer boards with two USB ports (USB-C and micro) | `cyd-st7789` |

The port count is only a hint: the two-USB board this fork was tested on has an
ILI9341 panel and showed a white screen with the ST7789 build.

## Build and flash

This fork has no ready-made firmware files. The
[upstream releases](https://github.com/aerocraftlabs/CYD-1090-plotter/releases)
are the original firmware, without this fork's features.

You need [PlatformIO](https://platformio.org/) 6.x. From a copy of this
repository, with the profile for your display:

```bash
pio run -e cyd-ili9341 -t upload
```

Flashing this way keeps the saved settings.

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
   - **Detail distance** and **Lookup proxy URL**: see
     [Aircraft details](#aircraft-details).
   - **Color** theme and **Color each aircraft by altitude**.
   - **Time zone**. Pick one from the list and the clock follows daylight
     saving. With "Fixed UTC offset", the **UTC offset** in hours is used
     instead (or the weather data's offset when weather is on).
   - **Hide aircraft on the ground**, **Enable touchscreen** and
     **Flip screen 180°**, as you like.
   - **Show weather**: tick this to turn weather on. See below.
4. Save. The board restarts and connects.

Everything except the Wi-Fi name and password can be changed later on the
[settings page](#settings-page).

### Turning on weather

Weather is off until you tick **Show weather** on the setup page. There is no API
key, account or location to enter: it uses the `lat` and `lon` from your
receiver. Tick **Metric units** for °C and km/h instead of °F and mph (this also
shows the detail distance in km).

The first reading appears under the date a few seconds after the aircraft feed
connects. To turn weather on or off later, use the [settings page](#settings-page).
[Weather](#weather) explains exactly what is sent and how often.

### Good to know

The setup network is open and unencrypted, so run setup somewhere you trust.
When you open it from the radar
(hold BOOT), it closes after 10 minutes. On a new board it stays available until
you save.

## Settings page

Once the board is on your Wi-Fi, open `http://cydradar.local/` or the address
shown at the bottom left of the screen. It is the setup form without the Wi-Fi
name and password. Detail distance, colors, time zone, weather, units and the
ground filter apply immediately; changing a URL, the flip or the touch option
restarts the board.

**The page has no password**, so anyone on your network can change these
settings. It never shows or changes the Wi-Fi password.

## Aircraft details

Two fields control this:

- **Detail distance** in miles (default 3, 0 turns it off). It is drawn as a
  dotted ring. The nearest aircraft inside it is bracketed on the scope and
  described in the left panel in place of the weather, at any altitude.
- **Lookup proxy URL** (optional), for example `http://192.168.0.10:8091`.

The board has no spare memory for HTTPS, so airline and route come from a small
proxy on your LAN, `tools/lookup_proxy/lookup_proxy.py`. It needs only Python 3,
asks [adsbdb.com](https://www.adsbdb.com) and then [hexdb.io](https://hexdb.io)
(both free, no key) and caches the answers. Each aircraft is looked up once,
when it first enters the ring.

### Setting up the lookup proxy

It runs on any always-on Linux box on your network with Python 3 and systemd;
the Pi running PiAware is the obvious place. It does not touch the receiver
software. It listens on port 8091 and runs as an unprivileged user.

1. Copy the two files to the Pi, from this repository on your computer:

   ```
   scp tools/lookup_proxy/lookup_proxy.py tools/lookup_proxy/cyd-radar-lookup.service pi@<pi address>:/tmp/
   ```

2. On the Pi, install and start it:

   ```
   sudo install -d /opt/cyd-radar
   sudo install -m 644 /tmp/lookup_proxy.py /opt/cyd-radar/
   sudo install -m 644 /tmp/cyd-radar-lookup.service /etc/systemd/system/
   sudo systemctl daemon-reload
   sudo systemctl enable --now cyd-radar-lookup
   ```

3. Check it, still on the Pi. You should get a line of JSON with a type and
   registration (use a hex code and callsign from your own map):

   ```
   curl "http://localhost:8091/lookup?hex=a2b196&cs=UAL2818"
   ```

4. On the board's [settings page](#settings-page), set **Lookup proxy URL** to
   `http://<pi address>:8091` and save. The board restarts.

`sudo journalctl -u cyd-radar-lookup -f` shows each request as the board makes
it. To remove it: `sudo systemctl disable --now cyd-radar-lookup`, then delete
the service file and `/opt/cyd-radar`. The port and upstream address can be
changed by adding `Environment=LOOKUP_PORT=...` or
`Environment=LOOKUP_UPSTREAM=...` to the `[Service]` section of the service file.

### What to expect from the data

- **Type, registration and owner** come from the airframe's hex code, so they
  do not depend on which flight it is operating. adsbdb is asked first, then
  hexdb.io, which knows many light aircraft adsbdb does not.
- **Routes are matched by callsign and are often out of date.** On the first
  day of use, most airline flights over New Mexico came back with routes
  nowhere near it. So the proxy checks each route against the receiver's
  location: it is shown only if the great circle between the two airports
  passes within 100 nm of the receiver (or 15% of the route's length, if more).
  Three sources are tried in turn: Virtual Radar Server's
  [standing data](https://github.com/vradarserver/standing-data) (which lists
  multi-leg routes; the leg that passes the receiver is shown), then adsbdb,
  then hexdb.io. If none has a believable route, none is shown rather than a
  wrong one. A route that passes this check can still be wrong.
- **Airline name** is the airframe's operator when its code matches the
  callsign, otherwise the callsign's airline, otherwise the owner.
- General-aviation aircraft have no route; the panel shows the owner.

The proxy finds the receiver's location from the receiver's own
`receiver.json` on the same machine. If it runs elsewhere, set
`LOOKUP_LAT` and `LOOKUP_LON`, or `LOOKUP_RECEIVER` to that file's address.
It sends each aircraft's hex code and callsign to adsbdb.com and hexdb.io,
nothing else. For the standing data it downloads one file per airline from
GitHub, which reveals the airline but not the flight.

### The flight actually in the air (FlightAware AeroAPI)

The free sources only know what a callsign usually flies. FlightAware's
[AeroAPI](https://www.flightaware.com/commercial/aeroapi/) knows the flight in
the air now. It needs your own key and is charged per request. To use it, add
your key to the service and restart it:

```
sudo systemctl edit cyd-radar-lookup
```

and enter:

```
[Service]
Environment=AEROAPI_KEY=your-key-here
```

then `sudo systemctl restart cyd-radar-lookup`. The proxy then asks AeroAPI
first for airline callsigns (three letters and a number), once per flight
entering the ring, cached for six hours. The key stays on the Pi and never goes
near the board. **This path has only been tested against a made-up reply in
AeroAPI's documented format, not the real service.**

### Using another data source

To use a different lookup service, change `aircraft()` and `route()` in
`lookup_proxy.py` and keep the reply's six keys (`airline`, `origin`, `dest`,
`type`, `reg`, `owner`). `python3 tools/lookup_proxy/test_lookup_proxy.py` runs
the proxy's tests without touching the network.

The same approach would work for the aircraft feed itself. The board reads any
plain-HTTP address that serves `aircraft.json` and `receiver.json` in
dump1090's format, so a small adapter on your network could present a public
ADS-B API (with its key) in that shape. That adapter is not included here.

## Controls

| Action | Result |
|---|---|
| Tap the screen, or press BOOT briefly | Next range |
| Hold BOOT for 3 seconds, then release | Reopen setup |

The setup form never shows the saved password, so type it again if you reopen
setup. The [settings page](#settings-page) avoids that.

## Troubleshooting

| On screen | Meaning |
|---|---|
| `CONNECTING` | Not on Wi-Fi. Check the name, password and that it is 2.4 GHz. |
| `NO FEED` | The aircraft URL is not answering, or has stopped updating. |
| `NO CENTER` | `receiver.json` has no location. Set latitude and longitude in your receiver software. |
| `NO WX` | No weather reading in the last hour. The board needs internet access for weather. |
| `LIVE`, no aircraft | Nothing in range right now. Try a longer range. |
| Details show but no airline or route | The lookup proxy is not set, not reachable, or does not know the flight. Check the serial log for `lookup ... failed`. |

To change the Wi-Fi network, let the board start normally and then hold BOOT for
3 seconds. Do not hold BOOT while powering on: that starts the ESP32's flashing
mode and the screen stays blank until you reset it.

## Privacy

Aircraft data stays on your network. The only internet request the board can make
is for weather, which is **off by default**. If you run the optional lookup
proxy, that proxy (not the board) sends the hex code and callsign of each
aircraft entering the detail ring to adsbdb.com and hexdb.io (and to FlightAware
if you add an AeroAPI key). Wi-Fi credentials are stored on the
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

This fork, on a 2.8" ESP32-2432S028 (two USB ports, ILI9341 panel) fed by
PiAware / SkyAware 11.1:

| Item | Status |
|---|---|
| `cyd-ili9341` build | Display, touch, Wi-Fi and live feed work |
| First-time setup and the settings page | Work |
| Detail ring and panel, altitude colors, shapes | Work with live traffic |
| All five color themes | Work |
| Time zone | US Mountain checked on the board; rules covered by a host test |
| `cyd-st7789` build | Compiles; **not tested on an ST7789 board with this fork's changes** |
| Lookup proxy | Runs on the PiAware Pi (Raspberry Pi OS, Python 3.13) against live adsbdb and hexdb.io; the board's lookups reach it |
| Lookup proxy with AeroAPI | Offline test only; **not tested against the real service** |
| Airline and route lines in the panel | Rendered on the host; **not yet confirmed on the board's screen** |
| Weather with this fork's changes | **Not re-tested** |
| Busy feeds | Host test parses 130 aircraft in the 32 KB budget; more than fit are dropped, nearest kept. **Not tested on hardware** |

Upstream (before this fork's changes) reported the ST7789 two-USB board working
with display, touch, Wi-Fi, live feed and weather, against one fr24feed/PiAware
container.

Reports from other boards and receivers are welcome.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for tests and project scope, and
[FEATURE_REQUESTS.md](FEATURE_REQUESTS.md) for ideas.

## Credits

- [aerocraftlabs/CYD-1090-plotter](https://github.com/aerocraftlabs/CYD-1090-plotter),
  the project this is forked from.
- [adsbdb](https://www.adsbdb.com), [hexdb.io](https://hexdb.io) and Virtual
  Radar Server's [standing data](https://github.com/vradarserver/standing-data)
  for aircraft and route data.
- [Open-Meteo](https://open-meteo.com/) for weather.
- TFT_eSPI, ArduinoJson and XPT2046_Bitbang_Slim.

## License

[GNU General Public License v3.0](LICENSE), the same as upstream. This fork's
changes are listed in [CHANGELOG.md](CHANGELOG.md). You can use, change and share this
project, including commercially; if you distribute it or firmware built from it,
you must provide the source under the same license. The touch library it uses,
XPT2046_Bitbang_Slim, is also GPL-3.0. Open-Meteo's free weather service has its
own non-commercial terms.
