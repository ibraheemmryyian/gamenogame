import { test } from 'node:test'; import assert from 'node:assert/strict';
import { parseAddress, socketUrl, Favourites, fetchInfo, fetchList, playersText } from '../client/src/servers.js'; import { Net, REFUSED } from '../client/src/net.js';

test('addresses people type become a page to open, and nothing else does', () => {
  for (const [s, origin] of [['203.0.113.7:3000', 'http://203.0.113.7:3000'], [' game.example.com ', 'http://game.example.com'], ['http://x.lan:3000/some/path?q', 'http://x.lan:3000'], ['https://hush.example.com', 'https://hush.example.com'], ['ws://1.2.3.4:3000/ws', 'http://1.2.3.4:3000'], ['wss://h.example/ws', 'https://h.example'], ['[2001:db8::1]:3000', 'http://[2001:db8::1]:3000']]) assert.equal(parseAddress(s)?.origin, origin, s);
  for (const s of ['', '   ', 'javascript:alert(1)', 'javascript://x/%0aalert(1)', 'file:///etc/passwd', 'ftp://x', 'http://user:pw@x', 'a b', 'data:text/html,hi', 'x'.repeat(300)]) assert.equal(parseAddress(s), null, s);
  assert.equal(parseAddress('1.2.3.4:3000').address, '1.2.3.4:3000'); assert.equal(socketUrl('http://1.2.3.4:3000'), 'ws://1.2.3.4:3000/ws'); assert.equal(socketUrl('https://h'), 'wss://h/ws');
  assert.equal(playersText({ players: 2, maxPlayers: 8 }), '2 / 8'); assert.equal(playersText({ players: 2, maxPlayers: 0 }), '2 playing');
});
test('favourites are saved, kept unique and short, and a damaged save starts empty', () => {
  const mem = {}, store = { get: k => mem[k] ?? null, set: (k, v) => { mem[k] = v; } }, f = new Favourites(store);
  assert.ok(f.add('http://1.2.3.4:3000', 'Ana')); assert.ok(!f.add('http://1.2.3.4:3000')); assert.ok(!f.add('javascript:alert(1)')); f.rename('http://1.2.3.4:3000', 'Ana 2');
  assert.deepEqual(new Favourites(store).list, [{ origin: 'http://1.2.3.4:3000', name: 'Ana 2' }]);
  for (let i = 0; i < 40; i++) f.add(`http://10.0.0.${i}:3000`); assert.equal(new Favourites(store).list.length, 30); f.remove('http://10.0.0.39:3000'); assert.ok(!new Favourites(store).has('http://10.0.0.39:3000'));
  mem['hush.servers'] = '{oops'; assert.deepEqual(new Favourites(store).list, []); mem['hush.servers'] = JSON.stringify([{ origin: 'javascript:x' }, { origin: 'http://ok:1' }]); assert.deepEqual(new Favourites(store).list.map(q => q.origin), ['http://ok:1']);
});
test('server info and the public list are read defensively', async () => {
  const resp = (body, ok = true, status = 200) => async () => ({ ok, status, json: async () => body });
  let t = 0; const i = await fetchInfo('http://a', { fetch: resp({ game: 'hush', name: 'N', players: 3, maxPlayers: 8, locked: true, protocol: 1, registry: 'https://list' }), now: () => (t += 25) });
  assert.deepEqual(i, { ok: true, ms: 25, name: 'N', motd: '', players: 3, maxPlayers: 8, locked: true, protocol: 1, registry: 'https://list' });
  assert.equal((await fetchInfo('http://a', { fetch: resp({ game: 'other' }) })).why, 'not a HUSH server'); assert.equal((await fetchInfo('http://a', { fetch: resp({}, false, 500) })).why, 'answered 500');
  assert.equal((await fetchInfo('http://a', { fetch: async () => { throw new TypeError('Failed to fetch'); } })).why, 'cannot reach it');
  const list = await fetchList('https://list', { fetch: resp({ servers: [{ address: '8.8.8.8:3000', name: 'A' }, { address: 'javascript:x' }, { address: 'bad space' }] }) }); assert.deepEqual(list.map(s => s.origin), ['http://8.8.8.8:3000']);
  await assert.rejects(fetchList('https://list', { fetch: resp({}, false, 503) }), /503/);
});
test('the client sends a password when it has one, and stops retrying when the server turns it away', async () => {
  const socks = []; class WS { constructor() { this.readyState = 1; this.sent = []; socks.push(this); setTimeout(() => this.onopen(), 0); } send(s) { this.sent.push(JSON.parse(s)); } close() {} }
  const got = [], net = new Net('ws://x', { name: 'A', password: 'pw', WS, on: (t, m) => got.push([t, m]) }); net.connect(); await new Promise(r => setTimeout(r, 5));
  assert.equal(socks[0].sent[0].password, 'pw'); socks[0].onclose({ code: 4003, reason: 'wrong password' }); await new Promise(r => setTimeout(r, 900));
  assert.equal(socks.length, 1, 'no second attempt'); assert.deepEqual(got.at(-1), ['status', { state: 'refused', code: 4003, reason: 'wrong password' }]); assert.ok([4003, 4004, 4005].every(c => REFUSED.has(c)));
  const n2 = new Net('ws://x', { name: 'B', WS, on: () => {} }); n2.connect(); await new Promise(r => setTimeout(r, 5)); assert.ok(!('password' in socks[1].sent[0]), 'no password field when there is none'); n2.close();
});
