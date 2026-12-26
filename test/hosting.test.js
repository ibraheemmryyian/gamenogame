import { test, after } from 'node:test'; import assert from 'node:assert/strict'; import fs from 'node:fs'; import os from 'node:os'; import path from 'node:path'; import WebSocket from 'ws';
import { startServer } from '../server/index.js'; import { StubHorde } from '../server/game/testkit.mjs'; import { setQuiet } from '../server/game/util.js';
import { normalize, loadConfig, DEFAULTS } from '../server/hosting/config.js'; import { Lockout, samePassword, PROTOCOL } from '../server/hosting/info.js'; import { Announcer } from '../server/hosting/announce.js';
import { Registry, startRegistry, isPrivate, plainIp, hostPort } from '../server/registry.js';
setQuiet(true);
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'hush-host-')), wait = ms => new Promise(r => setTimeout(r, ms)), open = []; after(async () => { for (const c of open) await c(); fs.rmSync(dir, { recursive: true, force: true }); });

// ---------------------------------------------------------------- settings
test('settings: defaults, a file, and environment variables that win over it', () => {
  assert.deepEqual(normalize({}), DEFAULTS);
  const f = path.join(dir, 'a.json'); fs.writeFileSync(f, '\ufeff' + JSON.stringify({ name: 'Ana\u0007s <b>place</b>', port: 4000, maxPlayers: 6, password: 'pw', _comment: 'ignored' }));
  const c = loadConfig({ file: f, env: { PORT: '4100', HUSH_PUBLIC: 'yes', HUSH_REGISTRY: 'https://list.example.com/some/path' } });
  assert.equal(c.name, 'Anas bplace/b'); assert.equal(c.port, 4100); assert.equal(c.maxPlayers, 6); assert.equal(c.password, 'pw'); assert.equal(c.public, true); assert.equal(c.registry, 'https://list.example.com');
  assert.deepEqual(loadConfig({ file: path.join(dir, 'missing.json'), env: {} }), DEFAULTS);
});
test('settings: mistakes are refused with a sentence that names the field', () => {
  for (const [raw, re] of [[{ port: 'abc' }, /"port" must be a whole number/], [{ port: 70000 }, /between 1 and 65535/], [{ maxPlayers: 0 }, /maxPlayers/], [{ registry: 'ftp://x' }, /http/], [{ registry: 'http://u:p@x' }, /user name/], [{ public: 'maybe' }, /true or false/], [{ prot: 1 }, /spelling/], [{ public: true }, /no "registry"/], [{ password: 'x'.repeat(65) }, /64/]]) assert.throws(() => normalize(raw), re);
  const f = path.join(dir, 'b.json'); fs.writeFileSync(f, '{"name": "x",}'); assert.throws(() => loadConfig({ file: f, env: {} }), /not valid JSON/);
});
test('passwords compare by value only, and repeated wrong guesses lock an address for a while', () => {
  assert.ok(samePassword('a b', 'a b')); assert.ok(!samePassword('a', 'b')); assert.ok(!samePassword(undefined, 'b'));
  let t = 0; const L = new Lockout({ limit: 3, windowS: 60, lockS: 30, now: () => t }); L.fail('1.1.1.1'); L.fail('1.1.1.1'); assert.ok(!L.locked('1.1.1.1')); L.fail('1.1.1.1'); assert.ok(L.locked('1.1.1.1')); assert.ok(!L.locked('2.2.2.2')); t = 31; assert.ok(!L.locked('1.1.1.1'));
});

// ---------------------------------------------------------------- a hosted server
const connect = (port, msg) => new Promise((ok, no) => { const ws = new WebSocket(`ws://127.0.0.1:${port}/ws`), c = { ws, m: [] }; ws.on('message', (d, b) => { if (!b) c.m.push(JSON.parse(d)); }); ws.on('close', (code, why) => { c.closed = code; c.why = String(why); ok(c); }); ws.on('error', no); ws.on('open', () => ws.send(JSON.stringify({ t: 'join', ...msg }))); const poll = setInterval(() => { if (c.m.some(q => q.t === 'welcome')) { clearInterval(poll); c.w = c.m.find(q => q.t === 'welcome'); ok(c); } }, 20); ws.on('close', () => clearInterval(poll)); });
test('a hosted server: /info for lists, a password, and a player cap that still lets a player reconnect', async () => {
  const port = 3171, S = await startServer({ port, saveDir: path.join(dir, 's1'), Horde: StubHorde, host: { name: 'Ana', motd: 'be nice', maxPlayers: 2, password: 'open sesame' } }); open.push(() => S.close({ keep: false }));
  const r = await fetch(`http://127.0.0.1:${port}/info`), info = await r.json(); assert.equal(r.headers.get('access-control-allow-origin'), '*');
  assert.deepEqual({ ...info, seed: 0, day: 0 }, { game: 'hush', protocol: PROTOCOL, version: info.version, name: 'Ana', motd: 'be nice', players: 0, maxPlayers: 2, locked: true, day: 0, seed: 0, registry: null }); assert.ok(!JSON.stringify(info).includes('sesame'));
  const none = await connect(port, { name: 'A' }); assert.equal(none.closed, 4003); assert.match(none.why, /needs a password/);
  const wrong = await connect(port, { name: 'A', password: 'nope' }); assert.equal(wrong.closed, 4003); assert.equal(wrong.why, 'wrong password');
  const a = await connect(port, { name: 'A', password: 'open sesame' }), b = await connect(port, { name: 'B', password: 'open sesame' }); assert.ok(a.w && b.w);
  assert.equal((await (await fetch(`http://127.0.0.1:${port}/info`)).json()).players, 2);
  const c = await connect(port, { name: 'C', password: 'open sesame' }); assert.equal(c.closed, 4004); assert.match(c.why, /full/);
  const back = await connect(port, { name: 'A', password: 'open sesame', token: a.w.token }); assert.equal(back.w.id, a.w.id, 'a player already in keeps their place when they reconnect');
  for (let i = 0; i < 8; i++) await connect(port, { name: 'X', password: 'guess' + i }); const locked = await connect(port, { name: 'X', password: 'open sesame' }); assert.equal(locked.closed, 4005);
  back.ws.close(); b.ws.close(); a.ws.close();
});
test('a server with no hosting settings keeps working as before: no password, no cap', async () => {
  const port = 3172, S = await startServer({ port, saveDir: path.join(dir, 's2'), Horde: StubHorde }); open.push(() => S.close({ keep: false }));
  const info = await (await fetch(`http://127.0.0.1:${port}/info`)).json(); assert.equal(info.locked, false); assert.equal(info.maxPlayers, 0); assert.equal(info.name, DEFAULTS.name);
  const a = await connect(port, { name: 'A' }); assert.ok(a.w); a.ws.close();
});

// ---------------------------------------------------------------- the server list
test('addresses: private ranges, IPv4 written plainly, IPv6 in brackets', () => {
  for (const ip of ['10.0.0.1', '127.0.0.1', '192.168.1.5', '172.16.0.1', '172.31.9.9', '169.254.1.1', '100.100.1.1', '::1', 'fd00::1', 'fe80::1', '::ffff:192.168.1.2', 'nonsense', '']) assert.ok(isPrivate(ip), ip);
  for (const ip of ['8.8.8.8', '172.32.0.1', '100.128.0.1', '2001:db8::1', '::ffff:8.8.4.4']) assert.ok(!isPrivate(ip), ip);
  assert.equal(plainIp('::ffff:1.2.3.4'), '1.2.3.4'); assert.equal(hostPort('2001:db8::1', 3000), '[2001:db8::1]:3000'); assert.equal(hostPort('1.2.3.4', 3000), '1.2.3.4:3000');
});
test('the list checks each server from outside, refuses private and unreachable ones, caps each address, and forgets quiet ones', async () => {
  let t = 1000; const seen = [], up = new Set(['8.8.8.8:3000', '8.8.8.8:3001', '8.8.8.8:3002', '9.9.9.9:4000']);
  const R = new Registry({ maxPerIp: 2, ttlS: 90, minGapS: 10, now: () => t, check: async a => { seen.push(a); if (!up.has(a)) throw new Error('timed out'); return { name: `srv ${a}`, motd: '', players: a.endsWith('4000') ? 3 : 1, maxPlayers: 8, locked: false, protocol: PROTOCOL, version: '1', day: 1 }; } });
  assert.match((await R.announce('192.168.1.2', { port: 3000 })).why, /private network/);
  assert.match((await R.announce('8.8.8.8', { port: 3999 })).why, /Forward TCP port 3999/);
  assert.equal((await R.announce('::ffff:8.8.8.8', { port: 3000 })).address, '8.8.8.8:3000'); assert.ok((await R.announce('8.8.8.8', { port: 3001 })).listed);
  assert.match((await R.announce('8.8.8.8', { port: 3002 })).why, /at most 2/);
  await R.announce('9.9.9.9', { port: 4000 }); assert.deepEqual(R.servers().map(s => s.address), ['9.9.9.9:4000', '8.8.8.8:3000', '8.8.8.8:3001']); assert.ok(!('ip' in R.servers()[0]));
  const n = seen.length; t += 5; await R.announce('8.8.8.8', { port: 3000 }); assert.equal(seen.length, n, 'a quick repeat is not checked again');
  assert.equal((await R.announce('1.1.1.1', { port: 'x' })).listed, false);
  R.leave('8.8.8.8', { port: 3001 }); t += 80; assert.deepEqual(R.servers().map(s => s.address), ['9.9.9.9:4000', '8.8.8.8:3000']); t += 6; assert.deepEqual(R.servers().map(s => s.address), ['8.8.8.8:3000']); t += 20; assert.deepEqual(R.servers(), []);
});
test('end to end: a public server announces itself, shows on the list page and API, and leaves when it closes', async () => {
  const L = await startRegistry({ port: 3173, allowPrivate: true }); open.push(() => L.close());
  const page = await (await fetch('http://127.0.0.1:3173/')).text(); assert.match(page, /HUSH servers/);
  const S = await startServer({ port: 3174, saveDir: path.join(dir, 's3'), Horde: StubHorde, host: { name: 'Listed', public: true, registry: 'http://127.0.0.1:3173', maxPlayers: 4 } });
  let list = []; for (let i = 0; i < 50 && !list.length; i++) { await wait(40); ({ servers: list } = await (await fetch('http://127.0.0.1:3173/api/servers')).json()); }
  assert.equal(list.length, 1); assert.equal(list[0].address, '127.0.0.1:3174'); assert.equal(list[0].name, 'Listed'); assert.equal(list[0].maxPlayers, 4); assert.equal(S.listing.state, 'ok');
  await S.close({ keep: false }); assert.deepEqual((await (await fetch('http://127.0.0.1:3173/api/servers')).json()).servers, []);
  const bad = await fetch('http://127.0.0.1:3173/api/announce', { method: 'POST', body: 'x'.repeat(2000) }); assert.equal(bad.status, 400);
});
test('announcer: a list that is down or refuses is reported once, not every 30 seconds', async () => {
  const calls = []; let answer = () => { throw Object.assign(new Error('fetch failed'), { cause: { code: 'ECONNREFUSED' } }); };
  const A = new Announcer({ registry: 'http://list', port: 3000, fetch: async (u, o) => { calls.push([u, JSON.parse(o.body)]); return answer(); } });
  await A.once(); assert.equal(A.state, 'down'); assert.deepEqual(calls[0], ['http://list/api/announce', { port: 3000, protocol: PROTOCOL }]);
  answer = () => ({ ok: false, status: 422, json: async () => ({ listed: false, why: 'closed port' }) }); await A.once(); assert.equal(A.state, 'no:closed port');
  answer = () => ({ ok: true, status: 200, json: async () => ({ listed: true, address: '8.8.8.8:3000' }) }); await A.once(); assert.equal(A.state, 'ok'); await A.stop(); assert.equal(calls.at(-1)[0], 'http://list/api/leave');
});

// ---------------------------------------------------------------- the one-step launcher
import { plan, look, checkNode } from '../tools/host/host.mjs';
test('launcher: a fresh folder gets every step, a ready one only starts, and a changed client is rebuilt', () => {
  const say = s => plan(s).map(p => (p.npm || ['copy']).join(' '));
  assert.deepEqual(say({ modules: false, assets: false, built: 0, source: 5, config: false }), ['ci --no-audit --no-fund', 'run assets', 'run build', 'copy']);
  assert.deepEqual(say({ modules: true, assets: true, built: 10, source: 5, config: true }), []);
  assert.deepEqual(say({ modules: true, assets: true, built: 10, source: 11, config: true }), ['run build']);
  assert.equal(checkNode('22.3.0'), null); assert.match(checkNode('20.11.1'), /Node\.js 22 or newer.*20\.11\.1/);
  const root = path.join(dir, 'fresh'); fs.mkdirSync(path.join(root, 'client', 'src'), { recursive: true }); fs.writeFileSync(path.join(root, 'client', 'src', 'a.js'), ''); const s = look(root); assert.equal(s.modules, false); assert.equal(s.built, 0); assert.ok(s.source > 0); assert.equal(s.config, false);
  assert.ok(fs.existsSync(new URL('../hush.config.example.json', import.meta.url)), 'the example settings file the launcher copies'); assert.ok(/\r\n/.test(fs.readFileSync(new URL('../host-server.bat', import.meta.url), 'utf8')), 'Windows line endings in the .bat');
});
