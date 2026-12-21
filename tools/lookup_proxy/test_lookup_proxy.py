#!/usr/bin/env python3
"""Offline tests for lookup_proxy.py: python3 tools/lookup_proxy/test_lookup_proxy.py"""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
import lookup_proxy as lp

ABQ = (35.04, -106.61)
AP = {"IAD": (38.94, -77.46), "DEN": (39.86, -104.67), "IAH": (29.98, -95.34),
      "LAX": (33.94, -118.41), "CLT": (35.21, -80.94), "YUL": (45.47, -73.74),
      "PDX": (45.59, -122.60), "SFO": (37.62, -122.38), "SAN": (32.73, -117.19),
      "MIA": (25.79, -80.29), "PHX": (33.43, -112.01), "YYZ": (43.68, -79.63),
      "ABQ": ABQ, "SAF": (35.62, -106.09), "PHL": (39.87, -75.24)}


def near(a, b):
    return lp.plausible(AP[a], AP[b], ABQ)


# Routes seen over Albuquerque on the first day of use.
assert near("IAH", "LAX") and near("SAN", "MIA") and near("PHX", "YYZ")
assert not near("IAD", "DEN") and not near("CLT", "YUL") and not near("PDX", "SFO")
assert near("ABQ", "DEN") and near("LAX", "ABQ") and near("ABQ", "ABQ") and near("SAF", "SAF")
assert lp.plausible(None, AP["DEN"], ABQ) and lp.plausible(AP["IAD"], AP["DEN"], None)

assert lp.short("United Airlines Inc") == "United" and lp.short("Southwest Airlines Co.") == "Southwest"
assert lp.short("Air Canada Rouge") == "Air Canada Rouge" and lp.short(None) == ""


def fake(table):
    def fetch(url, ttl, headers=None, parse=None):
        return table.get(url)
    return fetch


# The CSV parser copes with the byte-order mark the standing data starts with.
import io
parsed = lp.rows("Callsign")(io.BytesIO(
    b"\xef\xbb\xbfCallsign,Code,Number,AirlineCode,AirportCodes\r\nAAL371,AAL,371,AAL,KPHX-KPHL\r\n"))
assert parsed["AAL371"]["AirportCodes"] == "KPHX-KPHL"


def airport3(code):
    return {"iata_code": code, "latitude": AP[code][0], "longitude": AP[code][1]}


def airport2(code):
    return {"iata": code, "latitude": AP[code][0], "longitude": AP[code][1]}


lp.receiver = lambda: ABQ
A, H = lp.ADSBDB, lp.HEXDB
lp.fetch = fake({
    # Operator code matches the callsign: use the airframe's operator, not the
    # callsign's (wrong) airline entry.
    f"{A}/aircraft/c04413": {"response": {"aircraft": {
        "icao_type": "A319", "registration": "C-FZUG", "registered_owner": "Air Canada Rouge",
        "registered_owner_operator_flag_code": "ROU"}}},
    f"{A}/callsign/ROU1720": {"response": {"flightroute": {
        "airline": {"name": "Transportes Aereos I.R. Crusoe"},
        "origin": airport3("PHX"), "destination": airport3("YYZ")}}},
    # adsbdb's route is stale; hexdb's is believable. Aircraft only in hexdb.
    f"{A}/callsign/UAL1842": {"response": {"flightroute": {
        "airline": {"name": "United Airlines"},
        "origin": airport3("IAD"), "destination": airport3("DEN")}}},
    f"{H}/routes/UAL1842": {"origin": airport2("IAH"), "destination": airport2("LAX")},
    f"{H}/aircraft/a0b801": {"registration": "N14527", "icao_type_code": "A21N",
                             "registered_owner": "United Airlines Inc", "operator_flag_code": None},
    # Both sources stale: no route at all.
    f"{A}/aircraft/ab1496": {"response": {"aircraft": {
        "icao_type": "A319", "registration": "N813AW", "registered_owner": "American Airlines",
        "registered_owner_operator_flag_code": "AAL"}}},
    f"{A}/callsign/AAL2137": {"response": {"flightroute": {
        "airline": {"name": "American Airlines"},
        "origin": airport3("CLT"), "destination": airport3("YUL")}}},
    f"{H}/routes/AAL2137": {"origin": airport2("PDX"), "destination": airport2("SFO")},
    # General aviation, known only to hexdb.
    f"{H}/aircraft/ada069": {"registration": "N9773B", "icao_type_code": "C72R",
                             "registered_owner": "Chagres Flight Training LLC",
                             "operator_flag_code": None},
})
assert lp.lookup("c04413", "ROU1720") == {"type": "A319", "reg": "C-FZUG", "owner": "Air Canada Rouge",
                                          "origin": "PHX", "dest": "YYZ", "airline": "Air Canada Rouge"}
assert lp.lookup("A0B801", "ual1842") == {"type": "A21N", "reg": "N14527", "owner": "United",
                                          "origin": "IAH", "dest": "LAX", "airline": "United"}
assert lp.lookup("ab1496", "AAL2137") == {"type": "A319", "reg": "N813AW", "owner": "American",
                                          "airline": "American"}
assert lp.lookup("ada069", "N9773B") == {"type": "C72R", "reg": "N9773B",
                                         "owner": "Chagres Flight Training"}
assert lp.lookup("ffffff", "XXX99") == {}

# Standing data is asked first for airline callsigns. A multi-leg route gives
# the leg that passes the receiver; an unknown airport's legs are skipped.
V = lp.VRS


def vrs_airports(*codes):
    out = {}
    for code in codes:
        out.setdefault(f"{V}/airports/schema-01/K/{code[:2]}.csv", {})[code] = {
            "IATA": code[1:], "Latitude": str(AP[code[1:]][0]), "Longitude": str(AP[code[1:]][1])}
    return out


lp.fetch = fake({
    f"{V}/routes/schema-01/A/AAL-all.csv": {"AAL371": {"AirportCodes": "KPHX-KPHL"},
                                            "AAL2137": {"AirportCodes": "KCLT-KYUL"}},
    f"{V}/routes/schema-01/U/UAL-all.csv": {"UAL2818": {"AirportCodes": "KPDX-KSFO-KABQ"},
                                            "UAL9": {"AirportCodes": "KPHX-KZZZ-KDEN"}},
    **vrs_airports("KPHX", "KPHL", "KCLT", "KYUL", "KPDX", "KSFO", "KABQ", "KDEN"),
    f"{A}/callsign/AAL371": {"response": {"flightroute": {
        "airline": {"name": "American Airlines"},
        "origin": airport3("SAN"), "destination": airport3("MIA")}}},
})
assert lp.lookup("ffffff", "AAL371") == {"origin": "PHX", "dest": "PHL"}
assert lp.lookup("ffffff", "UAL2818") == {"origin": "SFO", "dest": "ABQ"}
assert lp.lookup("ffffff", "UAL9") == {} and lp.lookup("ffffff", "AAL2137") == {}

# AeroAPI, when a key is set, is asked first and its airborne flight wins.
lp.AEROAPI_KEY = "test"
lp.fetch = fake({f"{lp.AEROAPI}/flights/UAL1842": {"flights": [
    {"actual_off": None, "origin": {"code_iata": "LAX"}, "destination": {"code_iata": "IAH"}},
    {"actual_off": "2026-12-20T20:00:00Z", "actual_on": None,
     "origin": {"code_iata": "IAH"}, "destination": {"code_iata": "ONT"}},
    {"actual_off": "2026-12-19T20:00:00Z", "actual_on": "2026-12-19T23:00:00Z",
     "origin": {"code_iata": "IAH"}, "destination": {"code_iata": "LAX"}}]}})
assert lp.lookup("a0b801", "UAL1842") == {"origin": "IAH", "dest": "ONT"}
print("lookup proxy tests passed")
