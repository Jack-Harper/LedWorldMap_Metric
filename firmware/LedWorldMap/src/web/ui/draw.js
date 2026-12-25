// The Draw module: painting on the preview.
//
// The board has more holes than LEDs. A brush stroke paints the LEDs behind the
// spot you touch, and the preview then shows the holes those LEDs light.

const SWATCHES = ['ff0000', 'ff8200', 'ffcd14', '28eb69', '00bec8', '00afff', '005aff', '8c28ff', 'ff3cb4', 'ffffff'];
const BRUSHES = [                    // radius in LED spacings; 0 = only the nearest LED
  { name: 'Brush: one LED', radius: 0 },
  { name: 'Brush: medium', radius: 1.05 },
  { name: 'Brush: large', radius: 2.1 },
];
const MAX_UNDO = 40;

// null, or while the Draw module is open:
//   {module, key, picture, color, brush, isErasing, undo, isMouseDown}
// picture has one entry per LED: a color like 'ff0000', or null if not painted.
let painter = null;
let lastPaintAt = 0;

// ------------------------------------------------------------------- controls

function paintControls(module, field) {
  if (!layout) return el('div', { textContent: 'Waiting for the map layout...' });
  painter = {
    module,
    key: field.key,
    picture: decodePicture(field.value),
    color: painter?.color || SWATCHES[0],
    brush: painter?.brush || 0,
    isErasing: false,
    undo: [],
    isMouseDown: false,
  };
  canvas.classList.add('painting');

  const swatches = SWATCHES.map(color => el('button', {
    className: 'swatch', title: '#' + color, style: 'background:#' + color,
    onclick: () => pickColor(color),
  }));
  const anyColor = el('input', {
    type: 'color', title: 'Any color',
    oninput: () => pickColor(anyColor.value.slice(1)),
  });
  const brush = el('select', { onchange: () => { painter.brush = brush.selectedIndex; } },
    ...BRUSHES.map(({ name }) => new Option(name)));
  brush.selectedIndex = painter.brush;

  const button = (textContent, title, onclick) => el('button', { className: 'button', textContent, title, onclick });
  const eraser = button('Eraser', 'Remove paint from the LEDs you touch', () => {
    painter.isErasing = !painter.isErasing;
    showSelection();
  });

  function pickColor(color) {
    painter.color = color;
    painter.isErasing = false;
    showSelection();
  }
  function showSelection() {
    swatches.forEach((swatch, i) =>
      swatch.classList.toggle('on', !painter.isErasing && SWATCHES[i] === painter.color));
    eraser.classList.toggle('on', painter.isErasing);
    anyColor.value = '#' + painter.color;
  }
  showSelection();

  return el('div', { className: 'paint' },
    el('div', { className: 'description', textContent: 'Tap or drag on the preview to paint.' }),
    el('div', { className: 'swatches' }, ...swatches, anyColor),
    el('div', { className: 'row' },
      brush,
      eraser,
      button('Undo', 'Undo the last stroke', undo),
      button('Fill the rest', 'Paint every LED that has no paint yet with the selected color', fillRest),
      button('Clear', 'Remove all paint', clearPicture)));
}

function rememberForUndo() {
  painter.undo.push([...painter.picture]);
  if (painter.undo.length > MAX_UNDO) painter.undo.shift();
}

function undo() {
  if (!painter.undo.length) return;
  painter.picture = painter.undo.pop();
  pictureChanged();
}

function fillRest() {
  rememberForUndo();
  painter.picture = painter.picture.map((color, led) => color || (isLedVisible(led) ? painter.color : null));
  pictureChanged();
}

function clearPicture() {
  if (!painter.picture.some(Boolean)) return;
  rememberForUndo();
  painter.picture.fill(null);
  pictureChanged();
}

// ------------------------------------------------ painting with mouse or finger

const canPaint = () => Boolean(painter && layout && !isSettingsPage() &&
  activeModule?.id === painter.module.id && state?.active === painter.module.id);

canvas.addEventListener('pointerdown', event => {
  if (!canPaint()) return;
  event.preventDefault();
  try { canvas.setPointerCapture(event.pointerId); } catch {}
  painter.isMouseDown = true;
  rememberForUndo();
  paintAt(event);
});
canvas.addEventListener('pointermove', event => {
  if (painter?.isMouseDown && canPaint()) paintAt(event);
});
for (const name of ['pointerup', 'pointercancel', 'pointerleave']) {
  canvas.addEventListener(name, () => { if (painter) painter.isMouseDown = false; });
}

function paintAt(event) {
  const color = painter.isErasing ? null : painter.color;
  const leds = ledsUnderBrush(event).filter(led => painter.picture[led] !== color);
  if (!leds.length) return;
  for (const led of leds) painter.picture[led] = color;
  pictureChanged();
}

function ledsUnderBrush(event) {
  const box = canvas.getBoundingClientRect();
  const scale = canvas.width / box.width;
  const touchX = (event.clientX - box.left) * scale;
  const touchY = (event.clientY - box.top) * scale;
  const spacing = cellSize() * (isBoardView() ? 1.9 : 1);        // about one LED apart
  const radius = BRUSHES[painter.brush].radius * spacing;

  const leds = [];
  let nearest = null;
  let nearestDistance = spacing * 1.2;                           // farther away: nothing
  for (let led = 0; led < ledCount(); led++) {
    if (!isLedVisible(led)) continue;
    const { x, y } = ledOnCanvas(led);
    const distance = Math.hypot(touchX - x, touchY - y);
    if (radius && distance <= radius) leds.push(led);
    if (distance <= nearestDistance) {
      nearest = led;
      nearestDistance = distance;
    }
  }
  if (!leds.length && nearest !== null) leds.push(nearest);
  return leds;
}

// Show the picture right away (the map catches up a moment later) and send it.
function pictureChanged() {
  const background = painter.module.fields.find(field => field.key === 'bg').value.replace('#', '');
  lastPaintAt = Date.now();
  showFrame(painter.picture.map(color => color || background).join(''));
  markChanged(painter.module);
  isPictureUnsent = true;
  sendPictureSoon();
}

// --------------------------------------------------------- sending the picture
// The newest picture is sent while you're still drawing: at most every 60 ms
// and one request at a time, so slow answers don't pile up.

let isPictureUnsent = false;
let sendTimer = null;
let sendingPicture = null;           // the request on its way, if any

function sendPictureSoon() {
  if (!sendTimer && !sendingPicture) sendTimer = setTimeout(sendPicture, 60);
}

async function sendPicture() {
  clearTimeout(sendTimer);
  sendTimer = null;
  if (!painter || !isPictureUnsent) {
    isPictureUnsent = false;
    return;
  }
  isPictureUnsent = false;
  const { module, key, picture } = painter;
  sendingPicture = sendValues(module.id, { [key]: encodePicture(picture) });
  try {
    Object.assign(module, await sendingPicture);
    if (module === activeModule) showPresets();
  } catch (error) {
    showError(error);
  }
  sendingPicture = null;
  if (isPictureUnsent) sendPictureSoon();
}

// Before saving: make sure the map has the last stroke.
async function finishPainting() {
  while (isPictureUnsent || sendingPicture) {
    if (sendingPicture) await wait(30);
    else await sendPicture();
  }
}

// True when the map has everything you painted, so its frames can be shown.
function isPaintingDone() {
  return !painter?.isMouseDown && !isPictureUnsent && !requestsRunning && !Object.keys(waiting).length;
}

// ------------------------------------------------------------ storing pictures
// A picture is one string: "ff0000,00ff00|..0011.1"
//   before the |  the colors used, up to 62
//   after it      one character per LED: . = not painted, else the color's number
// modules/draw.h reads the same format.

const COLOR_NUMBERS = '0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ';

function decodePicture(text) {
  const [colorList, pixels = ''] = text.split('|');
  const colors = colorList.split(',').map(color => color.replace('#', '').toLowerCase());
  return Array.from({ length: ledCount() }, (_, led) =>
    colors[COLOR_NUMBERS.indexOf(pixels[led] || '.')] || null);
}

function encodePicture(picture) {
  const colors = [];
  let pixels = '';
  for (const color of picture) {
    if (!color) {
      pixels += '.';
      continue;
    }
    let number = colors.indexOf(color);
    if (number < 0 && colors.length < COLOR_NUMBERS.length) number = colors.push(color) - 1;
    if (number < 0) number = nearestColor(colors, color);        // no room for more colors
    pixels += COLOR_NUMBERS[number];
  }
  return colors.length ? colors.join(',') + '|' + pixels.replace(/\.+$/, '') : '';
}

function nearestColor(colors, wanted) {
  const channels = color => [0, 2, 4].map(i => parseInt(color.slice(i, i + 2), 16));
  const target = channels(wanted);
  const distances = colors.map(color =>
    channels(color).reduce((sum, value, i) => sum + (value - target[i]) ** 2, 0));
  return distances.indexOf(Math.min(...distances));
}
