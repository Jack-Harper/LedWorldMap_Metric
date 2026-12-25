#!/usr/bin/env python3
"""Make firmware/LedWorldMap/src/data/population_data.h for the Population display.

For every LED it works out roughly how many people live closer to that LED than
to any other visible LED, from two public-domain Natural Earth datasets
(https://www.naturalearthdata.com):

  * country population estimates (ne_50m_admin_0_countries, POP_EST)
  * populated places with their metro populations (ne_10m_populated_places_simple)

Cities and towns are placed where they are. The rest of each country's people
(its estimate minus its towns) are spread evenly over the country's land, so
empty deserts and forests still get a little and crowded plains get more.

Run it again after changing the LED layout (led_map.h):

    python3 tools/make_population_data.py

It needs numpy and shapely; map_designer/README.md shows how to install them.

The two data files are downloaded once into tools/.cache/ (about 8 MB).
"""
import json
import math
import os
import re
import sys
import urllib.request

import numpy as np
import shapely
from shapely.geometry import shape

HERE = os.path.dirname(os.path.abspath(__file__))     # tools/
ROOT = os.path.dirname(HERE)                            # the repository
LED_MAP = os.path.join(ROOT, "firmware", "LedWorldMap", "src", "data", "led_map.h")
OUT = os.path.join(ROOT, "firmware", "LedWorldMap", "src", "data", "population_data.h")
CACHE = os.path.join(HERE, ".cache")
SOURCES = {
    "countries.geojson": "https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/ne_50m_admin_0_countries.geojson",
    "places.geojson": "https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/ne_10m_populated_places_simple.geojson",
}
GRID_DEG = 0.5           # spacing of the points that spread each country's rural population
MAX_REACH_KM = 1500      # people farther than this from every visible LED are left out
TOWN_SHARE_CAP = 0.85    # towns may hold at most this share of a country's estimate


def load(name):
    os.makedirs(CACHE, exist_ok=True)
    path = os.path.join(CACHE, name)
    if not os.path.exists(path):
        print("downloading", SOURCES[name])
        urllib.request.urlretrieve(SOURCES[name], path)
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def read_leds():
    text = open(LED_MAP, encoding="utf-8").read()
    body = text[text.index("LED_POS[NUM_LEDS] = {"):]
    pos = re.findall(r"\{\s*\d+,\s*\d+,\s*(-?[\d.]+)f?,\s*(-?[\d.]+)f?\}", body)
    vis = text[text.index("LED_VISIBLE[NUM_LEDS] = {"):]
    vis = [int(v) for v in re.findall(r"\d+", vis[vis.index("{"):vis.index("}")])]
    n = int(re.search(r"#define NUM_LEDS (\d+)", text).group(1))
    pos = [(float(a), float(b)) for a, b in pos[:n]]
    assert len(pos) == n and len(vis) == n, "couldn't read led_map.h"
    return np.array(pos), np.array(vis, bool)


def unit(lat, lon):
    la, lo = np.radians(lat), np.radians(lon)
    return np.stack([np.cos(la) * np.cos(lo), np.cos(la) * np.sin(lo), np.sin(la)], -1)


def led_population_by_country():
    """People per LED, split by country: ({ADM0_A3: array of NUM_LEDS}, info).

    Cities and towns count where they are; the rest of each country's estimate
    is spread evenly over its land. Every bit goes to the nearest visible LED.
    """
    led_pos, visible = read_leds()
    n = len(led_pos)
    vis_idx = np.flatnonzero(visible)
    led_xyz = unit(led_pos[vis_idx, 0], led_pos[vis_idx, 1])

    def nearest(lat, lon):
        """index of the nearest visible LED (or -1) for arrays of points"""
        p = unit(np.asarray(lat), np.asarray(lon))
        dots = p @ led_xyz.T
        k = dots.argmax(1)
        km = np.degrees(np.arccos(np.clip(dots.max(1), -1, 1))) * 111.2
        return np.where(km <= MAX_REACH_KM, vis_idx[k], -1)

    countries = load("countries.geojson")["features"]
    places = load("places.geojson")["features"]
    est = {c["properties"]["ADM0_A3"]: max(0, c["properties"]["POP_EST"] or 0) for c in countries}
    iso2 = {}
    for c in countries:
        pr = c["properties"]
        for k in ("ISO_A2_EH", "ISO_A2"):
            if pr.get(k) and pr[k] != "-99":
                iso2.setdefault(pr[k], pr["ADM0_A3"])
    by = {}
    lost = 0.0

    def add(code, k, people):
        nonlocal lost
        arr = by.setdefault(code, np.zeros(n))
        ok = k >= 0
        np.add.at(arr, k[ok], people[ok])
        lost += people[~ok].sum()

    # towns and cities, scaled down where a country's towns add up to too much
    # (metro populations overlap)
    towns = {}
    for f in places:
        p = f["properties"]
        if (p.get("pop_max") or 0) > 0:
            towns.setdefault(p["adm0_a3"], []).append((p["latitude"], p["longitude"], p["pop_max"]))
    rural = dict(est)
    for code, lst in towns.items():
        total = sum(t[2] for t in lst)
        cap = est.get(code, total) * TOWN_SHARE_CAP
        scale = min(1.0, cap / total) if total else 0
        people = np.array([t[2] for t in lst]) * scale
        add(code, nearest([t[0] for t in lst], [t[1] for t in lst]), people)
        rural[code] = est.get(code, 0) - people.sum()

    # everyone else: spread evenly over each country's land
    lats = np.arange(-90 + GRID_DEG / 2, 90, GRID_DEG)
    lons = np.arange(-180 + GRID_DEG / 2, 180, GRID_DEG)
    glon, glat = np.meshgrid(lons, lats)
    glat, glon = glat.ravel(), glon.ravel()
    area = np.cos(np.radians(glat))
    for c in countries:
        code = c["properties"]["ADM0_A3"]
        people = max(0.0, rural.get(code, 0))
        geom = shape(c["geometry"])
        x0, y0, x1, y1 = geom.bounds
        sel = np.flatnonzero((glon >= x0) & (glon <= x1) & (glat >= y0) & (glat <= y1))
        inside = sel[shapely.contains_xy(geom, glon[sel], glat[sel])]
        if len(inside) == 0:                      # too small for the grid: one point
            pt = geom.representative_point()
            add(code, nearest([pt.y], [pt.x]), np.array([max(people, 1.0)]))
            continue
        w = area[inside] / area[inside].sum() * max(people, 1.0)   # >= 1 so every country has a shape
        add(code, nearest(glat[inside], glon[inside]), w)

    info = {"world": sum(est.values()), "lost": lost, "visible": visible, "iso2": iso2,
            "year": max(int(c["properties"].get("POP_YEAR") or 0) for c in countries)}
    return by, info


def main():
    by, info = led_population_by_country()
    pop = np.round(sum(by.values())).astype(np.int64)
    n, world, year = len(pop), info["world"], info["year"]
    with open(OUT, "w", encoding="utf-8") as f:
        f.write("// Made by make_population_data.py - don't edit by hand.\n")
        f.write("// People living closest to each LED (only LEDs that shine through a hole),\n")
        f.write(f"// from Natural Earth country estimates (up to {year}) and town populations.\n")
        f.write("#pragma once\n#include <stdint.h>\n\n")
        f.write(f"#define POPULATION_YEAR {year}\n")
        f.write(f"#define POPULATION_WORLD {int(world)}ULL\n\n")
        f.write("static const uint32_t LED_POPULATION[NUM_LEDS] = {\n")
        for i in range(0, n, 10):
            f.write("  " + ", ".join(str(v) for v in pop[i:i + 10]) + ",\n")
        f.write("};\n")
    print(f"world {world / 1e9:.2f} bn ({year}), on the LEDs {pop.sum() / 1e9:.2f} bn, "
          f"left out {info['lost'] / 1e6:.1f} M; busiest LED {pop.max() / 1e6:.0f} M; "
          f"LEDs with people {int((pop > 0).sum())} of {int(info['visible'].sum())} visible")
    print("wrote", OUT)


if __name__ == "__main__":
    sys.exit(main())
