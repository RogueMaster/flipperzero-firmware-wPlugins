// Renders promo.html frame by frame in headless Chrome over the DevTools protocol (Node's
// built-in WebSocket; no npm packages) and pipes the frames to ffmpeg.
//   node art/video/render.mjs stills 2.5,8,14 [out-prefix]   -> build/still-<t>.png
//   node art/video/render.mjs video [build/video.mp4]        -> silent H.264, 30 fps
// CHROME=/path/to/chrome-headless-shell overrides the browser.
import { spawn } from 'node:child_process';
import { readFileSync, writeFileSync, readdirSync, existsSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { homedir } from 'node:os';

const HERE = dirname(fileURLToPath(import.meta.url));
const TL = JSON.parse(readFileSync(join(HERE, 'build/timeline.json'), 'utf8'));
const [mode = 'stills', arg, out] = process.argv.slice(2);

function findChrome() {
  if (process.env.CHROME) return process.env.CHROME;
  const base = join(homedir(), '.cache/ms-playwright');
  const dirs = existsSync(base) ? readdirSync(base).filter(d => d.startsWith('chromium_headless_shell-')).sort() : [];
  for (const d of dirs.reverse()) {
    const p = join(base, d, 'chrome-headless-shell-linux64/chrome-headless-shell');
    if (existsSync(p)) return p;
  }
  throw new Error('no chrome-headless-shell found; set CHROME');
}

const port = 9300 + Math.floor(Math.random() * 500);
const chrome = spawn(findChrome(), [
  '--headless', `--remote-debugging-port=${port}`, '--no-sandbox', '--hide-scrollbars', '--mute-audio',
  '--allow-file-access-from-files', '--force-color-profile=srgb', '--font-render-hinting=none',
  '--window-size=1920,1080', 'about:blank'], { stdio: 'ignore' });
process.on('exit', () => chrome.kill('SIGKILL'));

let ws, seq = 0; const waiting = new Map();
function send(method, params = {}) {
  const id = ++seq;
  ws.send(JSON.stringify({ id, method, params }));
  return new Promise((res, rej) => waiting.set(id, { res, rej }));
}
async function connect() {
  for (let i = 0; i < 100; i++) {
    try {
      const list = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
      const page = list.find(x => x.type === 'page');
      if (page) {
        ws = new WebSocket(page.webSocketDebuggerUrl);
        await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
        ws.onmessage = ev => {
          const m = JSON.parse(ev.data);
          if (m.method === 'Runtime.exceptionThrown') console.error('page error:', m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
          if (m.method === 'Runtime.consoleAPICalled') console.error('page console:', m.params.args.map(a => a.value ?? a.description).join(' '));
          if (m.id && waiting.has(m.id)) { const w = waiting.get(m.id); waiting.delete(m.id); m.error ? w.rej(new Error(m.error.message)) : w.res(m.result); }
        };
        return;
      }
    } catch { }
    await new Promise(r => setTimeout(r, 100));
  }
  throw new Error('chrome did not start');
}
async function evaluate(expr) {
  const r = await send('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true });
  if (r.exceptionDetails) throw new Error(r.exceptionDetails.exception?.description || r.exceptionDetails.text);
  return r.result.value;
}
async function shot(format) {
  const r = await send('Page.captureScreenshot', { format, quality: format === 'jpeg' ? 94 : undefined, optimizeForSpeed: true,
    clip: { x: 0, y: 0, width: 1920, height: 1080, scale: 1 } });
  return Buffer.from(r.data, 'base64');
}

await connect();
await send('Page.enable');
await send('Runtime.enable');
await send('Emulation.setDeviceMetricsOverride', { width: 1920, height: 1080, deviceScaleFactor: 1, mobile: false });
const loaded = new Promise(res => { const prev = ws.onmessage; ws.onmessage = ev => { prev(ev); if (JSON.parse(ev.data).method === 'Page.loadEventFired') res(); }; });
await send('Page.navigate', { url: 'file://' + join(HERE, 'promo.html') });
await loaded;
await evaluate('Promise.all([window.ready, window.preload]).then(() => true)');

if (mode === 'stills') {
  const times = (arg || '1').split(',').map(Number);
  const prefix = out || join(HERE, 'build/still');
  for (const t of times) {
    await evaluate(`seek(${t})`);
    writeFileSync(`${prefix}-${t.toFixed(2)}.png`, await shot('png'));
    console.log(`${prefix}-${t.toFixed(2)}.png`);
  }
} else {
  const dst = arg || join(HERE, 'build/video.mp4');
  const n = Math.round(TL.duration * TL.fps);
  const ff = spawn('ffmpeg', ['-hide_banner', '-loglevel', 'error', '-y', '-f', 'image2pipe', '-framerate', String(TL.fps),
    '-c:v', 'mjpeg', '-i', '-', '-c:v', 'libx264', '-preset', 'slow', '-crf', '18', '-pix_fmt', 'yuv420p',
    '-movflags', '+faststart', dst], { stdio: ['pipe', 'inherit', 'inherit'] });
  const t0 = Date.now();
  for (let i = 0; i < n; i++) {
    await evaluate(`seek(${(i / TL.fps).toFixed(4)})`);
    const buf = await shot('jpeg');
    if (!ff.stdin.write(buf)) await new Promise(r => ff.stdin.once('drain', r));
    if (i % 150 === 0) console.log(`frame ${i}/${n}  ${((Date.now() - t0) / 1000).toFixed(0)} s`);
  }
  ff.stdin.end();
  await new Promise(r => ff.on('close', r));
  console.log(dst);
}
chrome.kill('SIGKILL');
process.exit(0);
