#!/usr/bin/env python3
"""Lookup proxy for the CYD radar. Runs on the receiver (or any LAN box).

The CYD has no spare RAM for TLS, so it asks this over plain HTTP:
    GET /lookup?hex=a1b2c3&cs=SWA1407
and gets back a small flat JSON object (any key may be absent):
    {"airline","origin","dest","type","reg","owner"}
Data comes from adsbdb.com (free, no key). Standard library only.
"""
import json
import os
import re
import time
import urllib.error
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

PORT = int(os.environ.get("LOOKUP_PORT", "8091"))
UPSTREAM = os.environ.get("LOOKUP_UPSTREAM", "https://api.adsbdb.com/v0")
AIRCRAFT_TTL = 7 * 86400  # an airframe's type and owner rarely change
ROUTE_TTL = 6 * 3600      # a callsign's route can change between flights
MISS_TTL = 3600           # unknown upstream: do not ask again for an hour
MAX_CACHE = 2000

HEX = re.compile(r"^[0-9a-fA-F]{6}$")
CALLSIGN = re.compile(r"^[A-Za-z0-9]{2,8}$")
# Trimmed so the name fits the 98-pixel panel: "Southwest Airlines" -> "Southwest".
NOISE = re.compile(r"\b(air ?lines?|airways|co\.?|inc\.?|llc|ltd\.?|corp(oration)?\.?)\s*$", re.I)

cache = {}  # (kind, key) -> (expires, value or None)


def upstream(kind, key, ttl):
    """Returns the adsbdb response object, or None if unknown or unreachable."""
    hit = cache.get((kind, key))
    if hit and hit[0] > time.time():
        return hit[1]
    value, keep = None, MISS_TTL
    try:
        req = urllib.request.Request(f"{UPSTREAM}/{kind}/{key}",
                                     headers={"User-Agent": "cyd-radar-lookup/1"})
        with urllib.request.urlopen(req, timeout=6) as r:
            value, keep = json.load(r).get("response"), ttl
    except urllib.error.HTTPError as e:
        if e.code != 404:  # 404 is "unknown"; anything else, retry soon
            keep = 60
    except (OSError, ValueError):
        keep = 60
    if len(cache) >= MAX_CACHE:
        cache.clear()
    cache[(kind, key)] = (time.time() + keep, value)
    return value


def short(name):
    name = (name or "").strip()
    for _ in range(2):  # "Acme Aviation Co. Inc" loses both suffixes
        name = NOISE.sub("", name).strip(" ,")
    return name


def lookup(hex_id, callsign):
    out = {}
    plane = (upstream("aircraft", hex_id.lower(), AIRCRAFT_TTL) or {}).get("aircraft") or {}
    out["type"] = plane.get("icao_type") or ""
    out["reg"] = plane.get("registration") or ""
    out["owner"] = short(plane.get("registered_owner"))
    # A callsign that is just the registration (general aviation) has no route.
    if callsign and callsign.upper() != out["reg"].replace("-", "").upper():
        route = (upstream("callsign", callsign.upper(), ROUTE_TTL) or {}).get("flightroute") or {}
        out["airline"] = short((route.get("airline") or {}).get("name"))
        out["origin"] = (route.get("origin") or {}).get("iata_code") or ""
        out["dest"] = (route.get("destination") or {}).get("iata_code") or ""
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
    print(f"lookup proxy on :{PORT}, upstream {UPSTREAM}", flush=True)
    ThreadingHTTPServer(("", PORT), Handler).serve_forever()
