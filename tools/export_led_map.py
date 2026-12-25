#!/usr/bin/env python3
"""
Export the LED layout for the ESP32 firmware
============================================

Reads three files in tools/config/: your settings (led_map_settings.py), the LED
grid (led_grid.json) and the holes in the front panel (board_holes.json).
Writes:

  firmware/LedWorldMap/src/data/led_map.h   - one entry per LED, in strip order:
                                     grid column/row + the lat/lon of the cell
                                     centre (the firmware's display modules
                                     work in lat/lon, so they never need to
                                     know about the projection)
  led_wiring.png                   - picture of the grid with each LED's
                                     strip number and the wiring path
  board_alignment.png              - picture of the holes with the LEDs
                                     behind them

    python3 tools/export_led_map.py

Re-run it whenever you change any of those files, then upload the firmware
again (over Wi-Fi is fine).
"""

import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))           # tools/
ROOT = os.path.dirname(HERE)                                  # the repository
CONFIG = os.path.join(HERE, 'config')                         # the files you edit

sys.path.insert(0, CONFIG)
from led_map_settings import (  # noqa: E402  (needs the line above)
    BOARD_COL_OFFSET, BOARD_FILE, BOARD_ROW_OFFSET, DESIGN_COLS, DESIGN_ROWS,
    GRID_FILE, LED_COL_PITCH, LED_FIRST_COL, LED_FIRST_ROW, LED_ROW_PITCH,
    LEDS_ON_LAND_ONLY, MAX_LAT, MAX_LON, MIN_LAT, MIN_LON, RUN_ALONG,
    SERPENTINE, START_CORNER, THRESHOLD, VISIBLE_DIST,
)

WIDTH = HEIGHT = None     # set from the grid when it is loaded

OUT_HEADER = os.path.join(ROOT, 'firmware', 'LedWorldMap', 'src', 'data', 'led_map.h')
OUT_PNG    = os.path.join(HERE, 'led_wiring.png')
OUT_BOARD_PNG = os.path.join(HERE, 'board_alignment.png')


def _miller_y(lat):
    return 1.25 * math.log(math.tan(math.pi / 4 + 0.4 * math.radians(lat)))


def _miller_lat(y):
    return math.degrees(2.5 * math.atan(math.exp(0.8 * y)) - 0.625 * math.pi)


def load_grid_file(path):
    """Read the JSON grid (list of rows of 1/0). Returns (lit[row, col] bool
    array, cell centre lat/lon function)."""
    global WIDTH, HEIGHT
    name = os.path.basename(path)
    try:
        with open(path) as f:
            data = json.load(f)
    except json.JSONDecodeError as e:
        sys.exit(f'{name} is not valid JSON: {e}')
    grid = data.get('grid') if isinstance(data, dict) else None
    if not isinstance(grid, list) or not grid or not all(isinstance(r, list) and r for r in grid):
        sys.exit(f'{name}: "grid" must be a list of rows, each a list of 1s and 0s')
    WIDTH, HEIGHT = len(grid[0]), len(grid)
    for r, row in enumerate(grid):
        if len(row) != WIDTH:
            sys.exit(f'{name} row {r + 1}: {len(row)} values, expected {WIDTH}')
        bad = [v for v in row if v not in (0, 1)]
        if bad:
            sys.exit(f'{name} row {r + 1}: unexpected values {bad} (use 1 or 0)')
    lit = np.array(grid, dtype=bool)

    # Same cell layout as map_designer/: square cells, uniform in Miller x/y,
    # grid centred on the map area.
    x_min, x_max = math.radians(MIN_LON), math.radians(MAX_LON)
    y_min, y_max = _miller_y(MIN_LAT), _miller_y(MAX_LAT)
    cell = max((x_max - x_min) / WIDTH, (y_max - y_min) / HEIGHT)
    xc, yc = (x_min + x_max) / 2, (y_min + y_max) / 2

    def latlon(r, c):
        x = xc + (c - (WIDTH - 1) / 2) * cell
        y = yc + ((HEIGHT - 1) / 2 - r) * cell        # row 0 = top
        lon = (math.degrees(x) + 180) % 360 - 180
        return _miller_lat(y), lon

    return lit, latlon


def load_board(path):
    """Read the JSON hole layout (list of rows of 0..3). Returns
    (width, height, [(col, row, size)]) with 1-based col/row like the design
    and size 1..3."""
    name = os.path.basename(path)
    try:
        with open(path) as f:
            data = json.load(f)
    except json.JSONDecodeError as e:
        sys.exit(f'{name} is not valid JSON: {e}')
    grid = data.get('grid') if isinstance(data, dict) else None
    if not isinstance(grid, list) or not grid or not all(isinstance(r, list) and r for r in grid):
        sys.exit(f'{name}: "grid" must be a list of rows, each a list of numbers 0 to 3')
    w, h = len(grid[0]), len(grid)
    holes = []
    for r, row in enumerate(grid):
        if len(row) != w:
            sys.exit(f'{name} row {r + 1}: {len(row)} values, expected {w}')
        bad = [v for v in row if v not in (0, 1, 2, 3)]
        if bad:
            sys.exit(f'{name} row {r + 1}: unexpected values {bad} (use 0, 1, 2 or 3)')
        holes += [(c + 1, r + 1, size) for c, size in enumerate(row) if size]
    return w, h, holes


def board_latlon_fn():
    """lat/lon of a point given in board hole-grid units (1-based, may be
    fractional), using the same map area and projection as the design."""
    dw, dh = DESIGN_COLS, DESIGN_ROWS
    x_min, x_max = math.radians(MIN_LON), math.radians(MAX_LON)
    y_min, y_max = _miller_y(MIN_LAT), _miller_y(MAX_LAT)
    cell = max((x_max - x_min) / dw, (y_max - y_min) / dh)
    xc, yc = (x_min + x_max) / 2, (y_min + y_max) / 2

    def latlon(hc, hr):
        x = xc + (hc + BOARD_COL_OFFSET - (dw + 1) / 2) * cell
        y = yc + ((dh + 1) / 2 - (hr + BOARD_ROW_OFFSET)) * cell
        return _miller_lat(y), (math.degrees(x) + 180) % 360 - 180
    return latlon


def build_grid():
    """Compute the grid with the map designer. Returns (basemap, grid, land
    share of each cell); row 0 is the top row."""
    global WIDTH, HEIGHT
    sys.path.insert(0, os.path.join(ROOT, 'map_designer'))
    from land_grid import Bounds, land_fractions, load_world, make_grid
    from app import GRID_COLUMNS, GRID_ROWS
    WIDTH, HEIGHT = GRID_COLUMNS, GRID_ROWS
    bounds = Bounds(MIN_LAT, MAX_LAT, MIN_LON, MAX_LON)
    basemap, land = load_world(bounds)
    grid = make_grid(basemap, bounds, WIDTH, HEIGHT)
    return basemap, grid, land_fractions(land, grid)


def strip_order(lit):
    """Yield (row, col) of every LED in chain order."""
    top = START_CORNER.startswith('top')
    left = START_CORNER.endswith('left')
    if RUN_ALONG == 'rows':
        outer = range(HEIGHT) if top else range(HEIGHT - 1, -1, -1)
        for n, r in enumerate(outer):
            fwd = left if not (SERPENTINE and n % 2) else not left
            inner = range(WIDTH) if fwd else range(WIDTH - 1, -1, -1)
            for c in inner:
                if lit[r, c]:
                    yield r, c
    elif RUN_ALONG == 'columns':
        outer = range(WIDTH) if left else range(WIDTH - 1, -1, -1)
        for n, c in enumerate(outer):
            fwd = top if not (SERPENTINE and n % 2) else not top
            inner = range(HEIGHT) if fwd else range(HEIGHT - 1, -1, -1)
            for r in inner:
                if lit[r, c]:
                    yield r, c
    else:
        sys.exit("RUN_ALONG must be 'rows' or 'columns'")


def main():
    if GRID_FILE:
        lit, latlon = load_grid_file(os.path.join(CONFIG, GRID_FILE))
        if not LEDS_ON_LAND_ONLY:
            lit = np.ones_like(lit)
        source = f'grid file {os.path.basename(GRID_FILE)}'
    else:
        print('Computing land mask (takes a few seconds)...')
        basemap, cells, lf = build_grid()
        lit = lf >= THRESHOLD if LEDS_ON_LAND_ONLY else np.ones_like(lf, dtype=bool)
        source = f'map_designer land mask, threshold {THRESHOLD}'

        def latlon(r, c):
            lon, lat = basemap(cells.xs[c], cells.ys[r], inverse=True)
            return lat, (lon + 180) % 360 - 180

    order = list(strip_order(lit))

    board = None
    if BOARD_FILE:
        bw, bh, holes = load_board(os.path.join(CONFIG, BOARD_FILE))
        blatlon = board_latlon_fn()
        on_board = lambda c, r: (LED_FIRST_COL + c * LED_COL_PITCH, LED_FIRST_ROW + r * LED_ROW_PITCH)
        # each LED's lat/lon comes from where it actually sits behind the board
        latlon = lambda r, c: blatlon(*on_board(c, r))
        visible = []
        for r, c in order:
            hc, hr = on_board(c, r)
            visible.append(any((hc - x) ** 2 + (hr - y) ** 2 <= VISIBLE_DIST ** 2 for x, y, _ in holes))
        board = (bw, bh, holes, visible, on_board)
        source += f' + board {os.path.basename(BOARD_FILE)}'

    rows = [(c, r, *latlon(r, c)) for r, c in order]

    os.makedirs(os.path.dirname(OUT_HEADER), exist_ok=True)
    with open(OUT_HEADER, 'w') as f:
        f.write('// GENERATED by export_led_map.py - do not edit by hand.\n')
        f.write(f'// Grid {WIDTH}x{HEIGHT} from {source}, '
                f'lat {MIN_LAT}..{MAX_LAT}, lon {MIN_LON:g}..{MAX_LON:g}\n')
        f.write(f'// Wiring: start {START_CORNER}, along {RUN_ALONG}, '
                f'serpentine {SERPENTINE}, land only {LEDS_ON_LAND_ONLY}\n')
        f.write('#pragma once\n#include <stdint.h>\n\n')
        f.write(f'#define GRID_W {WIDTH}\n#define GRID_H {HEIGHT}\n')
        f.write(f'#define NUM_LEDS {len(rows)}\n\n')
        f.write('struct LedPos { uint8_t col, row; float lat, lon; };\n\n')
        f.write('// strip order: LED_POS[0] is the first LED on the data line\n')
        f.write('static const LedPos LED_POS[NUM_LEDS] = {\n')
        for i, (c, r, lat, lon) in enumerate(rows):
            f.write(f'  {{{c:2d},{r:2d},{lat:7.2f}f,{lon:8.2f}f}},  // {i}\n')
        f.write('};\n')
        if board:
            bw, bh, holes, visible, _ = board
            f.write('\n// ---- The board: holes in the front panel (from board_holes.json) ----\n')
            f.write('#define HAS_BOARD 1\n')
            f.write(f'#define BOARD_W {bw}\n#define BOARD_H {bh}\n#define NUM_HOLES {len(holes)}\n\n')
            f.write('// col / row 1-based as on the design; size 1 small, 2 medium, 3 large\n')
            f.write('struct HolePos { uint8_t col, row, size; };\n')
            f.write('static const HolePos HOLES[NUM_HOLES] = {\n')
            for k in range(0, len(holes), 8):
                f.write('  ' + ' '.join(f'{{{c},{r},{s}}},' for c, r, s in holes[k:k + 8]) + '\n')
            f.write('};\n\n')
            f.write('// Where each LED sits on the board, in hole units:\n')
            f.write('//   col = LED_BOARD_X0 + LED_POS[i].col * LED_BOARD_DX, row likewise\n')
            f.write(f'#define LED_BOARD_X0 {LED_FIRST_COL}f\n#define LED_BOARD_DX {LED_COL_PITCH}f\n')
            f.write(f'#define LED_BOARD_Y0 {LED_FIRST_ROW}f\n#define LED_BOARD_DY {LED_ROW_PITCH}f\n\n')
            f.write(f'// 1 = this LED shines through a hole (a hole centre within {VISIBLE_DIST} cells)\n')
            f.write(f'#define NUM_VISIBLE_LEDS {sum(visible)}\n')
            f.write('static const uint8_t LED_VISIBLE[NUM_LEDS] = {\n')
            for k in range(0, len(visible), 30):
                f.write('  ' + ','.join('1' if v else '0' for v in visible[k:k + 30]) + ',\n')
            f.write('};\n')
        else:
            f.write('\n#define HAS_BOARD 0\n#define NUM_VISIBLE_LEDS NUM_LEDS\n')
            f.write('static const uint8_t LED_VISIBLE[NUM_LEDS] = {' + ','.join('1' * len(rows)) + '};\n')
    print(f'Wrote {OUT_HEADER}  ({len(rows)} LEDs' +
          (f', {len(board[2])} holes, {sum(board[3])} LEDs visible)' if board else ')'))
    if board:
        draw_board(board, rows)

    try:
        import matplotlib.pyplot as plt
        fig, ax = plt.subplots(figsize=(WIDTH * 0.32, HEIGHT * 0.32))
        cs = [c for c, r, *_ in rows]
        rs = [r for c, r, *_ in rows]
        ax.plot(cs, rs, '-', color='#e05000', lw=0.6, alpha=0.6)
        ax.scatter(cs, rs, s=70, color='#2a6fdb', zorder=2)
        for i, (c, r, *_) in enumerate(rows):
            ax.text(c, r, str(i), fontsize=4, color='white',
                    ha='center', va='center', zorder=3)
        if rows:
            ax.annotate('START (data in)', (cs[0], rs[0]), xytext=(0, 12),
                        textcoords='offset points', fontsize=7,
                        ha='center', color='#e05000')
        ax.set_xlim(-1, WIDTH)
        ax.set_ylim(HEIGHT, -1)
        ax.set_aspect('equal')
        ax.set_xticks(range(WIDTH))
        ax.set_yticks(range(HEIGHT))
        ax.set_xticklabels([str(i + 1) for i in range(WIDTH)], fontsize=5)
        ax.set_yticklabels([str(i + 1) for i in range(HEIGHT)], fontsize=5)
        ax.grid(color='#dddddd', lw=0.4)
        ax.set_title(f'LED wiring order - {len(rows)} LEDs', fontsize=10)
        fig.tight_layout()
        fig.savefig(OUT_PNG, dpi=200)
        print(f'Wrote {OUT_PNG}')
    except Exception as e:                       # picture is a bonus only
        print('(skipped wiring picture:', e, ')')


def draw_board(board, rows):
    """board_alignment.png: the holes, with the LEDs behind them, so the
    alignment can be checked against the real board."""
    try:
        import matplotlib.pyplot as plt
        from matplotlib.patches import Circle
        bw, bh, holes, visible, on_board = board
        fig, ax = plt.subplots(figsize=(bw * 0.3, bh * 0.3 + 0.6))
        ax.set_facecolor('#9a6b45')
        diam = {1: 0.29, 2: 0.45, 3: 0.62}
        for c, r, s in holes:
            ax.add_patch(Circle((c, r), diam[s] / 2, color='#1b120b', zorder=1))
        for i, (c, r, *_) in enumerate(rows):
            x, y = on_board(c, r)
            ax.add_patch(Circle((x, y), 0.22, color='#ffb030' if visible[i] else '#6b5a48', zorder=2))
            if i in (0, len(rows) - 1) or (i % 20 == 0):
                ax.text(x, y - 0.45, str(i), fontsize=5, color='white', ha='center', zorder=3)
        ax.set_xlim(min(0, min(on_board(c, r)[0] for c, r, *_ in rows) - 1), max(bw + 1, max(on_board(c, r)[0] for c, r, *_ in rows) + 1))
        ax.set_ylim(bh + 1, 0)
        ax.set_aspect('equal')
        ax.set_xticks(range(1, bw + 1))
        ax.set_yticks(range(1, bh + 1))
        ax.tick_params(labelsize=5)
        ax.grid(color='#b88a62', lw=0.3)
        ax.set_title(f'Board holes and the LEDs behind them - {sum(visible)} of {len(rows)} LEDs visible '
                     f'(orange = visible, grey = behind wood)', fontsize=9)
        fig.tight_layout()
        fig.savefig(OUT_BOARD_PNG, dpi=180)
        print(f'Wrote {OUT_BOARD_PNG}')
    except Exception as e:
        print('(skipped board picture:', e, ')')


if __name__ == '__main__':
    main()
