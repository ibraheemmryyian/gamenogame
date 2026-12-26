// Small helpers. Console output is ASCII only: anything a player typed is escaped first.
export const ascii = s => String(s).replace(/[^\x20-\x7e]/g, '?').slice(0, 600);
let quiet = false; export const setQuiet = q => { quiet = q; };
export const log = (tag, ...a) => { if (!quiet) console.log(`[${tag}] ${a.map(ascii).join(' ')}`); };
export const warn = (tag, ...a) => { if (!quiet) console.error(`[${tag}] ${a.map(ascii).join(' ')}`); };
export const errText = e => (e && e.stack ? e.stack.split('\n').slice(0, 4).join(' | ') : String(e));
export const clamp = (v, a, b) => v < a ? a : v > b ? b : v;
export const d2 = (ax, az, bx, bz) => (ax - bx) * (ax - bx) + (az - bz) * (az - bz);
export const hyp = (ax, az, bx, bz) => Math.sqrt(d2(ax, az, bx, bz));
export const angDiff = (a, b) => { let d = (a - b) % (Math.PI * 2); if (d > Math.PI) d -= Math.PI * 2; else if (d < -Math.PI) d += Math.PI * 2; return d; };
export const isCount = n => Number.isInteger(n) && n > 0;
export const r2 = v => Math.round(v * 100) / 100;
