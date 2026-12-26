import fs from 'node:fs';
import path from 'node:path';
import { UA } from '../sources.mjs';
import { safeFetch } from './safe.mjs';

const sleep = ms => new Promise(r => setTimeout(r, ms));
export async function fetchBuf(url, { tries = 5, headers = {} } = {}) {
  let last;
  for (let t = 0; t < tries; t++) {
    try {
      const r = await safeFetch(url, { headers: { 'User-Agent': UA, ...headers }, signal: AbortSignal.timeout(180000) });
      if (r.status === 404) { const e = new Error('404 ' + url); e.fatal = true; throw e; }
      if (!r.ok) throw new Error(r.status + ' ' + url);
      return Buffer.from(await r.arrayBuffer());
    } catch (e) { last = e; if (e.fatal || /^refused/.test(e.message)) throw e; await sleep(800 * (t + 1)); }
  }
  throw last;
}
// atomic: a file that exists is complete
export async function download(url, file, size = 0) {
  if (fs.existsSync(file) && (!size || fs.statSync(file).size === size)) return false;
  fs.mkdirSync(path.dirname(file), { recursive: true });
  const buf = await fetchBuf(url);
  if (size && buf.length !== size) throw new Error('size mismatch ' + url + ' ' + buf.length + '/' + size);
  fs.writeFileSync(file + '.part', buf); fs.renameSync(file + '.part', file);
  return true;
}
// big files: Range resume with a .part file, several mirrors
export async function downloadBig(urls, file, log) {
  if (fs.existsSync(file)) return false;
  fs.mkdirSync(path.dirname(file), { recursive: true });
  const part = file + '.part';
  for (let t = 0; t < 40; t++) {
    const url = urls[t % urls.length], have = fs.existsSync(part) ? fs.statSync(part).size : 0;
    try {
      const ctl = new AbortController(); let idle = setTimeout(() => ctl.abort(), 60000);
      const r = await safeFetch(url, { headers: { 'User-Agent': UA, ...(have ? { Range: `bytes=${have}-` } : {}) }, signal: ctl.signal });
      if (r.status === 416) { fs.renameSync(part, file); return true; }
      if (!r.ok) throw new Error(r.status + ' ' + url);
      const resumed = r.status === 206, total = Number(r.headers.get('content-length') || 0) + (resumed ? have : 0);
      const out = fs.openSync(part, resumed ? 'a' : 'w'); let got = resumed ? have : 0, mark = got;
      try {
        for await (const c of r.body) {
          clearTimeout(idle); idle = setTimeout(() => ctl.abort(), 60000);
          fs.writeSync(out, c); got += c.length;
          if (got - mark > 25e6) { mark = got; log(`  ${path.basename(file)} ${(got / 1e6) | 0}/${(total / 1e6) | 0} MB`); }
        }
      } finally { clearTimeout(idle); fs.closeSync(out); }
      if (total && got < total) throw new Error('short read');
      fs.renameSync(part, file); return true;
    } catch (e) { log(`  retry ${path.basename(file)}: ${e.message}`); await sleep(1500); }
  }
  throw new Error('gave up on ' + file);
}
export async function pool(items, n, fn) {
  const q = items.map((x, i) => [x, i]), errs = [];
  await Promise.all(Array.from({ length: n }, async () => { while (q.length) { const [x, i] = q.shift(); try { await fn(x, i); } catch (e) { errs.push(e); console.log('  FAIL ' + e.message); } } }));
  return errs;
}
