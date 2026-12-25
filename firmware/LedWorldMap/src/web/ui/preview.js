// The live preview of the map, in one of two views:
//   board  the front panel, each hole lit by the LEDs behind it (what you see)
//   leds   the bare LED grid (handy for wiring)

const canvas = $('#preview');
const ctx = canvas.getContext('2d');
let view = recall('view') || 'board';

let ledColors = new Uint8Array(0);   // red, green, blue of every LED
let lastFrame = '';                  // the map's last answer, to skip redrawing the same one

const isBoardView = () => Boolean(layout && layout.board && view === 'board');
const ledCount = () => layout.pos.length / 2;
const isLedVisible = led => layout.visible[led] === '1';

// ---------------------------------------------------------- size and position

function resizeCanvas() {
  if (!layout) return;
  // Both views use the board's shape, so switching doesn't change the height.
  const columns = layout.board ? layout.board.w + 1 : layout.w;
  const rows = layout.board ? layout.board.h + 1 : layout.h;
  canvas.width = canvas.clientWidth * (window.devicePixelRatio || 1);
  canvas.height = canvas.width * rows / columns;
  draw();
}

function setView(newView) {
  view = newView;
  remember('view', view);
  $('#boardView').classList.toggle('on', view === 'board');
  $('#ledView').classList.toggle('on', view !== 'board');
  resizeCanvas();
}
$('#boardView').onclick = () => setView('board');
$('#ledView').onclick = () => setView('leds');

// The size on the canvas of one hole (board view) or one LED cell (LED view)
function cellSize() {
  return isBoardView()
    ? canvas.width / (layout.board.w + 1)
    : Math.min(canvas.width / layout.w, canvas.height / layout.h);
}

// Where an LED sits behind the board, measured in holes
function ledOnBoard(led) {
  const { x0, y0, dx, dy } = layout.board;
  return { x: x0 + layout.pos[led * 2] * dx, y: y0 + layout.pos[led * 2 + 1] * dy };
}

// Where an LED is on the canvas, in the current view
function ledOnCanvas(led) {
  const cell = cellSize();
  if (isBoardView()) {
    const { x, y } = ledOnBoard(led);
    return { x: x * cell, y: y * cell };
  }
  const left = (canvas.width - cell * layout.w) / 2;
  const top = (canvas.height - cell * layout.h) / 2;
  return {
    x: left + (layout.pos[led * 2] + 0.5) * cell,
    y: top + (layout.pos[led * 2 + 1] + 0.5) * cell,
  };
}

// ------------------------------------------------------------------- drawing

function draw() {
  if (!layout) return;
  ctx.clearRect(0, 0, canvas.width, canvas.height);
  if (isBoardView()) drawBoard();
  else drawLeds();
}

function drawCircle(x, y, radius, color) {
  ctx.fillStyle = color;
  ctx.beginPath();
  ctx.arc(x, y, radius, 0, 2 * Math.PI);
  ctx.fill();
}

// Lifts very dark colors a bit, so the screen shows them
function screenColor(red, green, blue) {
  const brightest = Math.max(red, green, blue);
  const lift = brightest < 40 ? Math.min(3, 40 / (brightest || 1)) : 1;
  const channel = value => Math.floor(Math.min(255, value * lift));
  return `rgb(${channel(red)},${channel(green)},${channel(blue)})`;
}

function drawLeds() {
  const cell = cellSize();
  for (let led = 0; led < ledCount(); led++) {
    if (!isLedVisible(led)) continue;
    const { x, y } = ledOnCanvas(led);
    const [red, green, blue] = ledColors.subarray(led * 3, led * 3 + 3);
    const brightest = Math.max(red, green, blue);
    if (brightest > 20) {                              // a soft glow around it
      ctx.globalAlpha = 0.22;
      drawCircle(x, y, cell * 0.68, `rgb(${red},${green},${blue})`);
      ctx.globalAlpha = 1;
    }
    drawCircle(x, y, cell * 0.29, brightest ? screenColor(red, green, blue) : '#151a24');
  }
}

function drawBoard() {
  const cell = cellSize();
  ctx.drawImage(unlitBoard(), 0, 0);
  for (const hole of holes()) {
    let red = 0, green = 0, blue = 0;
    for (const { led, share } of hole.light) {
      red += ledColors[led * 3] * share;
      green += ledColors[led * 3 + 1] * share;
      blue += ledColors[led * 3 + 2] * share;
    }
    if (Math.max(red, green, blue) < 3) continue;      // stays unlit
    drawCircle(hole.x * cell, hole.y * cell, hole.radius * cell, screenColor(red, green, blue));
  }
}

// Every hole with its position, its radius and the light it gets: which LEDs
// shine through it, and the share of each one's color. This never changes, so
// it's worked out once.
let cachedHoles = null;
function holes() {
  if (cachedHoles) return cachedHoles;
  const REACH = 3;                                     // how far an LED's light spreads, in holes
  const RADIUS = { 1: 0.145, 2: 0.225, 3: 0.31 };      // small, medium, large
  const numbers = layout.board.holes;                  // column, row, size, column, row, size...

  cachedHoles = [];
  for (let i = 0; i < numbers.length; i += 3) {
    const hole = { x: numbers[i], y: numbers[i + 1], radius: RADIUS[numbers[i + 2]], light: [] };
    let nearest = Infinity;
    let total = 0;
    for (let led = 0; led < ledCount(); led++) {
      const { x, y } = ledOnBoard(led);
      const distance = Math.hypot(hole.x - x, hole.y - y);
      nearest = Math.min(nearest, distance);
      if (distance >= REACH) continue;
      const weight = (1 - distance / REACH) ** 2;      // closer LEDs count more
      hole.light.push({ led, share: weight });
      total += weight;
    }
    // Full brightness up to 1 hole from the nearest LED, fading out by 3.5 holes
    const fade = Math.max(0, Math.min(1, 1 - (nearest - 1) / 2.5));
    const brightness = fade * fade * (3 - 2 * fade);
    for (const light of hole.light) light.share *= brightness / total;
    cachedHoles.push(hole);
  }
  return cachedHoles;
}

// The dark board with all holes unlit. Drawn once for each canvas size.
let cachedBoard = null;
function unlitBoard() {
  const { width, height } = canvas;
  if (cachedBoard && cachedBoard.width === width && cachedBoard.height === height) return cachedBoard;
  cachedBoard = el('canvas', { width, height });
  const board = cachedBoard.getContext('2d');
  const cell = cellSize();
  board.fillStyle = '#07090d';
  board.fillRect(0, 0, width, height);
  board.fillStyle = '#1a1f29';
  for (const hole of holes()) {
    board.beginPath();
    board.arc(hole.x * cell, hole.y * cell, hole.radius * cell, 0, 2 * Math.PI);
    board.fill();
  }
  return cachedBoard;
}

// ------------------------------------------------------------------ live data

// A frame is one long string with 6 hex digits (rrggbb) for each LED.
function showFrame(frame) {
  lastFrame = frame;
  for (let i = 0; i < ledColors.length; i++) {
    ledColors[i] = parseInt(frame.slice(i * 2, i * 2 + 2), 16) || 0;
  }
  draw();
}

async function pollFrames() {
  // While you paint, the preview shows your strokes and the map's own frames
  // are ignored until it has them all (see draw.js).
  if (!document.hidden && isPaintingDone()) {
    const askedAt = Date.now();
    try {
      const frame = await (await fetch('/api/frame')).text();
      if (isPaintingDone() && askedAt > lastPaintAt && askedAt > lastSentAt && frame !== lastFrame) {
        showFrame(frame);
      }
    } catch {}
  }
  setTimeout(pollFrames, 700);
}

async function startPreview() {
  try {
    layout = await api('/api/layout');
    ledColors = new Uint8Array(ledCount() * 3);
    $('#viewButtons').hidden = !layout.board;
  } catch {}
  setView(view);
  window.onresize = resizeCanvas;
}
