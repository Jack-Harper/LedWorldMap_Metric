# Map designer

Use this to plan the grid for an LED world map. It lays a grid over the world, works out how much of each cell is land, and puts a dot on every cell with enough land. Cells with more land get bigger dots. The holes in this project's front panel were designed with it.

It runs on your computer and opens in your browser.

## Start it

You need Python 3.10 to 3.13. Basemap, which provides the coastlines, doesn't support 3.14 or newer yet. Run the commands from the top of the repository, on Windows in PowerShell.

**1. Create a virtual environment** and turn it on. You only create it once.

Mac or Linux:

```
python3 -m venv .venv
source .venv/bin/activate
```

Windows:

```
py -m venv .venv
.venv\Scripts\activate
```

**2. Install the packages**, also only once:

```
python -m pip install -r map_designer/requirements.txt
```

**3. Start the designer:**

```
python map_designer/app.py
```

The designer opens in your browser. The first map takes 5–10 seconds. Press Ctrl+C in the terminal to stop.

Options: `--port 9000` uses another port, and `--no-browser` doesn't open your browser.

In a new terminal window, turn the environment on again (the `activate` line), then do step 3. The same environment also works for the scripts in `tools/`.

If something goes wrong:

- **`python: command not found`:** the environment isn't on. Do step 1 again; your prompt starts with `(.venv)` when it's on.
- **You have Python 3.14 or newer:** install 3.13 as well, from [python.org](https://www.python.org/downloads/) or with `brew install python@3.13` on a Mac. Then create the environment with `python3.13 -m venv --clear .venv` (Windows: `py -3.13 -m venv --clear .venv`).
- **Windows says running scripts is disabled:** run `Set-ExecutionPolicy -Scope Process Bypass`, then the `activate` line again. This only affects that window.

## Use it

| Setting | What it does |
|---|---|
| **View** | Shows or hides the grid, the dots, the map behind them and the crop bounds. |
| **Grid size** | Columns and rows, up to 250 each, and the LED strip: 30 LEDs/m (33.3 mm cells) or 60 LEDs/m (16.7 mm cells). Applied when you stop typing. |
| **Geographic bounds** | The part of the world to show. Press **Redraw Map** to apply. |
| **Land cell threshold** | How much of a cell must be land to get a dot. `0.17` means 17%. |
| **Dot sizes** | One row per size, from least to most land. Each size is a dot's diameter in millimetres; a dot as wide as a cell matches the LED pitch. Add or remove rows for more or fewer steps. |

Point at a cell to see its column, row, share of land, latitude and longitude.

**Save PNG** saves the map as `led_world_map_<date>_<time>.png` in this folder. **Reset defaults** goes back to the starting values, which are at the top of `app.py`.

## Use your design in the LED map

The designer only makes an image; it doesn't change the firmware. Copy your design into these files by hand, then run `python tools/export_led_map.py` with the environment turned on:

- `tools/config/led_grid.json`: where the LEDs are
- `tools/config/board_holes.json`: the holes in the front panel

If you change the geographic bounds, change them in `tools/config/led_map_settings.py` too. The main [README](../README.md#configuration) explains these files.

## How it works

1. The page (`app.js`) sends the grid size and bounds to the server (`app.py`).
2. `land_grid.py` draws the world with the Miller projection, lays square cells over it and measures the land in each one.
3. The page draws the result (`draw.js`). Changing the threshold or dot sizes only redraws, so it's instant.

| File | What's in it |
|---|---|
| `app.py` | Starting values and the web server. Run this one. |
| `land_grid.py` | The map and land calculations |
| `web/index.html`, `web/style.css` | The page and its look |
| `web/app.js` | What the buttons and boxes do |
| `web/draw.js` | Drawing the map, and its colors |

The coastlines come from [Basemap](https://matplotlib.org/basemap/).
