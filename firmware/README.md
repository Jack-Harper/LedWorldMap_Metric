# LED World Map: ESP32 firmware

The firmware runs a set of display modules: day & night, temperature, weather, air quality, earthquakes, population, draw (paint your own picture), animations (19 ambient effects, including rainbow) and solid color. A Settings page has the wiring test, device stats, firmware upload and restart. You switch between them from a web page on your Wi-Fi, and you update the firmware over Wi-Fi.

## Build and upload

The firmware is built with PlatformIO. `platformio.ini` in this folder sets up the board, partition scheme and libraries. Install PlatformIO once with `brew install platformio` on a Mac, or see [its install guide](https://docs.piolabs.com/core/install) for Windows and Linux.

Before the first upload:

1. Copy `LedWorldMap/secrets.example.h` to `LedWorldMap/secrets.h` and set your own `OTA_PASSWORD`.
2. In `LedWorldMap/config.h`, set `LED_PIN`, and set `PSU_MILLIAMPS` to about 80% of what your 5 V supply is rated for.

While the board is connected over USB, disconnect the 5 V wire between your power supply and the ESP32, so it isn't powered from both.

Then, from the `firmware` folder:

```
pio run -e usb -t upload     # first install, over USB
pio run -e ota -t upload     # updates over Wi-Fi to ledmap.local
pio run -e ota -t upload --upload-port 192.168.1.50   # if ledmap.local doesn't resolve
pio device monitor           # serial monitor
```

The first build downloads the ESP32 toolchain, so it takes a few minutes. If a USB upload hangs on "Connecting...", hold the **BOOT** button on the board.

`ota_from_config.py` reads the OTA password (from `secrets.h`) and hostname (from `config.h`) for Wi-Fi uploads. To change the password over Wi-Fi, run the next upload once with the board's current password: `LEDMAP_OTA_PASSWORD=old-password pio run -e ota -t upload`. In PowerShell, run `$env:LEDMAP_OTA_PASSWORD="old-password"` first, then the upload.

## Wi-Fi

On first boot the first LEDs breathe amber. That means the board has opened a hotspot called **LedWorldMap-Setup**.

1. Join the hotspot from your phone. A setup page opens.
2. Pick your network, enter the password and save.
3. The board restarts and joins your Wi-Fi.

To skip the hotspot, you can put your Wi-Fi name and password in `secrets.h` instead.

## Control page

Anyone on your Wi-Fi can open the control page and change the display. Only firmware updates, restarting and "forget Wi-Fi" need the password. Don't make the page reachable from the internet.

Open **http://ledmap.local**. If that doesn't load, use the IP address shown by `pio device monitor`.

The page shows a live preview of the map. It also has a power switch (top right), one button per module, and that module's settings. The **Settings** button (top right) opens brightness and gamma correction, the wiring test, device stats (uptime, last restart reason, memory, flash, Wi-Fi signal, frame rate, estimated LED current), firmware upload, restart and "forget Wi-Fi".

Settings changes apply straight away but are not saved. At the top right of each display's settings, **Save** stores the display and its current settings under a name (saving again with the same name updates it), and **Reset** goes back to its defaults. The **Saved** section lists everything saved (up to 40); tap to switch, × to delete. Picking a display with its button always starts it from its defaults; saved settings come back only from **Saved**. Opening or reloading the page drops unsaved changes, and so does a restart: the map then shows the saved settings it was showing, or the display's defaults. Saved settings live in `/presets.json` in flash and survive firmware updates.

## Updating without a cable (OTA)

`pio run -e ota -t upload` is the usual way. If it can't reach the board, build with `pio run -e ota` and send `.pio/build/ota/firmware.bin` in either of these ways:

- **From the control page:** open **Settings → Firmware update** and upload the file.
- **From the command line:** `curl -u admin:YOUR_OTA_PASSWORD -F "firmware=@.pio/build/ota/firmware.bin" http://ledmap.local/update` (in PowerShell, type `curl.exe`)

During an update the LEDs show a green progress bar.

## Changing the control page

The page is in `LedWorldMap/src/web/ui/`, as normal HTML, CSS and JavaScript files. `build_web_ui.py` puts them into the firmware each time you build, so edit them and upload the firmware again.

## Adding a new display

1. Copy `src/modules/solid.h` (the simplest module) to `src/modules/whatever.h`. Give it a new `id()` and `name()`, then write `render()`.
2. If it needs internet data, fetch it in `background()`. That function runs on the other CPU core so the LEDs don't freeze. Use the `httpGetJson()` helper, or `httpGetStream()` for big replies you read piece by piece (see `src/modules/earthquakes.h`). For a reply you can read line by line, see the text parsing in `src/modules/earthquakes.h`. For data per location, `src/core/geo_samples.h` gives one sample point per visible LED and blends them for the hidden ones (see `src/modules/air_quality.h`).
   Override `hidden()` to return `true` to keep a module off the main page.
3. Add settings in `describe()` / `apply()`. The page builds the controls for them automatically. The available field types are color, slider, switch, dropdown, note and a paint canvas (used by Draw).
4. In `LedWorldMap.ino`, add the `#include` line and one `manager.add(&...)` line.

Each module only gets the latitude and longitude of every LED (`LED_POS[i].lat/.lon`). The `nearestLed(lat, lon)` helper finds the nearest LED *that shines through a hole in the board* (`LED_VISIBLE[i]`) for any point on Earth, so modules don't need to know about the map projection or the board.

## When the grid or wiring changes

The LED positions come from `tools/export_led_map.py` at the top of the repository. It reads the grid from `tools/config/led_grid.json` and your settings from `tools/config/led_map_settings.py`.

1. Set the wiring options in `tools/config/led_map_settings.py`:
   - which corner LED #0 is in
   - whether the chain runs along rows or columns
   - whether it zig-zags
   - whether LEDs exist only on land cells
2. From the top of the repository, run `python3 tools/export_led_map.py`. It rewrites `LedWorldMap/src/data/led_map.h` and draws `tools/led_wiring.png` with every LED's number.
   Then run `python3 tools/make_population_data.py`, which works out the Population data for the new LEDs. If you use YouTube Viewers, run `python3 tools/make_viewers_data.py` too.
3. Upload the firmware again.

To check the wiring on the real map, use the **Wiring Test** on the Settings page:

- It runs a dot along the chain.
- The first LED is green and the last LED is red.
- You can light any single LED by its number.

## Data sources (free, no keys)

- **Temperature and Weather:** [Open-Meteo](https://open-meteo.com). The one showing fetches one point per visible LED (241) every 60 minutes by default, about 5,800 locations a day. That is under the free limit of 10,000 a day for non-commercial use, so the shortest refresh allowed is 45 minutes.
- **Air Quality:** [Open-Meteo Air Quality API](https://open-meteo.com/en/docs/air-quality-api), data from CAMS (Copernicus Atmosphere Monitoring Service). The same 241 points as the weather, every 60 minutes by default (45 at the shortest). Free for non-commercial use; credit CAMS and Open-Meteo.
- **Earthquakes:** the [USGS event query service](https://earthquake.usgs.gov/fdsnws/event/1/) in its plain-text format (`format=text`, one quake per line, fields separated by `|`), newest first, up to 400 quakes, filtered by the smallest magnitude and time range set on the page. Fetched every 3 minutes (past hour / 24 hours) or 10 minutes (3 days / week). A download that is cut off (fewer bytes than the server announced, or ending mid-line) counts as a failed refresh: the previous list stays on the map and it tries again in 2 minutes.
- **Time:** NTP (pool.ntp.org).
