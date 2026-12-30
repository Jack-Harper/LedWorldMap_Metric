#!/usr/bin/env python3
"""Map designer for the LED World Map.

Starts a small web server on this computer and opens the designer in your
browser. See README.md in this folder.

    python map_designer/app.py
    python map_designer/app.py --port 9000 --no-browser
"""

import argparse
import base64
import json
import sys
import threading
import webbrowser
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from land_grid import Bounds, compute_map

# ==========================
# STARTING VALUES
# ==========================
# What the page starts with, and what "Reset defaults" goes back to.
# You can change all of these on the page too.

GRID_COLUMNS = 59
GRID_ROWS = 29

# The part of the world to show. The map is cut where MIN_LON and MAX_LON
# meet. A centre of 11.2 puts the cut at -168.8, in the Bering Strait, so
# Russia stays in one piece on the right and Alaska starts on the left edge.
CENTER_LON = 11.2
MIN_LON = CENTER_LON - 180
MAX_LON = CENTER_LON + 180
MIN_LAT = -58
MAX_LAT = 83.5

# A cell gets a dot if at least this share of it is land (0 to 1).
LAND_THRESHOLD = 0.17

# The LED strip the grid is laid out on. 30 LEDs per metre makes one cell
# (one LED pitch) 1000 / 30 = 33.33 mm wide; 60 LEDs per metre, 16.67 mm.
# You can switch between the two on the page too.
LEDS_PER_METER = 30

# Dot diameters, in millimetres, from least to most land. Add or remove sizes
# for more or fewer steps. A dot that just fills a cell has the LED pitch as
# its diameter.
DOT_DIAMETERS_MM = [10, 15, 20]

# ==========================
# WEB SERVER
# ==========================

FOLDER = Path(__file__).resolve().parent

PAGE_FILES = {
    '/': ('index.html', 'text/html'),
    '/style.css': ('style.css', 'text/css'),
    '/app.js': ('app.js', 'text/javascript'),
    '/draw.js': ('draw.js', 'text/javascript'),
}

compute_lock = threading.Lock()      # work out one map at a time


def starting_values():
    return {
        'width': GRID_COLUMNS, 'height': GRID_ROWS,
        'minLat': MIN_LAT, 'maxLat': MAX_LAT,
        'minLon': MIN_LON, 'maxLon': MAX_LON,
        'threshold': LAND_THRESHOLD, 'dotSizes': DOT_DIAMETERS_MM,
        'ledsPerMeter': LEDS_PER_METER,
    }


def compute(request):
    """The page has already checked these values (readParams in app.js)."""
    bounds = Bounds(request['minLat'], request['maxLat'],
                    request['minLon'], request['maxLon'])
    with compute_lock:
        return compute_map(request['width'], request['height'], bounds)


def save_png(request):
    """Save the picture the page drew, sent as a "data:image/png;base64,..." URL."""
    name = f'led_world_map_{datetime.now():%Y%m%d_%H%M%S}.png'
    path = FOLDER / name
    path.write_bytes(base64.b64decode(request['png'].split(',', 1)[1]))
    print(f'Saved {path}')
    return {'name': name}


POST_ACTIONS = {'/api/compute': compute, '/api/save': save_png}


class Handler(BaseHTTPRequestHandler):

    def do_GET(self):
        if self.path == '/api/defaults':
            self.send_json(starting_values())
        elif self.path in PAGE_FILES:
            name, content_type = PAGE_FILES[self.path]
            self.send(200, (FOLDER / 'web' / name).read_bytes(), content_type)
        else:
            self.send_json({'error': 'not found'}, 404)

    def do_POST(self):
        action = POST_ACTIONS.get(self.path)
        if not action:
            return self.send_json({'error': 'not found'}, 404)
        try:
            body = self.rfile.read(int(self.headers['Content-Length']))
            result = action(json.loads(body))
        except Exception as error:       # show any problem on the page
            return self.send_json({'error': f'{type(error).__name__}: {error}'}, 500)
        self.send_json(result)

    def send_json(self, data, status=200):
        self.send(status, json.dumps(data).encode(), 'application/json')

    def send(self, status, body, content_type):
        try:
            self.send_response(status)
            self.send_header('Content-Type', f'{content_type}; charset=utf-8')
            self.send_header('Content-Length', str(len(body)))
            self.send_header('Cache-Control', 'no-store')
            self.end_headers()
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass                         # the page was closed or reloaded

    def log_message(self, *args):        # don't print every request
        pass


def start_server(first_port):
    """Use first_port, or the next free one if it's taken."""
    for port in range(first_port, first_port + 20):
        try:
            # 127.0.0.1: only this computer can reach it
            return ThreadingHTTPServer(('127.0.0.1', port), Handler)
        except OSError:
            continue
    sys.exit(f'Could not find a free port near {first_port}')


def main():
    parser = argparse.ArgumentParser(description='LED World Map designer')
    parser.add_argument('--port', type=int, default=8765)
    parser.add_argument('--no-browser', action='store_true',
                        help="don't open the page automatically")
    args = parser.parse_args()

    server = start_server(args.port)
    url = f'http://127.0.0.1:{server.server_port}/'
    print(f'Map designer running at {url}   (Ctrl+C to stop)')
    if not args.no_browser:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print('\nStopped')


if __name__ == '__main__':
    main()
