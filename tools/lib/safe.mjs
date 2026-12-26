// Paths and URLs that come from a downloaded reply are untrusted.
import path from 'node:path';
/** resolve an untrusted relative path; throws unless it stays inside root (rules out ../, absolute, drive and backslash forms) */
export function inside(root, rel) {
  const r = path.resolve(root), s = String(rel).replace(/\\/g, '/');
  if (!s || s.startsWith('/') || /[:\0]/.test(s) || s.split('/').includes('..')) throw new Error('unsafe path in reply: ' + JSON.stringify(rel).slice(0, 120));
  const out = path.resolve(r, s); if (!out.startsWith(r + path.sep)) throw new Error('path escapes ' + r); return out;
}
const POLY = new Set(['dl.polyhaven.org']);
/** only https on the asset CDN; anything else in an API reply is refused */
export function polyUrl(url) {
  const u = new URL(url); if (u.protocol !== 'https:' || u.username || u.port || !POLY.has(u.hostname)) throw new Error('unexpected download address: ' + u.origin); return u.href;
}
