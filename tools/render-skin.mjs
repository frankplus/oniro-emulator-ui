// SPDX-License-Identifier: Apache-2.0
// Renders tools/<name>-skin.html into skins/<name>: node tools/render-skin.mjs CHROME [name]
// Only needed after a change of the drawing; the results are part of the repository.
import fs from 'node:fs'; import os from 'node:os'; import path from 'node:path';
import { spawn } from 'node:child_process'; import { fileURLToPath } from 'node:url';
const [chrome, name = 'watch'] = process.argv.slice(2), root = path.dirname(path.dirname(fileURLToPath(import.meta.url)));
const out = path.join(root, 'skins', name), profile = fs.mkdtempSync(path.join(os.tmpdir(), 'skin-')), SCALE = 2;
const child = spawn(chrome, ['--headless=new', '--no-sandbox', '--remote-debugging-port=0', `--user-data-dir=${profile}`,
  `file://${root}/tools/${name}-skin.html`], { stdio: ['ignore', 'ignore', 'pipe'] });
const port = await new Promise((r) => { let s = ''; child.stderr.on('data', (d) => { s += d; const m = /127\.0\.0\.1:(\d+)/.exec(s); if (m) r(m[1]); }); });
let tab; while (!tab) tab = (await (await fetch(`http://127.0.0.1:${port}/json`)).json()).find((t) => t.type === 'page');
const ws = new WebSocket(tab.webSocketDebuggerUrl); await new Promise((r) => { ws.onopen = r; });
let id = 0; const waits = new Map();
ws.onmessage = (e) => { const m = JSON.parse(e.data); if (waits.has(m.id)) { if (m.error) throw new Error(m.error.message); waits.get(m.id)(m.result); } };
const call = (method, params = {}) => new Promise((r) => { waits.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
const js = async (expression) => { const r = await call('Runtime.evaluate', { expression, returnByValue: true }); if (r.exceptionDetails) throw new Error(JSON.stringify(r.exceptionDetails)); return r.result.value; };
await new Promise((r) => setTimeout(r, 500));
await call('Emulation.setDeviceMetricsOverride', { width: 1000, height: 1000, deviceScaleFactor: SCALE, mobile: false });
await call('Emulation.setDefaultBackgroundColorOverride', { color: { r: 0, g: 0, b: 0, a: 0 } });
fs.mkdirSync(out, { recursive: true });
for (const f of fs.readdirSync(out)) if (f.endsWith('.png')) fs.unlinkSync(path.join(out, f));
// Saves one part; returns "x y w h", whole units that enclose it.
async function shot(part, file, pre = '') {
  const [l, t, r, b] = await js(`(()=>{${pre};document.querySelectorAll('.on').forEach(e=>e.classList.remove('on'));
    const e=document.getElementById('${part}');e.classList.add('on');
    const b=[e,...e.querySelectorAll('div')].map(n=>n.getBoundingClientRect()).filter(b=>b.width&&b.height);
    return [Math.min(...b.map(b=>b.left)),Math.min(...b.map(b=>b.top)),Math.max(...b.map(b=>b.right)),Math.max(...b.map(b=>b.bottom))]})()`);
  const x = Math.floor(l), y = Math.floor(t), width = Math.ceil(r) - x, height = Math.ceil(b) - y;
  const { data } = await call('Page.captureScreenshot', { clip: { x, y, width, height, scale: 1 }, captureBeyondViewport: false });
  fs.writeFileSync(path.join(out, `${file}.png`), Buffer.from(data, 'base64'));
  return `${x} ${y} ${width} ${height}`;
}
const { size, parts } = await js('skin');
const lines = ['# Drawn from top to bottom. x y w h are in units; images have "scale" pixels per unit.', `size ${size.join(' ')}`, `scale ${SCALE}`];
for (const [word, part, rest] of parts) {
  if (word === 'toolbar') { lines.push(word); continue; }
  if (word === 'screen') { lines.push(`screen ${part}`); continue; }
  if (word !== 'crown') { lines.push(`${word} ${part}.png ${await shot(part, part)} ${rest}`.trim()); continue; }
  let box; for (let i = 0; i < +rest; i++) box = await shot(part, `${part}_${i}`, `document.getElementById('${part}').style.setProperty('--turn','${i}px')`);
  lines.push(`crown ${part}_%d.png ${box} ${rest}`);
}
for (const i of await js(`[...document.querySelectorAll('.label,.note')].map(e=>e.id)`)) await shot(i, i);
fs.writeFileSync(path.join(out, 'layout.txt'), lines.join('\n') + '\n');
ws.close(); child.kill(); await new Promise((r) => child.on('exit', r)); fs.rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
console.log(lines.join('\n'));
