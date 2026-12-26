// Guards for data that comes from outside: file names from API replies and archives, and URLs from API replies.
// `node tools/lib/safe.mjs` runs the self-check; fetch-assets.mjs runs it before every download.
import path from 'node:path';
import { pathToFileURL } from 'node:url';

// Every host the fetcher may talk to. A reply or a redirect that points elsewhere is an error.
export const HOSTS = new Set(['api.polyhaven.com', 'dl.polyhaven.org', 'raw.githubusercontent.com', 'files.makehumancommunity.org', 'files1.makehumancommunity.org', 'files2.makehumancommunity.org']);

const refuse = (what, v) => { throw new Error(`refused ${what}: ${JSON.stringify(String(v)).replace(/[^\x20-\x7e]/g, '?').slice(0, 160)}`); };
// A plain relative name on every platform: both slashes separate, no root, no drive letter, no NUL
export function relative(name) {
  if (typeof name !== 'string' || !name || name.includes('\0')) refuse('file name', name);
  const n = name.replace(/\\/g, '/'); if (n.startsWith('/') || /^[a-z]:/i.test(n) || n.split('/').some(s => /^\.\.[. ]*$/.test(s))) refuse('file name', name); return n;
}
// root/name as an absolute path that is certain to lie below root
export function inside(root, name) {
  const n = relative(name), r = path.resolve(root), out = path.resolve(r, n), pre = r.endsWith(path.sep) ? r : r + path.sep;
  if (n.includes(':') || !out.startsWith(pre)) refuse('file name', name); return out;
}
export function checkUrl(url, base) {
  let u; try { u = new URL(url, base); } catch { refuse('url', url); }
  if (u.protocol !== 'https:' || !HOSTS.has(u.hostname) || u.port || u.username || u.password) refuse('url', url); return u.href;
}
// a file address taken from a Poly Haven reply: only their CDN, not the other hosts
export function polyUrl(url) { const u = checkUrl(url); if (new URL(u).hostname !== 'dl.polyhaven.org') refuse('url', url); return u; }
// fetch that checks the first address and each redirect
export async function safeFetch(url, opts = {}) {
  for (let hop = 0, u = checkUrl(url); hop < 6; hop++) {
    const r = await fetch(u, { ...opts, redirect: 'manual' }); if (![301, 302, 303, 307, 308].includes(r.status)) return r;
    await r.body?.cancel(); u = checkUrl(r.headers.get('location') || '', u);
  }
  throw new Error('too many redirects ' + url);
}
export function selfCheck() {
  const root = path.resolve('assets-src', 'x'), bad = [], no = (f, v) => { try { f(v); bad.push('accepted ' + JSON.stringify(v)); } catch (e) { if (!/^refused/.test(e.message)) bad.push(`${JSON.stringify(v)}: ${e.message}`); } }, yes = (f, v) => { try { return f(v); } catch (e) { bad.push(e.message); } };
  for (const v of ['../a', 'a/../../b', '..', 'a/..', '..\\a', 'a\\..\\..\\b', '/etc/passwd', '\\windows\\a', '\\\\host\\share\\a', '//host/a', 'C:/a', 'C:\\a', 'c:a', 'a/b:stream', '.. /a', 'a\0b', '', '.', null, undefined]) no(n => inside(root, n), v);
  for (const v of ['a.bin', 'textures/a_1k.jpg', 'textures\\a.jpg', './a', 'a..b/c', '..a/b']) { const p = yes(n => inside(root, n), v); if (p && !p.startsWith(root + path.sep)) bad.push('escaped ' + v); }
  no(n => inside(path.resolve('assets-src', 'x'), n), '../x-evil/a');
  for (const v of ['http://dl.polyhaven.org/a', 'https://evil.example/a', 'https://dl.polyhaven.org.evil.example/a', 'https://dl.polyhaven.org@evil.example/a', 'https://user@dl.polyhaven.org/a', 'https://dl.polyhaven.org:8443/a', 'file:///c:/a', '', undefined]) { no(checkUrl, v); no(polyUrl, v); }
  no(polyUrl, 'https://raw.githubusercontent.com/a');
  yes(checkUrl, 'https://dl.polyhaven.org/file/a.gltf'); no(v => checkUrl(v, 'https://dl.polyhaven.org/b'), '//evil.example/a');
  if (bad.length) throw new Error('safe.mjs self-check failed:\n  ' + bad.join('\n  '));
}
if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) { selfCheck(); console.log('safe.mjs: ok'); }
