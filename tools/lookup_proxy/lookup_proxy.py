#!/usr/bin/env python3
"""Lookup proxy for the CYD radar. Runs on the receiver (or any LAN box).

The CYD has no spare RAM for TLS, so it asks this over plain HTTP:
    GET /lookup?hex=a1b2c3&cs=SWA1407
and gets back a small flat JSON object (any key may be absent):
    {"airline","origin","dest","type","reg","owner"}

Aircraft come from adsbdb.com, then hexdb.io for the ones adsbdb does not know.
Routes come from Virtual Radar Server's standing data, then adsbdb, then
hexdb.io, and one is only passed on if it could plausibly fly past the
receiver; a stale route is dropped, not shown. With
AEROAPI_KEY set, FlightAware AeroAPI is asked first for the flight actually in
the air (metered: one request per airline flight entering the ring).
Standard library only.
"""
import csv
import io
import json
import math
import os
import re
import time
import urllib.error
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

PORT = int(os.environ.get("LOOKUP_PORT", "8091"))
ADSBDB = os.environ.get("LOOKUP_UPSTREAM", "https://api.adsbdb.com/v0")
HEXDB = os.environ.get("LOOKUP_HEXDB", "https://hexdb.io/api/v2")
VRS = os.environ.get("LOOKUP_VRS",
                     "https://raw.githubusercontent.com/vradarserver/standing-data/main")
AEROAPI = os.environ.get("LOOKUP_AEROAPI", "https://aeroapi.flightaware.com/aeroapi")
AEROAPI_KEY = os.environ.get("AEROAPI_KEY", "")
# Where this receiver is, for the route check: LOOKUP_LAT/LOOKUP_LON, or the
# first of these that answers. Without a location every route is passed on.
RECEIVER_URLS = [u for u in os.environ.get("LOOKUP_RECEIVER", "").split(",") if u] or [
    "http://localhost/skyaware/data/receiver.json",
    "http://localhost:8080/data/receiver.json",
    "http://localhost/tar1090/data/receiver.json",
]
AIRCRAFT_TTL = 7 * 86400  # an airframe's type and owner rarely change
ROUTE_TTL = 6 * 3600      # a callsign's route can change between flights
MISS_TTL = 3600           # unknown upstream: do not ask again for an hour
MAX_CACHE = 2000

HEX = re.compile(r"^[0-9a-fA-F]{6}$")
CALLSIGN = re.compile(r"^[A-Za-z0-9]{2,8}$")
AIRLINE_FLIGHT = re.compile(r"^[A-Z]{3}\d")  # ICAO airline code, then a number
# Trimmed so the name fits the 98-pixel panel: "Southwest Airlines" -> "Southwest".
NOISE = re.compile(r"\b(air ?lines?|airways|co\.?|inc\.?|llc|ltd\.?|corp(oration)?\.?)\s*$", re.I)

cache = {}  # url -> (expires, parsed reply or None)


def rows(key):
    """Parser for a CSV reply: a dict of its rows by the column named key."""
    def parse(reply):
        text = io.TextIOWrapper(reply, encoding="utf-8-sig", newline="")
        return {row[key]: row for row in csv.DictReader(text) if row.get(key)}
    return parse


def fetch(url, ttl, headers=None, parse=json.load):
    """Returns the parsed reply from url, or None if unknown or unreachable."""
    hit = cache.get(url)
    if hit and hit[0] > time.time():
        return hit[1]
    value, keep = None, MISS_TTL
    try:
        req = urllib.request.Request(url, headers={"User-Agent": "cyd-radar-lookup/2",
                                                   **(headers or {})})
        with urllib.request.urlopen(req, timeout=6) as r:
            value, keep = parse(r), ttl
    except urllib.error.HTTPError as e:
        if e.code != 404:  # 404 is "unknown"; anything else, retry soon
            keep = 60
    except (OSError, ValueError, csv.Error):
        keep = 60
    if len(cache) >= MAX_CACHE:
        cache.clear()
    cache[url] = (time.time() + keep, value)
    return value


def short(name):
    name = (name or "").strip()
    for _ in range(2):  # "United Airlines Inc" loses both suffixes
        name = NOISE.sub("", name).strip(" ,")
    return name


def receiver():
    """(lat, lon) of the receiver, or None."""
    try:
        return float(os.environ["LOOKUP_LAT"]), float(os.environ["LOOKUP_LON"])
    except (KeyError, ValueError):
        pass
    for url in RECEIVER_URLS:
        r = fetch(url, 86400) or {}
        if isinstance(r.get("lat"), (int, float)) and isinstance(r.get("lon"), (int, float)):
            return r["lat"], r["lon"]
    return None


def plausible(origin, dest, here):
    """True if a flight from origin to dest could pass near here (all lat, lon).

    Near means within 100 nm, or 15% of the route's length if that is more, of
    the great circle between the two airports, and not beyond either end.
    """
    if not (origin and dest and here):
        return True

    def vec(p):
        lat, lon = math.radians(p[0]), math.radians(p[1])
        return math.cos(lat) * math.cos(lon), math.cos(lat) * math.sin(lon), math.sin(lat)

    def angle(a, b):
        return math.acos(max(-1.0, min(1.0, sum(x * y for x, y in zip(a, b)))))

    o, d, h = vec(origin), vec(dest), vec(here)
    nm = 3440.065
    length = angle(o, d) * nm
    slack = max(100.0, 0.15 * length)
    normal = (o[1] * d[2] - o[2] * d[1], o[2] * d[0] - o[0] * d[2], o[0] * d[1] - o[1] * d[0])
    size = math.sqrt(sum(x * x for x in normal))
    if size < 1e-9:  # same airport both ends: a local flight
        return angle(o, h) * nm <= slack
    off_track = abs(math.asin(max(-1.0, min(1.0, sum(x * y for x, y in zip(normal, h)) / size)))) * nm
    return (off_track <= slack and angle(o, h) * nm <= length + slack
            and angle(d, h) * nm <= length + slack)


def aircraft(hex_id):
    """type, reg, owner and the operator's ICAO code, from the first source that knows it."""
    a = (fetch(f"{ADSBDB}/aircraft/{hex_id}", AIRCRAFT_TTL) or {}).get("response")
    a = a.get("aircraft") if isinstance(a, dict) else None
    if a:
        return {"type": a.get("icao_type") or "", "reg": a.get("registration") or "",
                "owner": a.get("registered_owner") or "",
                "operator": a.get("registered_owner_operator_flag_code") or ""}
    a = fetch(f"{HEXDB}/aircraft/{hex_id}", AIRCRAFT_TTL)
    if isinstance(a, dict) and a.get("registration"):
        return {"type": a.get("icao_type_code") or "", "reg": a.get("registration") or "",
                "owner": a.get("registered_owner") or "",
                "operator": a.get("operator_flag_code") or ""}
    return {}


def airport(a, code, lat, lon):
    a = a or {}
    place = (a[lat], a[lon]) if isinstance(a.get(lat), (int, float)) and \
        isinstance(a.get(lon), (int, float)) else None
    return a.get(code) or "", place


def vrs_route(callsign, here):
    """Virtual Radar Server standing data: one file of routes per airline, one
    of airports per two-letter prefix. A route can have several legs
    (KPDX-KSFO-KABQ); the first leg that passes the receiver is the answer."""
    codes = (fetch(f"{VRS}/routes/schema-01/{callsign[0]}/{callsign[:3]}-all.csv",
                   86400, parse=rows("Callsign")) or {}).get(callsign, {}).get("AirportCodes", "")
    stops = []
    for code in codes.split("-"):
        a = (fetch(f"{VRS}/airports/schema-01/{code[:1]}/{code[:2]}.csv", 30 * 86400,
                   parse=rows("Code")) or {}).get(code) if len(code) >= 2 else None
        try:
            stops.append((a.get("IATA") or code, (float(a["Latitude"]), float(a["Longitude"]))))
        except (AttributeError, KeyError, TypeError, ValueError):
            stops.append(None)  # unknown airport: its legs cannot be checked
    for a, b in zip(stops, stops[1:]):
        if a and b and (not here or plausible(a[1], b[1], here)):
            return {"airline": "", "origin": a[0], "dest": b[0]}
    return {}


def route(callsign, here):
    """airline, origin and dest for a callsign, or {} if none is believable."""
    if AEROAPI_KEY and AIRLINE_FLIGHT.match(callsign):
        flights = (fetch(f"{AEROAPI}/flights/{callsign}", ROUTE_TTL,
                         {"x-apikey": AEROAPI_KEY}) or {}).get("flights") or []
        for f in flights:  # the one in the air: has taken off, has not landed
            if f.get("actual_off") and not f.get("actual_on"):
                return {"airline": "",
                        "origin": (f.get("origin") or {}).get("code_iata") or "",
                        "dest": (f.get("destination") or {}).get("code_iata") or ""}
    if AIRLINE_FLIGHT.match(callsign):
        found = vrs_route(callsign, here)
        if found:
            return found
    r = (fetch(f"{ADSBDB}/callsign/{callsign}", ROUTE_TTL) or {}).get("response")
    r = r.get("flightroute") if isinstance(r, dict) else None
    if r:
        origin, o = airport(r.get("origin"), "iata_code", "latitude", "longitude")
        dest, d = airport(r.get("destination"), "iata_code", "latitude", "longitude")
        if origin and dest and plausible(o, d, here):
            return {"airline": (r.get("airline") or {}).get("name") or "",
                    "origin": origin, "dest": dest}
    r = fetch(f"{HEXDB}/routes/{callsign}", ROUTE_TTL)
    if isinstance(r, dict):
        origin, o = airport(r.get("origin"), "iata", "latitude", "longitude")
        dest, d = airport(r.get("destination"), "iata", "latitude", "longitude")
        if origin and dest and plausible(o, d, here):
            return {"airline": "", "origin": origin, "dest": dest}
    return {}


def lookup(hex_id, callsign):
    callsign = callsign.upper()
    plane = aircraft(hex_id.lower())
    out = {"type": plane.get("type", ""), "reg": plane.get("reg", ""),
           "owner": short(plane.get("owner"))}
    # A callsign that is just the registration (general aviation) has no route.
    if callsign and callsign != out["reg"].replace("-", "").upper():
        found = route(callsign, receiver())
        out["origin"], out["dest"] = found.get("origin", ""), found.get("dest", "")
        # The airframe's operator is the better name when it is the airline
        # flying this callsign; the callsign's own airline entry can be wrong.
        if plane.get("operator") and callsign.startswith(plane["operator"].upper()):
            out["airline"] = out["owner"]
        else:
            out["airline"] = short(found.get("airline")) or \
                (out["owner"] if AIRLINE_FLIGHT.match(callsign) else "")
    return {k: v for k, v in out.items() if v}


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        url = urlparse(self.path)
        q = parse_qs(url.query)
        hex_id, callsign = q.get("hex", [""])[0], q.get("cs", [""])[0]
        if url.path.rstrip("/") != "/lookup" or not HEX.match(hex_id) or \
                (callsign and not CALLSIGN.match(callsign)):
            self.send_error(400)
            return
        body = json.dumps(lookup(hex_id, callsign)).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, fmt, *args):  # one short line per request
        print(self.address_string(), fmt % args, flush=True)


if __name__ == "__main__":
    print(f"lookup proxy on :{PORT}; receiver at {receiver()}; "
          f"AeroAPI {'on' if AEROAPI_KEY else 'off'}", flush=True)
    ThreadingHTTPServer(("", PORT), Handler).serve_forever()
