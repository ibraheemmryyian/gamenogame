/** Element builder. Strings become text nodes, so names and chat from other players can never inject markup. */
export function h(tag, props = {}, ...kids) {
  const [name, ...cls] = tag.split('.'), el = document.createElement(name || 'div'); if (cls.length) el.className = cls.join(' ');
  for (const [k, v] of Object.entries(props || {})) {
    if (v === null || v === undefined || v === false) continue;
    if (k.startsWith('on')) el.addEventListener(k.slice(2), v); else if (k === 'class') el.className += ' ' + v; else if (k === 'style') for (const [p, q] of Object.entries(v)) el.style.setProperty(p, q);
    else if (k in el && k !== 'list' && typeof v !== 'string') el[k] = v; else el.setAttribute(k, v === true ? '' : v);
  }
  el.append(...kids.flat(9).filter(k => k !== null && k !== undefined && k !== false)); return el;
}
export const fill = (el, ...kids) => { el.replaceChildren(...kids.flat(9).filter(k => k !== null && k !== undefined && k !== false)); return el; };
/** write to the DOM only when something changed */
export function setText(el, t) { t = String(t); if (el._t !== t) { el._t = t; el.textContent = t; } }
export function setVar(el, k, v) { const c = el._v || (el._v = {}); if (c[k] !== v) { c[k] = v; el.style.setProperty(k, v); } }
export function show(el, on) { if (el._on !== on) { el._on = on; el.classList.toggle('on', on); } }
export function sizeCanvas(cv) { const r = Math.min(2, devicePixelRatio || 1), w = Math.round(cv.clientWidth * r), hh = Math.round(cv.clientHeight * r); if (cv.width !== w || cv.height !== hh) { cv.width = w; cv.height = hh; } return r; }
const focusable = root => [...root.querySelectorAll('button:not(:disabled),input:not(:disabled),select:not(:disabled),[tabindex="0"]')].filter(e => e.offsetParent !== null);
/** arrow keys move focus to the nearest thing in that direction */
export function spatialNav(root, key) {
  const d = { ArrowUp: [0, -1], ArrowDown: [0, 1], ArrowLeft: [-1, 0], ArrowRight: [1, 0] }[key]; if (!d) return false;
  const list = focusable(root), cur = document.activeElement; if (!list.length) return false; if (!root.contains(cur) || cur === root) { list[0].focus(); return true; }
  const a = cur.getBoundingClientRect(), ax = a.x + a.width / 2, ay = a.y + a.height / 2; let best = null, bs = Infinity;
  for (const e of list) { if (e === cur) continue; const b = e.getBoundingClientRect(), dx = b.x + b.width / 2 - ax, dy = b.y + b.height / 2 - ay, along = dx * d[0] + dy * d[1], off = Math.abs(dx * d[1]) + Math.abs(dy * d[0]); if (along < 4) continue; const s = along + off * 2.4; if (s < bs) { bs = s; best = e; } }
  if (best) { best.focus({ focusVisible: true }); best.scrollIntoView({ block: 'nearest' }); } return true;
}
export function trapTab(root, e) { const l = focusable(root); if (!l.length) return; const i = l.indexOf(document.activeElement); e.preventDefault(); l[(i + (e.shiftKey ? -1 : 1) + l.length) % l.length].focus(); }

/** field-book paper: fibres, stains and a faint survey grid, drawn once */
export function paperTexture() {
  const S = 512, c = document.createElement('canvas'); c.width = c.height = S; const g = c.getContext('2d'); let s = 7; const r = () => (s = s * 16807 % 2147483647) / 2147483647;
  g.fillStyle = '#c3c9b4'; g.fillRect(0, 0, S, S);
  for (let i = 0; i < 26; i++) { const x = r() * S, y = r() * S, q = 40 + r() * 130; const dark = r() < .5; for (const ox of [0, S, -S]) for (const oy of [0, S, -S]) { const a = g.createRadialGradient(x + ox, y + oy, 0, x + ox, y + oy, q); a.addColorStop(0, dark ? 'rgba(92,94,62,.035)' : 'rgba(232,236,216,.05)'); a.addColorStop(1, 'rgba(0,0,0,0)'); g.fillStyle = a; g.fillRect(0, 0, S, S); } }
  for (let i = 0; i < 1500; i++) { const x = r() * S, y = r() * S, a = r() * 6.28, l = 2 + r() * 7; g.strokeStyle = r() < .5 ? 'rgba(60,62,44,.05)' : 'rgba(244,246,232,.09)'; g.beginPath(); g.moveTo(x, y); g.lineTo(x + Math.cos(a) * l, y + Math.sin(a) * l); g.stroke(); }
  g.strokeStyle = 'rgba(78,104,98,.13)'; g.lineWidth = 1; for (let i = 0; i <= S; i += 32) { g.beginPath(); g.moveTo(i + .5, 0); g.lineTo(i + .5, S); g.moveTo(0, i + .5); g.lineTo(S, i + .5); g.stroke(); }
  return c.toDataURL('image/png');
}
/** sight closing in: dark, uneven, red only at the rim */
export function bloodTexture() {
  const W = 480, H = 270, c = document.createElement('canvas'); c.width = W; c.height = H; const g = c.getContext('2d'), im = g.createImageData(W, H);
  const n = (x, y) => { const f = (a, b) => { const q = Math.sin(a * 127.1 + b * 311.7) * 43758.5453; return q - Math.floor(q); }, i = Math.floor(x), j = Math.floor(y), u = x - i, v = y - j, s = t => t * t * (3 - 2 * t); return (f(i, j) * (1 - s(u)) + f(i + 1, j) * s(u)) * (1 - s(v)) + (f(i, j + 1) * (1 - s(u)) + f(i + 1, j + 1) * s(u)) * s(v); };
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const dx = x / W * 2 - 1, dy = y / H * 2 - 1, k = (Math.abs(dx) ** 2.6 + Math.abs(dy) ** 2.6) ** (1 / 2.6), w = n(x / 38, y / 38) * .6 + n(x / 13, y / 13) * .28 + n(x / 5, y / 5) * .12, e = Math.max(0, Math.min(1, (k - .62 + (w - .5) * .34) / .46)); im.data.set([74 * (1 - e * .55) + w * 18, 6, 5, 235 * e ** 1.5], (y * W + x) * 4); }
  g.putImageData(im, 0, 0); return c.toDataURL('image/png');
}
