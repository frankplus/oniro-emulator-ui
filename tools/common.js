// SPDX-License-Identifier: Apache-2.0
// What the skins share: toolbar, labels and notes. A skin page sets skin = { size, parts } and calls addCommon().
// parts: [word of layout.txt, id of the element (or the whole rest of the line for "screen"), text after the box].
document.head.insertAdjacentHTML('beforeend', `<style>
  * { box-sizing: border-box; margin: 0; }
  html, body { background: transparent; overflow: hidden; }
  body { position: relative; font: 600 15px 'DejaVu Sans', system-ui, sans-serif; }
  body > * { position: absolute; visibility: hidden; }
  .on, .on * { visibility: visible; }
  #bar { width: 56px; border-radius: 18px; background: #23272f; border: 1px solid #454c58; }
  .icon { width: 44px; height: 44px; display: grid; place-items: center; border-radius: 12px; }
  .icon svg { width: 24px; height: 24px; fill: none; stroke: #e6eaf0; stroke-width: 2; stroke-linecap: round; stroke-linejoin: round; }
  .label { padding: 7px 12px; border-radius: 9px; background: #11141aee; color: #f1f4f8; border: 1px solid #454c58; white-space: nowrap; left: 0; top: 0; }
  .note { font-size: 24px; font-weight: 400; color: #c3cad5; left: 0; top: 0; white-space: nowrap; padding: 4px; }
</style>`);
const ICONS = {
  close: ['Close', '<path d="M6 6l12 12M18 6L6 18"/>'],
  minimize: ['Minimise', '<path d="M5 12h14"/>'],
  power: ['Power', '<path d="M12 3v8M6.8 6.8a7.5 7.5 0 1 0 10.4 0"/>'],
  volume_up: ['Volume up', '<path d="M4 9.5v5h3.5L12 18.5v-13L7.500 9.5zM15.500 12h6M18.500 9v6"/>'],
  volume_down: ['Volume down', '<path d="M4 9.5v5h3.5L12 18.5v-13L7.500 9.5zM15.500 12h6"/>'],
  rotate_left: ['Rotate left', '<rect x="10" y="10" width="11" height="11" rx="2"/><path d="M4 15v-3a7 7 0 0 1 7-7h3M1.500 12.500L4 15l2.500-2.500"/>'],
  rotate_right: ['Rotate right', '<rect x="3" y="10" width="11" height="11" rx="2"/><path d="M20 15v-3a7 7 0 0 0-7-7h-3M17.500 12.500L20 15l2.500-2.500"/>'],
  screenshot: ['Screenshot', '<path d="M4 8h3.500l1.500-2.500h6L16.500 8H20v11H4z"/><circle cx="12" cy="13" r="3.300"/>'],
  back: ['Back', '<path d="M16.500 5L7 12l9.500 7z"/>'],
  home: ['Home', '<circle cx="12" cy="12" r="7"/>'],
  zoom_in: ['Larger', '<circle cx="10.500" cy="10.500" r="6.500"/><path d="M15.500 15.500L20 20M7.500 10.500h6M10.500 7.500v6"/>'],
  zoom_out: ['Smaller', '<circle cx="10.500" cy="10.500" r="6.500"/><path d="M15.500 15.500L20 20M7.500 10.500h6"/>'],
};
// The toolbar with these icons at x, y; labels: further ones, { action: text }.
function addCommon(x, y, icons, labels = {}) {
  document.body.style.width = `${skin.size[0]}px`; document.body.style.height = `${skin.size[1]}px`;
  const add = (html) => document.body.insertAdjacentHTML('beforeend', html);
  add(`<div id="bar" style="left:${x}px;top:${y}px;height:${icons.length * 45 + 8}px"></div>`);
  skin.parts.push(['toolbar'], ['image', 'bar', '']);
  icons.forEach((id, i) => {
    add(`<div class="icon" id="icon_${id}" style="left:${x + 6}px;top:${y + 4 + i * 45}px"><svg viewBox="0 0 24 24">${ICONS[id][1]}</svg></div>`);
    skin.parts.push([`icon ${id}`, `icon_${id}`, '0 1']);
    labels[id] = ICONS[id][0];
  });
  for (const [id, text] of Object.entries(labels)) add(`<div class="label" id="label_${id}">${text}</div>`);
  add(`<div class="note" id="note_starting">Starting…</div><div class="note" id="note_stopped">Emulator stopped</div>
    <div class="label" id="note_saved">Screenshot saved</div><div class="label" id="note_save_failed">Screenshot not saved</div>`);
}
