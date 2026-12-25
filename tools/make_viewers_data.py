#!/usr/bin/env python3
"""Make firmware/LedWorldMap/src/data/viewers_data.h for the YouTube Viewers display.

Two YouTube Studio exports, both kept in tools/youtube_data/ (create it if it
isn't there), which is git-ignored because they're personal:

  yt_viewers.csv   "Geography,Views": views per country (two-letter code), plus
                   a "Total" row. Decides HOW MANY views each country gets.
  cities.csv       (optional) "Cities,City name,Views": the top 500 cities.
                   Decides WHERE inside a country its views go.

Each country's views are spread over its LEDs two ways, and every LED shows
the higher of the two, so cities stand out and no area gets dimmer:
  * like its people (towns and cities count where they are), using the same
    Natural Earth data as make_population_data.py
  * like your listed cities, if cities.csv has any in that country (each
    city's views go to the LED nearest it).
(So the LEDs no longer add up exactly to a country's total; nothing relies on that.)
City names are looked up in Natural Earth's list of towns; cities it doesn't
have (mostly suburbs) are left out of the "where" part.

    python3 tools/make_viewers_data.py              # writes viewers_data.h
    python3 tools/make_viewers_data.py --preview    # just prints what would change

Without viewers_data.h the firmware leaves the display out.
"""
import csv
import os
import re
import sys
import unicodedata

import numpy as np

from make_population_data import (HERE, ROOT, MAX_REACH_KM, led_population_by_country,
                                  load, read_leds, unit)

OUT = os.path.join(ROOT, "firmware", "LedWorldMap", "src", "data", "viewers_data.h")
DATA = os.path.join(HERE, "youtube_data")      # personal, git-ignored
COUNTRIES_CSV = os.path.join(DATA, "yt_viewers.csv")
CITIES_CSV = os.path.join(DATA, "cities.csv")


def norm(s):
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode().lower()
    return re.sub(r"[^a-z ]", "", s.replace("-", " ")).strip()


def read_countries(path):
    rows, total = {}, None
    with open(path, newline="", encoding="utf-8-sig") as f:
        for r in csv.reader(f):
            if len(r) < 2 or not r[1].strip().replace(",", "").isdigit():
                continue
            code, views = r[0].strip(), int(r[1].replace(",", ""))
            if code.lower() == "total":
                total = views
            else:
                rows[code.upper()] = rows.get(code.upper(), 0) + views
    return rows, total


def read_cities(path):
    out = []
    with open(path, newline="", encoding="utf-8-sig") as f:
        for r in csv.reader(f):
            if len(r) >= 3 and r[0] != "Total" and r[2].strip().isdigit() and r[1].strip():
                out.append((r[1].strip(), int(r[2])))
    return out


class CityFinder:
    """Looks up 'Name, Region, Country' strings in Natural Earth's towns."""
    ALIAS = {"usa": "USA", "uk": "GBR", "turkiye": "TUR", "czechia": "CZE", "south korea": "KOR",
             "russia": "RUS", "vietnam": "VNM", "hong kong": "HKG", "uae": "ARE",
             "united arab emirates": "ARE"}
    DROP = r"\b(si|gun|nsw|vic|qld|wa|sa|act|tas|nt|city|municipality|valley)\b"

    def __init__(self):
        self.country = {}
        for f in load("countries.geojson")["features"]:
            p = f["properties"]
            for k in ("NAME", "NAME_LONG", "ADMIN", "FORMAL_EN", "NAME_EN"):
                if p.get(k):
                    self.country.setdefault(norm(p[k]).rstrip("."), p["ADM0_A3"])
        self.country.update(self.ALIAS)
        self.keys = sorted(self.country, key=len, reverse=True)
        self.towns = {}
        for f in load("places.geojson")["features"]:
            p = f["properties"]
            for nm in {p["name"], p["nameascii"], p.get("namealt") or "", p.get("namepar") or ""}:
                for part in filter(None, nm.split("|")):
                    self.towns.setdefault((p["adm0_a3"], norm(part)), []).append(p)

    def country_of(self, full):
        if full in ("Singapore", "Hong Kong"):
            return {"Singapore": "SGP", "Hong Kong": "HKG"}[full]
        last = norm(full.split(",")[-1])
        if last in self.country:
            return self.country[last]
        n = norm(full)
        for k in self.keys:
            if len(k) > 3 and re.search(r"\b" + re.escape(k) + r"\b", n):
                return self.country[k]
        return None

    def find(self, full):
        """(ADM0_A3, lat, lon) - lat/lon None when the town isn't listed"""
        a3 = self.country_of(full)
        c = norm(full.split(",")[0])
        for cand in (c, re.sub(self.DROP, "", c).strip()):
            hits = self.towns.get((a3, cand)) if a3 else None
            if hits:
                h = max(hits, key=lambda p: p["pop_max"] or 0)
                return a3, h["latitude"], h["longitude"]
        return a3, None, None


def compute(countries_csv=COUNTRIES_CSV, cities_csv=CITIES_CSV, use_cities=True):
    rows, total = read_countries(countries_csv)
    by, info = led_population_by_country()
    n = len(info["visible"])

    # where each country's listed cities are (views per LED)
    city_led, city_stats = {}, {"listed": 0, "placed": 0, "views": 0, "placed_views": 0}
    if use_cities and os.path.exists(cities_csv):
        led_pos, visible = read_leds()
        vis_idx = np.flatnonzero(visible)
        led_xyz = unit(led_pos[vis_idx, 0], led_pos[vis_idx, 1])
        finder = CityFinder()
        for name, views in read_cities(cities_csv):
            city_stats["listed"] += 1
            city_stats["views"] += views
            a3, lat, lon = finder.find(name)
            if lat is None or views <= 0:
                continue
            dots = unit(np.array([lat]), np.array([lon])) @ led_xyz.T
            km = np.degrees(np.arccos(np.clip(dots.max(), -1, 1))) * 111.2
            if km > MAX_REACH_KM:
                continue
            arr = city_led.setdefault(a3, np.zeros(n))
            arr[vis_idx[dots.argmax()]] += views
            city_stats["placed"] += 1
            city_stats["placed_views"] += views

    spread = np.zeros(n)        # every country spread like its people
    placed = np.zeros(n)        # ... and, where cities.csv has some, like those cities
    missing = []
    for code, views in rows.items():
        a3 = info["iso2"].get(code)
        share = by.get(a3) if a3 else None
        if share is None or share.sum() <= 0:
            missing.append(code)
            continue
        spread += views * share / share.sum()
        if a3 in city_led and city_led[a3].sum() > 0:
            placed += views * city_led[a3] / city_led[a3].sum()
    out = np.maximum(spread, placed)
    total = total or sum(rows.values())
    return np.round(out).astype(np.int64), rows, total, missing, city_stats


def main():
    preview = "--preview" in sys.argv
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    src = args[0] if args else COUNTRIES_CSV
    vals, rows, total, missing, cs = compute(src)
    counted = sum(rows.values())
    print(f"{len(rows)} countries, {counted:,} views ({total:,} total); busiest LED {vals.max():,}; "
          f"LEDs with views {int((vals > 0).sum())}")
    if cs["listed"]:
        print(f"cities.csv: placed {cs['placed']} of {cs['listed']} cities "
              f"({cs['placed_views'] * 100 / max(1, cs['views']):.0f}% of their views); "
              f"each LED shows the higher of the population spread and the city placement")
    if missing:
        print("not on the map (no match or too far from any LED):", ", ".join(sorted(missing)))
    if preview:
        print("preview only - viewers_data.h not changed")
        return
    top = sorted(rows.items(), key=lambda kv: -kv[1])[:3]
    n = len(vals)
    with open(OUT, "w", encoding="utf-8") as f:
        f.write("// Made by make_viewers_data.py from " + os.path.basename(src) +
                (" + cities.csv" if cs["listed"] else "") + " - don't edit by hand.\n")
        f.write("// YouTube views per LED: the higher of each country's views spread like its\n"
                "// people and placed by its listed cities.\n")
        f.write("#pragma once\n#include <stdint.h>\n\n")
        f.write(f"#define VIEWERS_TOTAL {int(total)}UL\n")
        f.write(f"#define VIEWERS_COUNTRIES {len(rows) - len(missing)}\n")
        f.write('#define VIEWERS_TOP "' + ", ".join(f"{c} {v * 100 / total:.0f}%" for c, v in top) + '"\n\n')
        f.write("static const uint32_t LED_VIEWERS[NUM_LEDS] = {\n")
        for i in range(0, n, 10):
            f.write("  " + ", ".join(str(v) for v in vals[i:i + 10]) + ",\n")
        f.write("};\n")
    print("wrote", OUT)


if __name__ == "__main__":
    sys.exit(main())
