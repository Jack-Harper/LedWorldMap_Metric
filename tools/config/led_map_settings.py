"""Settings for your own LED map.

Change these to match your build, then run tools/export_led_map.py and upload
the firmware again. The layouts themselves are in two other files in this folder:

    led_grid.json      where the LEDs are
    board_holes.json   the holes in the front panel
"""

# ==========================
# MAP AREA
# ==========================
# The part of the world your grid covers, in degrees. Use the same bounds as
# in the map designer (map_designer/).
MIN_LAT = -58
MAX_LAT = 83.5
MIN_LON = -168.8
MAX_LON = 191.2

# ==========================
# WIRING
# ==========================
# Where LED #0 is (the first one after the ESP32):
# 'top-left', 'top-right', 'bottom-left' or 'bottom-right'
START_CORNER = 'top-left'

# 'rows' if the LED chain runs left and right, 'columns' if it runs up and down
RUN_ALONG = 'rows'

# True: zig-zag, so every other row (or column) runs back the other way.
# False: every row (or column) starts on the same side.
SERPENTINE = True

# True: LEDs only where the grid has a 1. False: an LED in every cell.
LEDS_ON_LAND_ONLY = True

# ==========================
# FRONT PANEL
# ==========================
# The file with the holes. Set to None if you have no front panel, so every LED
# can be seen. You can then skip the rest of this section.
BOARD_FILE = 'board_holes.json'

# Where the LEDs sit behind the holes. Rows and columns of holes are numbered
# from 1, and 1.5 means halfway between holes 1 and 2.
LED_FIRST_ROW = 1.5     # the first row of LEDs is between hole rows 1 and 2
LED_ROW_PITCH = 2.0     # hole rows from one row of LEDs to the next
LED_FIRST_COL = 1.0     # the first column of LEDs is behind hole column 1
LED_COL_PITCH = 1.75    # hole columns from one LED to the next: LEDs 33.3 mm
                        # apart / holes 19.05 mm (0.75 in) apart

# The size of the hole design in the map designer. It covers the whole map area
# above, and tells the script where on Earth each hole is.
DESIGN_COLS = 59
DESIGN_ROWS = 29

# How many columns and rows were cut off the left and top of that design.
# (This panel leaves out the first and last column, so it has 57.)
BOARD_COL_OFFSET = 1
BOARD_ROW_OFFSET = 0

# An LED counts as visible if the middle of a hole is at most this far away,
# measured in holes. You rarely need to change this.
VISIBLE_DIST = 1.2

# ==========================
# GRID FILE
# ==========================
# The file with the LED grid. Set to None to work the grid out from the map
# instead: map_designer/app.py then gives the number of columns and
# rows, and a cell gets an LED if at least THRESHOLD of it is land (0 to 1).
GRID_FILE = 'led_grid.json'
THRESHOLD = 0.17
