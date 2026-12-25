// The main page: the module buttons, the active module's settings, and the
// saved settings ("presets").

// -------------------------------------------------------------------- modules

let isOffline = false;
let lastVisibleModule = null;        // where to go when the wiring test stops
let reloadTimer = null;

const visibleModules = () => state ? state.modules.filter(module => !module.hidden) : [];

async function loadState() {
  try {
    state = await api('/api/state');
  } catch {
    if (!isOffline) toast('Map not reachable - retrying...');
    isOffline = true;
    return;
  }
  if (isOffline) toast('Connected again');
  isOffline = false;

  const active = state.modules.find(module => module.id === state.active) || {};
  if (!active.hidden) lastVisibleModule = state.active;

  $('#power').checked = state.power;
  $('#gamma').checked = state.gamma;
  if (document.activeElement !== $('#brightness')) {
    $('#brightness').value = state.brightness;
    showBrightness(state.brightness);
  }

  $('#loading').hidden = !state.loading;
  $('#loadingText').textContent = 'Loading ' + (active.name || 'data');
  if (state.loading && !reloadTimer) {                 // check again soon
    reloadTimer = setTimeout(() => { reloadTimer = null; loadState(); }, 1000);
  }

  showModuleButtons();
  if (!activeModule || activeModule.id !== state.active) loadModule(state.active);
  showWiringTest();
}

function showModuleButtons() {
  const modules = visibleModules();
  const box = $('#modules');
  if (box.children.length !== modules.length) {
    box.replaceChildren(...modules.map(({ id, name }) =>
      el('button', { className: 'module', textContent: name, onclick: () => activate(id) })));
  }
  modules.forEach(({ id }, i) => box.children[i].classList.toggle('on', id === state.active));
}

async function activate(id) {
  await api('/api/state', { active: id });
  await loadState();
}

function stopWiringTest() {
  return activate(lastVisibleModule || visibleModules()[0].id);
}

// ------------------------------------------------------- the module's settings

async function loadModule(id) {
  activeModule = await api('/api/module?id=' + id);
  showModule();
  showPresets();
}

function showModule() {
  canvas.classList.remove('painting');
  if (painter && painter.module.id !== activeModule.id) painter = null;

  const box = $('#moduleSettings');
  const title = el('h2', { textContent: activeModule.name });
  const description = el('p', { className: 'description', textContent: activeModule.description });
  if (activeModule.id === 'wiring') {
    const stop = el('button', { className: 'button primary', textContent: 'Stop wiring test', onclick: stopWiringTest });
    box.replaceChildren(
      el('div', { className: 'title-row' }, title),
      description,
      el('div', { className: 'row above-fields' }, stop));
  } else {
    box.replaceChildren(el('div', { className: 'title-row' }, title, saveControls()), description);
  }
  showFields(box, activeModule);
}

// Reset, a name and Save, next to the module's title
function saveControls() {
  return el('div', { className: 'row save-controls' },
    el('button', { className: 'button', textContent: 'Reset', onclick: resetModule }),
    el('input', {
      id: 'presetName', type: 'text', maxLength: 40, placeholder: 'Name',
      value: activeModule.preset ? activeModule.preset.name : '',
      onkeydown: event => { if (event.key === 'Enter') savePreset(); },
    }),
    el('button', { className: 'button primary', textContent: 'Save', onclick: savePreset }));
}

async function resetModule() {
  try {
    activeModule = await api('/api/module/reset?id=' + activeModule.id, {});
    showModule();
    showPresets();
  } catch (error) {
    showError(error);
  }
}

// ----------------------------------------------------------- settings controls
// The map describes each module's settings as a list of fields (see Field in
// core/module.h). These functions build a control for each one.

function showFields(box, module) {
  const fields = module.fields.filter(field => field.type !== 'hidden');
  while (fields.length) {
    // Colors that follow each other share one row.
    let colors = fields.findIndex(field => field.type !== 'color');
    if (colors < 0) colors = fields.length;
    if (colors > 1) {
      box.append(colorsRow(module, fields.splice(0, colors)));
      continue;
    }
    const field = fields.shift();
    if (field.type === 'note') {
      box.append(el('div', { className: 'note', textContent: field.label }));
      continue;
    }
    box.append(el('div', { className: field.type === 'paint' ? 'field wide' : 'field' },
      el('label', { textContent: field.label }),
      CONTROLS[field.type](module, field)));
  }
}

function colorsRow(module, fields) {
  const pickers = fields.map(field => el('label', { className: 'color' },
    colorInput(module, field),
    el('span', { textContent: field.label })));
  return el('div', { className: 'field' },
    el('label', { textContent: 'Colors' }),
    el('div', { className: 'colors' }, ...pickers));
}

function colorInput(module, field) {
  return el('input', {
    type: 'color', value: field.value,
    oninput: event => changeSetting(module, field.key, event.target.value),
  });
}

const CONTROLS = {
  color(module, field) {
    return el('div', { className: 'row' }, colorInput(module, field));
  },

  range(module, field) {
    const valueText = value => value + (field.unit || '');
    const text = el('span', { className: 'value', textContent: valueText(field.value) });
    const slider = el('input', {
      type: 'range', min: field.min, max: field.max, step: field.step || 1, value: field.value,
      oninput: () => {
        text.textContent = valueText(slider.value);
        changeSetting(module, field.key, Number(slider.value));
      },
    });
    return el('div', { className: 'row slider' }, slider, text);
  },

  bool(module, field) {
    const box = el('input', {
      type: 'checkbox', checked: field.value,
      onchange: () => changeSetting(module, field.key, box.checked),
    });
    return el('div', { className: 'row' }, el('label', { className: 'switch' }, box, el('span')));
  },

  select(module, field) {
    const options = field.options.map(([value, text]) => new Option(text, value));
    const list = el('select', {
      // The choice can change which other settings are shown, so show them again.
      onchange: () => changeSetting(module, field.key, list.value, true),
    }, ...options);
    list.value = field.value;
    return el('div', { className: 'row' }, list);
  },

  paint(module, field) {
    return paintControls(module, field);               // see draw.js
  },
};

// ------------------------------------------------------------ sending changes
// A change waits until you've stopped for 250 ms, so that dragging a slider
// doesn't send every step.

const waiting = {};          // module id -> {values, showAgain} not sent yet
const sendLater = {};        // module id -> its delayed sendChanges
let requestsRunning = 0;
let lastSentAt = 0;          // when the map last confirmed a change

function changeSetting(module, key, value, showAgain = false) {
  const changes = waiting[module.id] ??= { values: {}, showAgain: false };
  changes.values[key] = value;
  changes.showAgain ||= showAgain;
  markChanged(module);
  sendLater[module.id] ??= debounce(id => sendChanges(id).catch(showError), 250);
  sendLater[module.id](module.id);
}

// "dirty" = changed, but not saved
function markChanged(module) {
  if (module !== activeModule || module.dirty) return;
  module.dirty = true;
  showPresets();
}

async function sendChanges(id) {
  const changes = waiting[id];
  if (!changes) return;
  delete waiting[id];
  const answer = await sendValues(id, changes.values);

  if (activeModule && activeModule.id === id) {
    Object.assign(activeModule, answer);
    if (changes.showAgain) showModule();
    showPresets();
  }
  if (wiring && wiring.id === id) {
    Object.assign(wiring, answer);
    if (changes.showAgain) showWiringFields();
  }
}

async function sendValues(id, values) {
  requestsRunning++;
  try {
    return await api('/api/module?id=' + id, values);
  } finally {
    requestsRunning--;
    lastSentAt = Date.now();
  }
}

// ------------------------------------------------------------- saved settings

async function loadPresets() {
  try { presets = await api('/api/presets'); } catch {}
  showPresets();
}

function showPresets() {
  if (!presets.length) {
    $('#presets').replaceChildren(el('span', { className: 'description', textContent: 'Nothing saved yet.' }));
    return;
  }
  $('#presets').replaceChildren(...presets.map(preset => el('div', {
    className: isShowing(preset) ? 'preset on' : 'preset',
    onclick: () => applyPreset(preset),
  },
    preset.name,
    el('small', { textContent: preset.moduleName }),
    el('button', {
      className: 'delete', title: 'Delete', textContent: '×',
      onclick: event => { event.stopPropagation(); deletePreset(preset); },
    }))));
}

// Is the map showing this preset, without changes?
function isShowing(preset) {
  const module = activeModule;
  return Boolean(module && module.id === state?.active && module.id === preset.module &&
    module.preset?.id === preset.id && !module.dirty);
}

async function savePreset() {
  const name = $('#presetName').value.trim();
  if (!name) {
    toast('Type a name first');
    $('#presetName').focus();
    return;
  }
  const exists = presets.some(preset => preset.module === activeModule.id && preset.name === name);
  if (exists && !confirm(`Update the saved "${name}" with these settings?`)) return;
  try {
    await finishPainting();
    await sendChanges(activeModule.id);                // don't wait for the delay
    presets = await api('/api/presets', { module: activeModule.id, name });
    toast(exists ? 'Updated' : 'Saved');
    await loadModule(activeModule.id);
  } catch (error) {
    showError(error);
  }
}

async function applyPreset(preset) {
  try {
    presets = await api('/api/presets/apply', { id: preset.id });
    await loadState();
    await loadModule(preset.module);
  } catch (error) {
    showError(error);
  }
}

async function deletePreset(preset) {
  if (!confirm(`Delete "${preset.name}"?`)) return;
  try {
    presets = await api('/api/presets/delete', { id: preset.id });
    if (activeModule?.preset?.id === preset.id) await loadModule(activeModule.id);
    showPresets();
    toast('Deleted');
  } catch (error) {
    showError(error);
  }
}
