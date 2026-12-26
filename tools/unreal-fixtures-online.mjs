// What client/src/servers.js makes of an address, for the Unreal client's plain C++ to reproduce.
// usage: node tools/unreal-fixtures-online.mjs <outDir>   (unreal/Tests/online_test.cpp does this)
import fs from 'node:fs';
import path from 'node:path';
import { parseAddress, socketUrl, playersText } from '../client/src/servers.js';

const out = process.argv[2];
if (!out) throw new Error('usage: node tools/unreal-fixtures-online.mjs <outDir>');
fs.mkdirSync(out, { recursive: true });
const CASES = ['', '   ', '1.2.3.4:3000', ' 203.0.113.7:3000 ', 'game.example.com', 'Game.Example.COM:3000', 'http://x:3000/', 'https://x.example/', 'ws://x:3000/ws', 'wss://x.example/ws', 'WS://Host:81/ws',
  'http://x:80', 'https://x:443', 'http://x:443', 'x:80', 'localhost', 'localhost:3000', '[::1]:3000', '[2001:db8::1]', 'ftp://x', 'file://x', 'user@host', 'http://a:b@host', 'with space', 'x:99999', 'x:65535', 'x:abc',
  'x:', 'http://', 'host/path?q=1', 'host#frag', 'my_box:3000', 'a-b.example.org', '<script>', 'a'.repeat(201), 'x:03000'];
const lines = CASES.map(c => { const a = parseAddress(c); return [c.length > 200 ? 'LONG' : c, a ? a.origin : '-', a ? a.address : '-', a ? socketUrl(a.origin) : '-'].join('\t'); });
fs.writeFileSync(path.join(out, 'addresses.tsv'), lines.join('\n') + '\n');
fs.writeFileSync(path.join(out, 'players.tsv'), [[0, 0], [3, 16], [16, 16], [5, 0]].map(([players, maxPlayers]) => [players, maxPlayers, playersText({ players, maxPlayers })].join('\t')).join('\n') + '\n');
console.log(`server fixtures: ${CASES.length} addresses -> ${out}`);
