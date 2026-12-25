"""Works out how much of each grid cell is land.

The world is drawn with the Miller projection, and a grid of square cells is
laid over it. "Projected" x/y below are Basemap's own map units.
"""

from dataclasses import dataclass
from functools import lru_cache
from typing import NamedTuple

import numpy as np
from mpl_toolkits.basemap import Basemap
from shapely.geometry import LineString, Polygon, box
from shapely.ops import unary_union

# Basemap's codes for the kinds of outlines in its coastline data
LAKE_TYPES = (2, 4)         # lakes, and ponds on islands in lakes
ANTARCTICA_TYPE = 5


class Bounds(NamedTuple):
    """The part of the world to show, in degrees."""
    min_lat: float
    max_lat: float
    min_lon: float
    max_lon: float


@dataclass
class Grid:
    """Where the cells are, in projected x/y. Row 0 is the top row."""
    xs: np.ndarray          # centre of each column
    ys: np.ndarray          # centre of each row
    cell: float             # width and height of a cell

    @property
    def left(self):
        return self.xs[0] - self.cell / 2

    @property
    def top(self):
        return self.ys[0] + self.cell / 2


@lru_cache(maxsize=4)
def load_world(bounds):
    """Return (basemap, land): the projection, and all land as one shape.

    This is the slow part (several seconds), so recent results are kept.
    Changing only the grid size reuses them.
    """
    basemap = Basemap(
        projection='mill',
        lon_0=(bounds.min_lon + bounds.max_lon) / 2,
        llcrnrlat=bounds.min_lat, urcrnrlat=bounds.max_lat,
        llcrnrlon=bounds.min_lon, urcrnrlon=bounds.max_lon,
        resolution='i',     # intermediate: enough coastal detail for a grid
    )

    outlines = [polygon.boundary for polygon in basemap.landpolygons]
    # Basemap leaves Antarctica out of landpolygons, so add it separately.
    outlines += [
        np.column_stack(xy)
        for xy, kind in zip(basemap.coastpolygons, basemap.coastpolygontypes)
        if kind == ANTARCTICA_TYPE
    ]

    # buffer(0) repairs outlines that cross themselves
    shapes = [Polygon(outline) for outline in outlines if len(outline) >= 3]
    shapes = [shape if shape.is_valid else shape.buffer(0) for shape in shapes]
    return basemap, unary_union(shapes)


def make_grid(basemap, bounds, width, height):
    """Lay width x height square cells over the map, centred on it.

    The cells are evenly spaced in projected x/y, not in latitude: the
    projection stretches toward the poles, so even steps in latitude would
    bunch the dots up near the equator.
    """
    x_min, y_min = basemap(bounds.min_lon, bounds.min_lat)
    x_max, y_max = basemap(bounds.max_lon, bounds.max_lat)

    # The larger size makes the whole map fit; the other direction gets padding.
    cell = max((x_max - x_min) / width, (y_max - y_min) / height)

    columns_from_centre = np.arange(width) - (width - 1) / 2
    rows_from_centre = np.arange(height) - (height - 1) / 2
    return Grid(
        xs=(x_min + x_max) / 2 + columns_from_centre * cell,
        ys=(y_min + y_max) / 2 - rows_from_centre * cell,
        cell=cell,
    )


def land_fractions(land, grid):
    """Return an array [row, column] with each cell's share of land, 0 to 1."""
    half = grid.cell / 2
    margin = grid.cell / 4      # keeps the strip's cut edges away from the cells
    x_left = grid.xs[0] - half - margin
    x_right = grid.xs[-1] + half + margin

    fractions = np.zeros((len(grid.ys), len(grid.xs)))
    for row, y in enumerate(grid.ys):
        # Cut out this row's land first: checking each cell against a small
        # strip is much faster than checking it against the whole world.
        strip = land.intersection(
            box(x_left, y - half - margin, x_right, y + half + margin))
        if strip.is_empty:
            continue
        for column, x in enumerate(grid.xs):
            cell = box(x - half, y - half, x + half, y + half)
            fractions[row, column] = strip.intersection(cell).area / grid.cell ** 2
    return fractions


def coastlines(basemap, grid):
    """Return the outlines the page draws behind the dots.

    Each is {'lake': bool, 'points': [x0, y0, x1, y1, ...]}, measured in cells
    from the grid's top left corner, so the page can draw them at any size.
    """
    width, height = len(grid.xs), len(grid.ys)
    result = []
    for (xs, ys), kind in zip(basemap.coastpolygons, basemap.coastpolygontypes):
        if len(xs) < 3:
            continue
        x = (np.asarray(xs) - grid.left) / grid.cell
        y = (grid.top - np.asarray(ys)) / grid.cell

        outside = x.max() < -2 or x.min() > width + 2 or y.max() < -2 or y.min() > height + 2
        too_small = max(np.ptp(x), np.ptp(y)) < 0.03
        if outside or too_small:
            continue

        # Drop points that make no visible difference (0.02 of a cell)
        line = LineString(np.column_stack((x, y))).simplify(0.02, preserve_topology=False)
        points = np.asarray(line.coords)
        if len(points) >= 3:
            result.append({'lake': kind in LAKE_TYPES,
                           'points': points.round(3).ravel().tolist()})
    return result


def crop_box(basemap, bounds, grid):
    """Return the edges of the lat/lon bounds, in cells like coastlines()."""
    x_min, y_min = basemap(bounds.min_lon, bounds.min_lat)
    x_max, y_max = basemap(bounds.max_lon, bounds.max_lat)
    return {
        'left': (x_min - grid.left) / grid.cell,
        'right': (x_max - grid.left) / grid.cell,
        'top': (grid.top - y_max) / grid.cell,
        'bottom': (grid.top - y_min) / grid.cell,
    }


@lru_cache(maxsize=6)
def compute_map(width, height, bounds):
    """Return everything the page needs to draw a width x height map."""
    basemap, land = load_world(bounds)
    grid = make_grid(basemap, bounds, width, height)
    return {
        'width': width,
        'height': height,
        'land': land_fractions(land, grid).tolist(),
        'coastlines': coastlines(basemap, grid),
        'crop': crop_box(basemap, bounds, grid),
    }
