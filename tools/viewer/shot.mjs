// usage: node tools/viewer/shot.mjs <shots.json> <outDir>. shots.json: {name: showOptions, ...}
// Serves the repo on a free port, opens headless Chrome on the real GPU, writes one png per entry.
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { chromium } from 'playwright-core';
const ROOT = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..'), [, , shotsFile, outDir] = process.argv;
const T = { '.html': 'text/html', '.js': 'text/javascript', '.json': 'application/json', '.webp': 'image/webp', '.png': 'image/png' };
const srv = http.createServer((q, r) => {
  let p = decodeURIComponent(q.url.split('?')[0]); if (p.startsWith('/assets/')) p = '/client/public' + (process.env.PARTIAL && p === '/assets/props.json' ? '/assets/props-partial.json' : p);
  const f = path.join(ROOT, p); if (!f.startsWith(ROOT) || !fs.existsSync(f) || fs.statSync(f).isDirectory()) { r.writeHead(404); r.end(); return; }
  r.writeHead(200, { 'content-type': T[path.extname(f)] || 'application/octet-stream' }); fs.createReadStream(f).pipe(r);
});
await new Promise(r => srv.listen(0, '127.0.0.1', r));
const br = await chromium.launch({ channel: 'chrome', args: ['--use-angle=d3d11', '--enable-gpu', '--ignore-gpu-blocklist', '--force_high_performance_gpu'] });
try {
  const pg = await br.newPage({ viewport: { width: 1600, height: 1000 } });
  pg.on('console', m => { if (/error|warn/.test(m.type())) console.log(m.type() + ': ' + m.text().replace(/[^\x20-\x7e]/g, '?').slice(0, 300)); }); pg.on('pageerror', e => console.log('pageerror ' + e.message.slice(0, 400)));
  await pg.goto(`http://127.0.0.1:${srv.address().port}/tools/viewer/index.html`); await pg.waitForFunction('window.ready', null, { timeout: 90000 });
  console.log('load ms', Math.round(await pg.evaluate('loadMs')));
  fs.mkdirSync(outDir, { recursive: true });
  for (const [n, o] of Object.entries(JSON.parse(fs.readFileSync(shotsFile, 'utf8')))) {
    const info = await pg.evaluate(o => { const i = show(o); return [JSON.stringify(i), document.querySelector('canvas').toDataURL('image/jpeg', .92)]; }, o);
    fs.writeFileSync(path.join(outDir, n + '.jpg'), Buffer.from(info[1].split(',')[1], 'base64')); console.log(n, info[0]);
  }
} finally { await br.close(); srv.close(); }
