// Loads the engine (WebAssembly), puts the game data in its file system and starts it.
import { loadGameData } from './data.js';

const $ = (id) => document.getElementById(id);
const status = (t) => ($('status').textContent = t);
const progress = (f) => ($('fill').style.width = `${Math.round(f * 100)}%`);
// the on-page log is shown while developing (npm run dev); a built site shows it only with ?log
const showLog = import.meta.env.DEV || new URLSearchParams(location.search).has('log');
if (showLog) document.body.classList.add('showlog');
const log = (t) => {
  console.log(t);
  if (!showLog) return; // it grows without limit, so it is not kept when hidden
  const el = $('log');
  el.textContent += t + '\n';
  el.scrollTop = el.scrollHeight;
};

// In full screen the browser swallows Esc (it only leaves full screen), so the game never sees it.
// Chrome's keyboard lock hands the key to the page while in full screen.
document.addEventListener('fullscreenchange', () => {
  if (!navigator.keyboard?.lock) return;
  if (document.fullscreenElement) navigator.keyboard.lock(['Escape']).catch(() => {});
  else navigator.keyboard.unlock();
});

const stage = () => document.getElementById('stage');
addEventListener('dblclick', () => {
  if (document.fullscreenElement) document.exitFullscreen();
  else stage().requestFullscreen?.();
});

async function main() {
  status('Loading the engine…');
  // the engine is a plain script that defines createDethrace()
  await new Promise((resolve, reject) => {
    const s = document.createElement('script');
    s.src = `engine/dethrace.js?v=${__BUILD_ID__}`;
    s.onload = resolve;
    s.onerror = () => reject(new Error('engine not found: run "npm run wasm" first'));
    document.head.appendChild(s);
  });

  const canvas = $('canvas');
  const mod = await window.createDethrace({
    canvas,
    locateFile: (f) => `engine/${f}?v=${__BUILD_ID__}`,
    print: log,
    printErr: log,
  });
  const FS = mod.FS;

  FS.mkdir('/game');
  FS.mkdir('/pref');
  FS.mount(mod.IDBFS, {}, '/pref');
  await new Promise((r) => FS.syncfs(true, r)); // load the saved games and settings

  status('Loading the game data…');
  await loadGameData(FS, '/game', (done, total, name) => {
    progress(done / total);
    status(`Loading the game data… ${Math.round((done / total) * 100)}%  ${name ?? ''}`);
  });

  // keep the saved games and settings: store them when the page is left and every few seconds
  const save = () => FS.syncfs(false, () => {});
  setInterval(save, 5000);
  addEventListener('pagehide', save);

  status('Ready');
  progress(1);
  const btn = $('start');
  btn.hidden = false;
  btn.onclick = () => {
    // a click is needed before the browser lets a page play sound
    $('panel').hidden = true;
    FS.chdir('/game');
    canvas.focus();
    const q = new URLSearchParams(location.search);
    const args = ['--enable-diagnostics'];
    // high resolution is the default; ?lowres (or ?hires=0) gives 320x200
    const lowres = q.has('lowres') || q.get('hires') === '0';
    args.push(lowres ? '--lowres' : '--hires');
    // the game always renders at this shape; the page letterboxes it, in a window and in full screen alike
    const aspect = q.get('aspect') || '16:9';
    const [aw, ah] = aspect.includes(':') ? aspect.split(':').map(Number) : [Number(aspect), 1];
    canvas.style.aspectRatio = `${aw} / ${ah}`;
    args.push('--window', `--aspect=${aspect}`); // full screen is done by the page, not by SDL
    if (q.has('developer')) args.push('--developer'); // roster and quick start (no MCP on the web)
    if (q.has('quickstart')) args.push('-quickstart'); // skip the menus: random track and car, instant start
    mod.callMain(args);
  };
}

main().catch((e) => {
  status(`Error: ${e.message}`);
  log(String(e.stack ?? e));
});
