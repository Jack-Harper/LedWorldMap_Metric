# LED World Map

![The LED world map lit up on a living room wall at night](docs/led_world_map.jpg)

An LED world map that shows live data like weather, earthquakes, and day and night. It runs on an ESP32, which hosts a local web UI to control it.

**Full build video:** https://youtu.be/pz1UZhrNR8U

## Modules

| Module | What it shows |
|---|---|
| **Day & Night** | Where it's day and night right now |
| **Temperature** | Live temperatures around the world |
| **Weather** | Live weather: clear, cloudy, fog, rain, snow and storms |
| **Air Quality** | Live air quality around the world |
| **Earthquakes** | Recent earthquakes |
| **Population** | Population density around the world |
| **Draw** | Paint the map yourself and display custom data |
| **Animations / Solid Color** | 19 effects, such as Rainbow, Aurora, Fire and Fireworks, or a single color of your choice |
| **YouTube Viewers** *(optional)* | Where your YouTube views come from. Needs your own data: see [`make_viewers_data.py`](tools/make_viewers_data.py). |

## Hardware

| Part | Notes |
|---|---|
| [ESP32 Dev Board](https://link.amazon/B01wWsetj) | ELEGOO, ESP-WROOM-32 |
| [WS2812B LED Strip](https://link.amazon/B0il4Wj9E) | 2 strips of 150 LEDs (300 total), 30 per meter |
| [MEAN WELL Power Supply](https://link.amazon/B0aiDqt3N) | LRS-150F-5 (5 V, 22 A) |
| [Power Inlet Module](https://link.amazon/B09KmMUnC) | Connects the power cord to the power supply |
| [18 AWG Wire](https://link.amazon/B0gG8AlhM) | Power and data connections |
| [Wago Connectors](https://link.amazon/B087Ux9bl) | Join wires without soldering |

*The links above are affiliate links. As an Amazon Associate, I may earn a commission from qualifying purchases made through them, at no extra cost to you, which helps support my work and future projects. Thank you!*

- Connect the power inlet's live, neutral and ground to **L**, **N** and **⏚** on the power supply. This is mains voltage, so unplug it before touching the wiring.
- Connect the LED strip's data line to **GPIO 16** (labelled RX2 on many boards). To use another pin, change `LED_PIN` in `firmware/LedWorldMap/config.h`.
- Feed 5 V into the LED strip at several points along the chain.
- Connect the power supply's **-V** (5 V ground) to the ESP32's GND and the LED strip's GND.

| The back of the map | ESP32 and wiring |
|---|---|
| <img src="docs/back.jpg" alt="The back of the map: 14 rows of LEDs in white holders, the power supply and the ESP32" width="400"> | <img src="docs/wiring_closeup.jpg" alt="The ESP32, the Wago connectors and the wires between the lit LED rows" width="400"> |

## Quick start

You need [PlatformIO](https://platformio.org) (`brew install platformio` on a Mac).

```
cd firmware
cp LedWorldMap/secrets.example.h LedWorldMap/secrets.h   # then set your own OTA_PASSWORD in it
pio run -e usb -t upload                                  # first install, over USB
```

Then join the **LedWorldMap-Setup** Wi-Fi hotspot from your phone and pick your network. Open **http://ledmap.local** to control the map.

After that, every update goes over Wi-Fi:

```
pio run -e ota -t upload
```

On Windows, run the commands in this README in PowerShell, and type `python` where it says `python3`.

See [firmware/README.md](firmware/README.md) for more on building, settings, data sources and adding your own displays.

## Designing the map

The map designer runs locally in your browser. Define the grid size, map boundaries, land/water threshold and dot sizes, then save the result as an image.

![The map designer, with a 59 × 29 grid of dots over a world map and the settings on the right](docs/map_designer.png)

See the [map designer README](map_designer/README.md) for more details.

## Configuration

To match the firmware to your build, edit the three files in `tools/config/`:

- **`led_grid.json`**: where the LEDs are. One list per row, with `1` for an LED and `0` for none.
- **`board_holes.json`**: the holes in the front panel. One list per row, with `0` for no hole and `1` / `2` / `3` for a small / medium / large hole. The holes don't have to line up one-to-one with the LEDs.
- **`led_map_settings.py`**: the map area, the wiring (which corner LED #0 is in, rows or columns, zig-zag or not) and where the LEDs sit behind the holes. If you have no front panel, set `BOARD_FILE` to `None`.

Then run these from the top of the repository and upload the firmware again:

```
python3 tools/export_led_map.py
python3 tools/make_population_data.py
```

The first creates `led_map.h`, which tells the firmware where each LED is, and the second updates the Population module to match. The first also saves two images in `tools/` so you can check your build:

| Wiring order (`led_wiring.png`) | LEDs behind the holes (`board_alignment.png`) |
|---|---|
| <img src="docs/led_wiring.png" alt="Every LED's number and the order they are wired in" width="400"> | <img src="docs/board_alignment.png" alt="The holes in the front panel with the LEDs behind them" width="400"> |

The scripts need the Python packages listed in the [map designer README](map_designer/README.md#start-it), which describes the setup.

Also set these in `firmware/LedWorldMap/config.h`:

| Setting | What to set | This build |
|---|---|---|
| `LED_PIN` | The ESP32 pin the LED data line is connected to | `16` |
| `PSU_MILLIAMPS` | Power limit in milliamps, about 80% of what your power supply can deliver | `17000` |
| `TIMEZONE` | Your time zone, in POSIX format | `"EST5EDT,M3.2.0,M11.1.0"` (New York) |

## Repository layout

```
firmware/                    ESP32 firmware
  platformio.ini             build settings
  LedWorldMap/
    config.h                 pins, power limit, time zone
    secrets.example.h        copy to secrets.h for your passwords
    src/
      core/                  the engine
      modules/               one file per module
      web/                   the web UI
      data/                  generated files
map_designer/                plan your grid in the browser
tools/
  config/                    your LED grid, holes and settings
  export_led_map.py          creates led_map.h
  make_population_data.py    creates the Population data
  make_viewers_data.py       creates the YouTube Viewers data
docs/                        images for this README
```

## Credits

- Inspired by [tribal2's Raspberry Pi-powered world map](https://www.reddit.com/r/raspberry_pi/comments/1j5zijd/finally_finished_my_rpipowered_world_map_project/) on Reddit.
- The firmware was written with help from [Claude](https://claude.ai).
- Animations are inspired by [WLED](https://github.com/wled/WLED)'s effects.
- Libraries: [FastLED](https://github.com/FastLED/FastLED) (colors and effects), [NeoPixelBus](https://github.com/Makuna/NeoPixelBus) (LED output), [ArduinoJson](https://arduinojson.org).
- Data:
  - [Open-Meteo](https://open-meteo.com): weather and air quality
  - [CAMS](https://atmosphere.copernicus.eu) (Copernicus Atmosphere Monitoring Service): air quality
  - [USGS Earthquake Hazards Program](https://earthquake.usgs.gov): earthquakes
  - [Natural Earth](https://www.naturalearthdata.com): population (public domain)

## License

MIT. See [LICENSE](LICENSE).
