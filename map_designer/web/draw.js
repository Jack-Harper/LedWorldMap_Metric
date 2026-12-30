// Draws the map. These functions take any canvas context, so the same code
// draws the map on the page and the bigger picture made by "Save PNG".
//
// Most take a "view", which app.js keeps up to date:
//   map            the server's answer: width, height, land, coastlines, crop
//   bounds         the lat/lon bounds the map was made with
//   layout         where the grid sits on the canvas (see fitGrid)
//   threshold      least share of land that gets a dot
//   dotSizes       dot diameters in mm, from least to most land
//   cellPitchMm    distance between two LEDs, in mm (scales the dots)
//   gridLineWidth  in pixels
//   show           {grid, dots, map, bounds}: what is switched on

const COLORS = {
  land: '#bbbbbb',
  water: '#ffffff',
  coast: '#888888',
  gridLines: '#bbbbbb',
  gridNumbers: '#666666',
  bounds: '#e05000',
  dots: '#000000',
  hover: '#2563eb',
};
const LAND_OPACITY = 0.55;
const FONT = '-apple-system, "Segoe UI", sans-serif';

// Space around the grid, in pixels. Row and column numbers go top and left.
const MARGIN = { left: 34, top: 24, right: 14, bottom: 14 };

// ------------------------------------------------------------------ layout

// Fit the grid in a canvas. Returns its top left corner (x, y) and the size of
// one cell, all in pixels.
export function fitGrid(map, canvasWidth, canvasHeight) {
  const roomX = canvasWidth - MARGIN.left - MARGIN.right;
  const roomY = canvasHeight - MARGIN.top - MARGIN.bottom;
  const cell = Math.max(1, Math.min(roomX / map.width, roomY / map.height));
  return {
    cell,
    x: MARGIN.left + (roomX - cell * map.width) / 2,
    y: MARGIN.top + (roomY - cell * map.height) / 2,
  };
}

// ----------------------------------------------------------- coastlines, grid

// Turn the server's lists of points into shapes the canvas can draw.
export function makeCoastlineShapes(coastlines) {
  return coastlines.map(({ lake, points }) => {
    const path = new Path2D();
    for (let i = 0; i < points.length; i += 2) path.lineTo(points[i], points[i + 1]);
    path.closePath();
    return { lake, path };
  });
}

export function drawBackground(ctx, view) {
  if (view.show.map) drawCoastlines(ctx, view);
  if (view.show.grid) {
    drawGridLines(ctx, view);
    drawGridNumbers(ctx, view);
  }
}

function drawCoastlines(ctx, { map, layout }) {
  ctx.save();
  // Coastlines are measured in cells, so scale the canvas to match.
  ctx.translate(layout.x, layout.y);
  ctx.scale(layout.cell, layout.cell);
  ctx.beginPath();
  ctx.rect(-0.3, -0.3, map.width + 0.6, map.height + 0.6);
  ctx.clip();

  ctx.globalAlpha = LAND_OPACITY;
  for (const { lake, path } of map.shapes) {
    ctx.fillStyle = lake ? COLORS.water : COLORS.land;
    ctx.fill(path);
  }

  ctx.globalAlpha = 1;
  ctx.strokeStyle = COLORS.coast;
  ctx.lineWidth = 0.6 / layout.cell;
  ctx.lineJoin = 'round';
  for (const { path } of map.shapes) ctx.stroke(path);
  ctx.restore();
}

// The lines run through the middle of the cells, so each dot is on a crossing.
function drawGridLines(ctx, { map, layout, gridLineWidth }) {
  const { x: left, y: top, cell } = layout;
  ctx.save();
  ctx.strokeStyle = COLORS.gridLines;
  ctx.lineWidth = gridLineWidth;
  ctx.beginPath();
  for (let column = 0; column < map.width; column++) {
    const x = left + (column + 0.5) * cell;
    ctx.moveTo(x, top);
    ctx.lineTo(x, top + map.height * cell);
  }
  for (let row = 0; row < map.height; row++) {
    const y = top + (row + 0.5) * cell;
    ctx.moveTo(left, y);
    ctx.lineTo(left + map.width * cell, y);
  }
  ctx.stroke();
  ctx.restore();
}

function drawGridNumbers(ctx, { map, layout }) {
  const { x: left, y: top, cell } = layout;
  // On small cells, skip some numbers so they don't overlap.
  const step = cell >= 11 ? 1 : cell >= 6 ? 2 : 5;
  const isShown = number => number === 1 || number % step === 0;
  const fontSize = Math.max(7, Math.min(11, cell * 0.42));
  const gap = 0.15 * cell;

  ctx.save();
  ctx.fillStyle = COLORS.gridNumbers;
  ctx.font = `${fontSize}px ${FONT}`;

  ctx.textAlign = 'center';
  ctx.textBaseline = 'bottom';
  for (let column = 1; column <= map.width; column++) {
    if (isShown(column)) ctx.fillText(column, left + (column - 0.5) * cell, top - gap);
  }
  ctx.textAlign = 'right';
  ctx.textBaseline = 'middle';
  for (let row = 1; row <= map.height; row++) {
    if (isShown(row)) ctx.fillText(row, left - gap, top + (row - 0.5) * cell);
  }
  ctx.restore();
}

// -------------------------------------------------------------------- dots

// A dot's diameter as a share of the cell: its size in millimetres divided
// by the LED pitch (the distance between two cells), also in millimetres.
export function dotDiameter(sizeMm, cellPitchMm) {
  return sizeMm / cellPitchMm;
}

// The range between the threshold and 100% land is split evenly between the
// dot sizes. Returns which size a cell gets.
function sizeIndex(land, { threshold, dotSizes }) {
  const position = (land - threshold) / Math.max(1 - threshold, 1e-9);     // 0 to 1
  return Math.min(Math.floor(position * dotSizes.length), dotSizes.length - 1);
}

// Returns how many dots of each size were drawn.
export function drawDots(ctx, view) {
  const { map, layout, threshold, dotSizes, cellPitchMm } = view;
  const counts = dotSizes.map(() => 0);
  const paths = dotSizes.map(() => new Path2D());

  map.land.forEach((cells, row) => cells.forEach((land, column) => {
    if (land < threshold) return;
    const index = sizeIndex(land, view);
    const radius = dotDiameter(dotSizes[index], cellPitchMm) / 2 * layout.cell;
    const x = layout.x + (column + 0.5) * layout.cell;
    const y = layout.y + (row + 0.5) * layout.cell;
    paths[index].moveTo(x + radius, y);
    paths[index].arc(x, y, radius, 0, Math.PI * 2);
    counts[index]++;
  }));

  ctx.fillStyle = COLORS.dots;
  for (const path of paths) ctx.fill(path);
  return counts;
}

// ------------------------------------------------------------ bounds, hover

export function drawBounds(ctx, { map, layout, bounds }) {
  const left = layout.x + map.crop.left * layout.cell;
  const right = layout.x + map.crop.right * layout.cell;
  const top = layout.y + map.crop.top * layout.cell;
  const bottom = layout.y + map.crop.bottom * layout.cell;
  const labelX = left + (right - left) * 0.02;
  const labelY = bottom - (bottom - top) * 0.02;
  const upward = -Math.PI / 2;

  ctx.save();
  ctx.strokeStyle = COLORS.bounds;
  ctx.lineWidth = 1.5;
  ctx.setLineDash([6, 4]);
  ctx.strokeRect(left, top, right - left, bottom - top);

  ctx.font = `10px ${FONT}`;
  drawLabel(ctx, `  ${formatNumber(bounds.minLat)}°`, labelX, bottom, 'bottom');
  drawLabel(ctx, `  ${formatNumber(bounds.maxLat)}°`, labelX, top, 'top');
  drawLabel(ctx, ` ${formatNumber(bounds.minLon)}°`, left, labelY, 'top', upward);
  drawLabel(ctx, ` ${formatNumber(bounds.maxLon)}°`, right, labelY, 'bottom', upward);
  ctx.restore();
}

// Text on a white box. "baseline" says which edge of the text is at y.
function drawLabel(ctx, text, x, y, baseline, angle = 0) {
  const height = 12;
  ctx.save();
  ctx.translate(x, y);
  ctx.rotate(angle);
  ctx.fillStyle = 'rgba(255, 255, 255, .92)';
  ctx.fillRect(-1, baseline === 'bottom' ? -height : 0, ctx.measureText(text).width + 2, height);
  ctx.fillStyle = COLORS.bounds;
  ctx.textBaseline = baseline;
  ctx.fillText(text, 0, 0);
  ctx.restore();
}

export function drawHover(ctx, { layout }, { row, column }) {
  const { x, y, cell } = layout;
  ctx.strokeStyle = COLORS.hover;
  ctx.lineWidth = 2;
  ctx.strokeRect(x + column * cell + 1, y + row * cell + 1, cell - 2, cell - 2);
}

// ----------------------------------------------------------------- picture

// Draw what's on the page to a new canvas, about 3200 pixels wide.
export function drawPicture(view) {
  const { map, layout } = view;
  const width = map.width * layout.cell + MARGIN.left + MARGIN.right;
  const height = map.height * layout.cell + MARGIN.top + MARGIN.bottom;
  const scale = Math.min(6, Math.max(2, 3200 / width));

  const canvas = document.createElement('canvas');
  canvas.width = Math.round(width * scale);
  canvas.height = Math.round(height * scale);
  const ctx = canvas.getContext('2d');
  ctx.fillStyle = COLORS.water;
  ctx.fillRect(0, 0, canvas.width, canvas.height);

  ctx.scale(scale, scale);
  ctx.translate(MARGIN.left - layout.x, MARGIN.top - layout.y);
  drawBackground(ctx, view);
  if (view.show.dots) drawDots(ctx, view);
  if (view.show.bounds) drawBounds(ctx, view);
  return canvas;
}

// ----------------------------------------------------------------- helpers

// Up to 6 decimals, without trailing zeros.
export function formatNumber(value) {
  return String(Number(Number(value).toFixed(6)));
}

// Latitude and longitude of the middle of a cell.
export function cellLatLon({ map, bounds }, row, column) {
  const { left, right, top, bottom } = map.crop;
  const across = (column + 0.5 - left) / (right - left);       // 0 = min lon, 1 = max lon
  const down = (row + 0.5 - top) / (bottom - top);             // 0 = max lat, 1 = min lat

  const lon = bounds.minLon + across * (bounds.maxLon - bounds.minLon);
  const yTop = latToMiller(bounds.maxLat);
  const yBottom = latToMiller(bounds.minLat);
  return {
    lat: millerToLat(yTop - down * (yTop - yBottom)),
    lon: ((lon + 180) % 360 + 360) % 360 - 180,                // back into -180 to 180
  };
}

// The Miller projection: how far up the map a latitude is, and the reverse.
function latToMiller(degrees) {
  return 1.25 * Math.log(Math.tan(Math.PI / 4 + 0.4 * degrees * Math.PI / 180));
}
function millerToLat(y) {
  return (Math.atan(Math.exp(y / 1.25)) - Math.PI / 4) / 0.4 * 180 / Math.PI;
}
