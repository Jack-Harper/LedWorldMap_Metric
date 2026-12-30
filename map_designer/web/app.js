// The designer page: reads the controls, asks the server for a new map when the
// grid size or bounds change, and redraws. The drawing itself is in draw.js.

import {
  cellLatLon, dotDiameter, drawBackground, drawBounds, drawDots, drawHover,
  drawPicture, fitGrid, formatNumber, makeCoastlineShapes,
} from './draw.js';

const MAX_GRID_SIZE = 250;
const DEFAULT_LINE_WIDTH = 1;

const $ = id => document.getElementById(id);
const defaults = await (await fetch('/api/defaults')).json();

// Everything needed to draw the map; the fields are described in draw.js.
const view = {
  map: null,                 // null until the first map arrives
  bounds: null,
  layout: null,
  threshold: defaults.threshold,
  dotSizes: [...defaults.dotSizes],
  cellPitchMm: 1000 / defaults.ledsPerMeter,   // 30 LEDs/m: 33.33 mm, 60: 16.67
  gridLineWidth: DEFAULT_LINE_WIDTH,
  show: { grid: true, dots: true, map: true, bounds: true },
};
let hoveredCell = null;      // {row, column} under the mouse

// ----------------------------------------------------------------- drawing
// Three canvases on top of each other, so that moving the mouse only redraws
// the top one.

const mapArea = $('mapArea');
const canvases = {
  background: $('backgroundCanvas'),
  dots: $('dotsCanvas'),
  top: $('topCanvas'),
};

function clearCanvas(canvas) {
  const ctx = canvas.getContext('2d');
  const pixelRatio = window.devicePixelRatio || 1;       // 2 on a Retina screen
  ctx.setTransform(1, 0, 0, 1, 0, 0);
  ctx.clearRect(0, 0, canvas.width, canvas.height);
  ctx.setTransform(pixelRatio, 0, 0, pixelRatio, 0, 0);
  return ctx;
}

function redrawBackground() {
  if (view.map) drawBackground(clearCanvas(canvases.background), view);
}

function redrawDots() {
  if (!view.map) return;
  const counts = drawDots(clearCanvas(canvases.dots), view);
  $('dotCount').textContent = counts.reduce((sum, count) => sum + count, 0);
  updateSizeRows(counts);
}

function redrawTop() {
  if (!view.map) return;
  const ctx = clearCanvas(canvases.top);
  if (view.show.bounds) drawBounds(ctx, view);
  if (hoveredCell) drawHover(ctx, view, hoveredCell);
}

function redrawAll() {
  if (!view.map) return;
  view.layout = fitGrid(view.map, mapArea.clientWidth, mapArea.clientHeight);
  redrawBackground();
  redrawDots();
  redrawTop();
}

new ResizeObserver(() => {
  const pixelRatio = window.devicePixelRatio || 1;
  for (const canvas of Object.values(canvases)) {
    canvas.width = Math.round(mapArea.clientWidth * pixelRatio);
    canvas.height = Math.round(mapArea.clientHeight * pixelRatio);
  }
  redrawAll();
}).observe(mapArea);

// -------------------------------------------------- info box under the mouse

const tip = $('tip');

function setHoveredCell(cell) {
  const changed = cell?.row !== hoveredCell?.row || cell?.column !== hoveredCell?.column;
  hoveredCell = cell;
  tip.hidden = !cell;
  if (changed) redrawTop();
}

canvases.top.addEventListener('mouseleave', () => setHoveredCell(null));
canvases.top.addEventListener('mousemove', event => {
  if (!view.map) return;
  const { map, layout } = view;
  const x = event.offsetX;
  const y = event.offsetY;
  const column = Math.floor((x - layout.x) / layout.cell);
  const row = Math.floor((y - layout.y) / layout.cell);
  const isOnGrid = column >= 0 && row >= 0 && column < map.width && row < map.height;
  if (!isOnGrid) return setHoveredCell(null);
  setHoveredCell({ row, column });

  const { lat, lon } = cellLatLon(view, row, column);
  tip.innerHTML = `
    <b>col ${column + 1} · row ${row + 1}</b><br>
    land <b>${(map.land[row][column] * 100).toFixed(1)}%</b><br>
    <span class="dim">lat ${lat.toFixed(2)}°, lon ${lon.toFixed(2)}°</span>`;

  // Next to the mouse, but inside the map
  const fitsBelow = y + 16 + tip.offsetHeight <= mapArea.clientHeight;
  tip.style.left = `${Math.min(x + 16, mapArea.clientWidth - tip.offsetWidth - 8)}px`;
  tip.style.top = `${fitsBelow ? y + 16 : y - tip.offsetHeight - 12}px`;
});

// --------------------------------------------------------------- View card

function onSwitch(id, name, redraw) {
  $(id).addEventListener('change', event => {
    view.show[name] = event.target.checked;
    redraw();
  });
}
onSwitch('showGrid', 'grid', redrawBackground);
onSwitch('showMap', 'map', redrawBackground);
onSwitch('showBounds', 'bounds', redrawTop);
onSwitch('showDots', 'dots', () => { canvases.dots.hidden = !view.show.dots; });

function setGridLineWidth(width) {
  view.gridLineWidth = width;
  $('lineWidth').value = width;
  $('lineWidthText').textContent = `${formatNumber(width)} px`;
  redrawBackground();
}
$('lineWidth').addEventListener('input', event => setGridLineWidth(Number(event.target.value)));

// ------------------------------------------------------- LED strip card
// The cell pitch in mm follows from the strip's LED density.

$('ledDensity').value = defaults.ledsPerMeter;
$('ledDensity').addEventListener('change', event => {
  view.cellPitchMm = 1000 / Number(event.target.value);
  redrawDots();
});

// --------------------------------------------------------------- Dots card

// The number typed in a box, or NaN if it's empty or not a number.
function readNumber(input) {
  return input.value.trim() === '' ? NaN : Number(input.value);
}

function markInvalid(input, isInvalid) {
  input.classList.toggle('invalid', isInvalid);
}

// The slider and the number box show the same threshold. The one being used is
// left alone, so that typing isn't interrupted.
function setThreshold(threshold, usedInput) {
  view.threshold = threshold;
  for (const input of [$('thresholdSlider'), $('thresholdNumber')]) {
    if (input !== usedInput) input.value = formatNumber(threshold);
    markInvalid(input, false);
  }
  redrawDots();
}
for (const input of [$('thresholdSlider'), $('thresholdNumber')]) {
  input.addEventListener('input', () => {
    const threshold = readNumber(input);
    if (threshold >= 0 && threshold <= 1) setThreshold(threshold, input);
    else markInvalid(input, true);
  });
}

// One row per dot size: preview, size, share of land, number of dots, remove
function buildSizeRows() {
  const rows = view.dotSizes.map((size, index) => {
    const row = $('sizeRowTemplate').content.firstElementChild.cloneNode(true);
    const input = row.querySelector('input');
    input.value = formatNumber(size);
    input.setAttribute('aria-label', `Dot diameter ${index + 1} in mm`);
    input.addEventListener('input', () => {
      const newSize = readNumber(input);
      const isValid = newSize > 0 && newSize <= view.cellPitchMm;
      markInvalid(input, !isValid);
      if (!isValid) return;
      view.dotSizes[index] = newSize;
      redrawDots();
    });

    const removeButton = row.querySelector('button');
    removeButton.disabled = view.dotSizes.length === 1;
    removeButton.addEventListener('click', () => {
      view.dotSizes.splice(index, 1);
      buildSizeRows();
    });
    return row;
  });
  $('sizeRows').replaceChildren(...rows);
  redrawDots();
}

function updateSizeRows(counts) {
  const percent = share => Math.round(share * 1000) / 10;
  const step = (1 - view.threshold) / view.dotSizes.length;
  [...$('sizeRows').children].forEach((row, index) => {
    const from = view.threshold + step * index;
    row.querySelector('.range b').textContent = `${percent(from)}–${percent(from + step)}%`;
    row.querySelector('.count b').textContent = counts[index];
    const diameter = dotDiameter(view.dotSizes[index], view.cellPitchMm) * 28;
    row.querySelector('.preview').style.setProperty(
      '--diameter', `${Math.min(28, Math.max(2, diameter))}px`);
  });
}

$('addSize').addEventListener('click', () => {
  view.dotSizes.push(Math.min(Math.round(view.cellPitchMm),
                             Math.round(view.dotSizes.at(-1) * 1.4)));
  buildSizeRows();
});

// ------------------------------------------------- Grid size, bounds cards
// These need a new map from the server. A new grid size takes about a second,
// so it's applied when you stop typing. New bounds take longer and wait for the
// Redraw button.

const SIZE_FIELDS = ['width', 'height'];
const BOUNDS_FIELDS = ['minLat', 'maxLat', 'minLon', 'maxLon'];
const FIELDS = [...SIZE_FIELDS, ...BOUNDS_FIELDS];

let shownParams = null;      // the values of FIELDS the current map was made with
let latestRequest = 0;
let typingTimer = null;

const isSame = (fields, a, b) => fields.every(field => a[field] === b[field]);

// Returns {params} or, if something is wrong, {error} (and marks the boxes).
function readParams() {
  const params = Object.fromEntries(FIELDS.map(field => [field, readNumber($(field))]));
  const { width, height, minLat, maxLat, minLon, maxLon } = params;
  const isGridSize = size => Number.isInteger(size) && size >= 1 && size <= MAX_GRID_SIZE;
  const sizeError = `must be a whole number from 1 to ${MAX_GRID_SIZE}`;

  const checks = [
    ...FIELDS.map(field =>
      [Number.isFinite(params[field]), [field], `${$(field).labels[0].textContent} needs a number`]),
    [isGridSize(width), ['width'], `Map width ${sizeError}`],
    [isGridSize(height), ['height'], `Map height ${sizeError}`],
    [-90 <= minLat && minLat < maxLat && maxLat <= 90, ['minLat', 'maxLat'],
      'Latitude must satisfy -90 ≤ min < max ≤ 90'],
    [minLon < maxLon, ['minLon', 'maxLon'], 'Min lon must be less than max lon'],
    [maxLon - minLon <= 360, ['minLon', 'maxLon'], 'Longitude range cannot exceed 360°'],
  ];
  const failed = checks.find(([isOk]) => !isOk);
  const [, badFields = [], error] = failed ?? [];
  for (const field of FIELDS) markInvalid($(field), badFields.includes(field));
  return failed ? { error } : { params };
}

function setStatus(message, kind = '') {
  $('status').textContent = message;
  $('status').className = `status ${kind}`;
}

function onFieldInput() {
  clearTimeout(typingTimer);
  const { params, error } = readParams();
  const isChanged = Boolean(params && shownParams && !isSame(FIELDS, params, shownParams));
  $('redraw').classList.toggle('pending', isChanged);

  if (error) {
    setStatus(error, 'error');
  } else if (!isChanged) {
    setStatus('');
  } else if (isSame(BOUNDS_FIELDS, params, shownParams)) {
    setStatus('Applying grid size…', 'pending');
    typingTimer = setTimeout(() => loadMap(params), 500);
  } else {
    setStatus('Bounds changed — press Redraw Map to apply', 'pending');
  }
}

function redrawMap() {
  const { params, error } = readParams();
  if (error) setStatus(error, 'error');
  else loadMap(params);
}

for (const field of FIELDS) {
  $(field).addEventListener('input', onFieldInput);
  $(field).addEventListener('keydown', event => { if (event.key === 'Enter') redrawMap(); });
}
$('redraw').addEventListener('click', redrawMap);

async function post(url, data) {
  const response = await fetch(url, { method: 'POST', body: JSON.stringify(data) });
  const result = await response.json();
  if (!response.ok) throw new Error(result.error);
  return result;
}

function showLoading(isLoading, isNewBounds) {
  mapArea.classList.toggle('loading', isLoading);
  $('redraw').disabled = isLoading;
  $('loadingText').textContent = isNewBounds ? 'Loading coastlines…' : 'Recomputing land mask…';
  $('loadingNote').textContent = isNewBounds ? 'New bounds take 5–10 s the first time' : '';
}

async function loadMap(params) {
  clearTimeout(typingTimer);
  const request = ++latestRequest;
  const isNewBounds = !shownParams || !isSame(BOUNDS_FIELDS, params, shownParams);
  showLoading(true, isNewBounds);

  let map, error;
  try {
    map = await post('/api/compute', params);
  } catch (e) {
    error = e;
  }
  if (request !== latestRequest) return;       // a newer request has replaced this one

  showLoading(false);
  if (error) return setStatus(error.message, 'error');

  map.shapes = makeCoastlineShapes(map.coastlines);
  view.map = map;
  view.bounds = params;
  shownParams = params;
  setHoveredCell(null);
  $('gridSize').textContent = `${map.width} × ${map.height}`;
  redrawAll();
  onFieldInput();                              // the boxes may have changed meanwhile
}

// ------------------------------------------------------------ Save and Reset

let toastTimer = null;
function showToast(message) {
  $('toast').textContent = message;
  $('toast').classList.add('show');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => $('toast').classList.remove('show'), 4500);
}

$('save').addEventListener('click', async () => {
  if (!view.map) return;
  const png = drawPicture(view).toDataURL('image/png');
  try {
    const { name } = await post('/api/save', { png });
    showToast(`Saved ${name} in the map_designer folder`);
  } catch {
    // The server can't save it (stopped, for example), so download it instead.
    const link = document.createElement('a');
    link.href = png;
    link.download = 'led_world_map.png';
    link.click();
    showToast('Downloaded led_world_map.png');
  }
});

function resetToDefaults() {
  for (const field of FIELDS) $(field).value = formatNumber(defaults[field]);
  view.dotSizes = [...defaults.dotSizes];
  $('ledDensity').value = defaults.ledsPerMeter;
  view.cellPitchMm = 1000 / defaults.ledsPerMeter;
  buildSizeRows();
  setThreshold(defaults.threshold);
  setGridLineWidth(DEFAULT_LINE_WIDTH);
  redrawMap();
}
$('reset').addEventListener('click', resetToDefaults);

resetToDefaults();           // also loads the first map
