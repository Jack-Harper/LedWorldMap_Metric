// Starts everything, once the other scripts are loaded.
async function start() {
  await startPreview();
  showPage();
  // Changes that weren't saved are dropped when the page loads.
  try { await fetch('/api/discard', { method: 'POST' }); } catch {}
  await loadState();
  await loadPresets();
  setInterval(loadState, 3000);
  setInterval(loadDevice, 3000);
  pollFrames();
}
start();
