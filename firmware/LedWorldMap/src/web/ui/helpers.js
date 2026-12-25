// Small helpers used by the other scripts, and the data they share.

let state = null;          // GET /api/state: modules, which one is active, brightness...
let layout = null;         // GET /api/layout: where the LEDs and the holes are
let activeModule = null;   // GET /api/module: the active module with its settings
let presets = [];          // GET /api/presets: the saved settings

const $ = selector => document.querySelector(selector);

// Create an element: el('button', {className: 'button', textContent: 'Save'}, ...children)
function el(tag, properties = {}, ...children) {
  const element = Object.assign(document.createElement(tag), properties);
  element.append(...children);
  return element;
}

// Call the map's API. With a body it's a POST, without one a GET.
async function api(path, body) {
  const options = body === undefined ? {} : {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(body),
  };
  const response = await fetch(path, options);
  const result = await response.json().catch(() => ({}));
  if (!response.ok) throw new Error(result.error || response.status);
  return result;
}

// Show a short message at the bottom of the page.
let toastTimer = null;
function toast(message) {
  $('#toast').textContent = message;
  $('#toast').classList.add('show');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => $('#toast').classList.remove('show'), 1600);
}

function showError(error) {
  toast('Error: ' + error.message);
}

// Returns a function that waits until it hasn't been called for `ms`, then runs.
function debounce(action, ms) {
  let timer = null;
  return (...args) => {
    clearTimeout(timer);
    timer = setTimeout(() => action(...args), ms);
  };
}

const wait = ms => new Promise(resolve => setTimeout(resolve, ms));

// Things this browser remembers. Storage can be blocked, so errors are ignored.
function remember(key, value) {
  try { localStorage.setItem('ledmap.' + key, value); } catch {}
}
function recall(key) {
  try { return localStorage.getItem('ledmap.' + key); } catch { return null; }
}
