// A tiny WebSocket server with no dependencies, for checking the Godot Net client end to end without the game server.
// Answers `join` with a welcome and one ZOMBIES snapshot, then echoes `chat` back. usage: node fake_server.mjs <port>
import http from 'node:http';
import crypto from 'node:crypto';
import { encodeZombies } from '../../shared/protocol.js';

const frame = (data, bin) => { const p = Buffer.isBuffer(data) ? data : Buffer.from(data); const h = p.length < 126 ? Buffer.from([bin ? 0x82 : 0x81, p.length]) : p.length < 65536 ? Buffer.from([bin ? 0x82 : 0x81, 126, p.length >> 8, p.length & 255]) : null; if (!h) throw new Error('frame too big'); return Buffer.concat([h, p]); };
const server = http.createServer();
server.on('upgrade', (req, sock) => {
  const acc = crypto.createHash('sha1').update(req.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
  sock.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${acc}\r\n\r\n`);
  let buf = Buffer.alloc(0);
  sock.on('data', d => {
    buf = Buffer.concat([buf, d]);
    while (buf.length >= 2) {
      let len = buf[1] & 127, o = 2; if (len === 126) { len = buf.readUInt16BE(2); o = 4; } else if (len === 127) { sock.destroy(); return; }
      if (buf.length < o + 4 + len) return; const mask = buf.subarray(o, o + 4), op = buf[0] & 15, p = Buffer.from(buf.subarray(o + 4, o + 4 + len)); for (let i = 0; i < p.length; i++) p[i] ^= mask[i & 3]; buf = buf.subarray(o + 4 + len);
      if (op === 8) { sock.end(); return; } if (op !== 1) continue;
      const m = JSON.parse(p.toString());
      if (m.t === 'join' && m.name === 'locked') { sock.write(Buffer.from([0x88, 2, 0x0f, 0xa3])); sock.end(); return; }
      if (m.t === 'join') {
        sock.write(frame(JSON.stringify({ t: 'welcome', id: 7, token: 'tok-' + m.name, seed: 1337, time: 5, hour: 9.5, day: 2, you: { hp: 100 }, doors: [], felled: [3], structs: [], loot: [], corpses: [], actors: [], pw: m.password })));
        sock.write(frame(Buffer.from(encodeZombies(5, 2, true, i => ({ id: 10 + i, x: 1.5, y: 2, z: -3, yaw: 1, state: 3, type: 1, speed: 2, flags: 0 }))), true));
      } else if (m.t === 'chat') sock.write(frame(JSON.stringify({ t: 'chat', from: 'echo', text: m.text })));
    }
  });
  sock.on('error', () => {});
});
server.listen(Number(process.argv[2] || 3999), '127.0.0.1', () => console.log('fake server ready'));
setTimeout(() => process.exit(0), 60000).unref();
