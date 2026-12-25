// The header (power, dark/light) and the Settings page: brightness, wiring
// test, device info, firmware update, restart.

// ---------------------------------------------------------- switching the page

const isSettingsPage = () => location.hash === '#settings';

function showPage() {
  const isSettings = isSettingsPage();
  $('#mainPage').hidden = isSettings;
  $('#settingsPage').hidden = !isSettings;
  $('#pageLink').textContent = isSettings ? '← Back' : 'Settings';
  $('#pageLink').href = isSettings ? '#' : '#settings';
  window.scrollTo(0, 0);
  if (isSettings) {
    loadDevice();
    showWiringTest();
  }
}
window.onhashchange = showPage;

// ----------------------------------------------- power, brightness, dark/light

$('#power').onchange = event => api('/api/state', { power: event.target.checked });

$('#gamma').onchange = async event => {
  const gamma = event.target.checked;
  await api('/api/state', { gamma });
  toast(gamma ? 'Gamma correction on' : 'Gamma correction off');
};

function showBrightness(brightness) {                  // 0 to 255
  $('#brightnessText').textContent = Math.round(brightness / 2.55) + '%';
}
const sendBrightness = debounce(brightness => api('/api/state', { brightness }), 150);
$('#brightness').oninput = event => {
  showBrightness(event.target.value);
  sendBrightness(Number(event.target.value));
};

function setTheme(theme) {
  document.documentElement.dataset.theme = theme;      // style.css shows the matching icon
}
const systemTheme = matchMedia('(prefers-color-scheme: light)').matches ? 'light' : 'dark';
setTheme(recall('theme') || systemTheme);
$('#theme').onclick = () => {
  const theme = document.documentElement.dataset.theme === 'light' ? 'dark' : 'light';
  setTheme(theme);
  remember('theme', theme);
};

// ---------------------------------------------------------------- wiring test

let wiring = null;                   // the wiring test's settings while it runs

async function showWiringTest() {
  if (!state || !isSettingsPage()) return;
  const isRunning = state.active === 'wiring';
  $('#wiringButton').textContent = isRunning ? 'Stop wiring test' : 'Start wiring test';
  $('#wiringText').textContent = isRunning ? 'Running - the map shows the test' : '';
  if (!isRunning) {
    wiring = null;
    $('#wiringFields').replaceChildren();
  } else if (!wiring) {
    wiring = await api('/api/module?id=wiring');
    showWiringFields();
  }
}

function showWiringFields() {
  $('#wiringFields').replaceChildren();
  showFields($('#wiringFields'), wiring);
}

$('#wiringButton').onclick = () => state?.active === 'wiring' ? stopWiringTest() : activate('wiring');

// ---------------------------------------------------------------- device info

function formatBytes(bytes) {
  return bytes >= 1048576 ? (bytes / 1048576).toFixed(1) + ' MB' : Math.round(bytes / 1024) + ' KB';
}

function formatDuration(seconds) {
  const days = Math.floor(seconds / 86400);
  const hours = Math.floor(seconds % 86400 / 3600);
  const minutes = Math.floor(seconds % 3600 / 60);
  if (days) return `${days} d ${hours} h ${minutes} min`;
  if (hours) return `${hours} h ${minutes} min`;
  if (minutes) return `${minutes} min ${seconds % 60} s`;
  return `${seconds} s`;
}

// One entry in the list: a label, a value, a smaller line below it and
// optionally a bar (0 to 1) and a color ('ok', 'warn' or 'bad').
function stat(label, value, details, { bar, color = '' } = {}) {
  const box = el('div', { className: 'stat' },
    el('small', { textContent: label }),
    el('b', { className: color, textContent: value }),
    el('small', { textContent: details }));
  if (bar !== undefined) {
    const width = Math.min(100, Math.round(bar * 100));
    box.append(el('div', { className: 'bar' }, el('i', { style: `width:${width}%` })));
  }
  return box;
}

function wifiQuality(rssi) {
  if (rssi > -60) return { text: 'Strong', color: 'ok' };
  if (rssi > -72) return { text: 'OK', color: 'warn' };
  return { text: 'Weak', color: 'bad' };
}

async function loadDevice() {
  if (!isSettingsPage()) return;
  let device;
  try {
    device = await api('/api/device');
  } catch (error) {
    $('#device').replaceChildren(stat('Device', 'Unavailable', 'Could not load: ' + error.message));
    return;
  }
  const { memory, wifi, leds, chip } = device;
  const signal = wifiQuality(wifi.rssi);
  const amps = milliamps => milliamps / 1000;

  $('#device').replaceChildren(
    stat('Uptime', formatDuration(device.uptime), 'Last restart: ' + device.resetReason),
    stat('Firmware', 'v' + device.version, 'Local time: ' + (device.localTime || 'not synced yet')),
    stat('Wi-Fi signal', `${signal.text} (${wifi.rssi} dBm)`, `${wifi.ssid || '-'} · channel ${wifi.channel}`,
      { color: signal.color }),
    stat('Address', wifi.ip, `http://${wifi.hostname}.local · MAC ${wifi.mac}`),
    stat('Memory (RAM)', `${formatBytes(memory.heapFree)} free`,
      `of ${formatBytes(memory.heapSize)} · lowest ever ${formatBytes(memory.heapMin)} · largest block ${formatBytes(memory.heapMaxBlock)}`,
      { bar: 1 - memory.heapFree / memory.heapSize }),
    stat('Firmware space', `${formatBytes(memory.sketchSize)} used`,
      `${formatBytes(memory.sketchFree)} slot for updates · ${formatBytes(memory.flashSize)} flash`,
      { bar: memory.sketchSize / memory.sketchFree }),
    stat('Settings storage', `${formatBytes(memory.fsUsed)} used`, `of ${formatBytes(memory.fsTotal)}`,
      { bar: memory.fsUsed / memory.fsTotal }),
    stat('Chip', `${chip.model} rev ${chip.revision}`, `${chip.cores} cores · ${chip.mhz} MHz · SDK ${chip.sdk}`),
    stat('LEDs', `${leds.count} on GPIO ${leds.pin}`, `Grid ${leds.grid} · ${leds.fps} fps (max ${leds.maxFps})`),
    stat('LED current (estimate)', `${amps(leds.milliamps).toFixed(2)} A`,
      leds.capped ? 'Limited by the power cap - brightness reduced' : `Power cap ${amps(leds.limitMilliamps).toFixed(1)} A`,
      { bar: leds.milliamps / leds.limitMilliamps, color: leds.capped ? 'warn' : '' }));
}

// ------------------------------------------- firmware update, restart, Wi-Fi
// These need the update password (OTA_PASSWORD in secrets.h).

const passwordHeader = () => 'Basic ' + btoa('admin:' + $('#password').value);

$('#upload').onclick = () => {
  const file = $('#firmwareFile').files[0];
  if (!file) return toast('Choose a .bin file first');
  const form = new FormData();
  form.append('firmware', file, file.name);

  const showText = text => { $('#uploadText').textContent = text; };
  const request = new XMLHttpRequest();                // fetch() can't show upload progress
  request.open('POST', '/update');
  request.setRequestHeader('Authorization', passwordHeader());
  request.upload.onprogress = event => {
    if (!event.lengthComputable) return;
    const percent = event.loaded / event.total * 100;
    $('#uploadProgress').value = percent;
    showText(Math.round(percent) + '%');
  };
  request.onload = () => {
    if (request.status === 200) {
      showText('Done - restarting...');
      setTimeout(reloadWhenBack, 4000);
    } else {
      showText(request.status === 401 ? 'Wrong password' : 'Failed: ' + request.responseText);
    }
  };
  request.onerror = () => showText('Upload failed');
  $('#uploadProgress').hidden = false;
  request.send(form);
};

async function reloadWhenBack() {
  try {
    await api('/api/state');
    location.reload();
  } catch {
    setTimeout(reloadWhenBack, 2000);
  }
}

async function sendCommand(path, message) {
  const response = await fetch(path, { method: 'POST', headers: { Authorization: passwordHeader() } });
  if (response.status === 401) return toast('Enter the update password first');
  toast(message);
  setTimeout(reloadWhenBack, 5000);
}
$('#restart').onclick = () => sendCommand('/api/restart', 'Restarting...');
$('#forgetWifi').onclick = () => {
  if (confirm('Forget Wi-Fi? The map will open its setup hotspot again.')) {
    sendCommand('/api/wifi/forget', 'Wi-Fi forgotten - join the setup hotspot');
  }
};
