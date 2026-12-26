// Minimal zip reader (stored + deflate). Archives are data: nothing is executed, and an entry that would land outside the folder rejects the archive.
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { inside, relative } from './safe.mjs';
export function openZip(file) {
  const fd = fs.openSync(file, 'r'), size = fs.fstatSync(fd).size;
  const read = (off, len) => { const b = Buffer.alloc(len); fs.readSync(fd, b, 0, len, off); return b; };
  const tail = read(Math.max(0, size - 66000), Math.min(size, 66000));
  const e = tail.lastIndexOf(Buffer.from([0x50, 0x4b, 5, 6]));
  if (e < 0) throw new Error('not a complete zip: ' + file);
  const n = tail.readUInt16LE(e + 10), cdLen = tail.readUInt32LE(e + 12), cdOff = tail.readUInt32LE(e + 16), cd = read(cdOff, cdLen), entries = [];
  for (let i = 0, p = 0; i < n; i++) {
    const nl = cd.readUInt16LE(p + 28), xl = cd.readUInt16LE(p + 30), cl = cd.readUInt16LE(p + 32);
    entries.push({ name: cd.toString('utf8', p + 46, p + 46 + nl), method: cd.readUInt16LE(p + 10), csize: cd.readUInt32LE(p + 20), size: cd.readUInt32LE(p + 24), off: cd.readUInt32LE(p + 42) });
    p += 46 + nl + xl + cl;
  }
  return {
    entries,
    data(en) { const h = read(en.off, 30), raw = read(en.off + 30 + h.readUInt16LE(26) + h.readUInt16LE(28), en.csize); return en.method === 0 ? raw : zlib.inflateRawSync(raw); },
    close() { fs.closeSync(fd); },
  };
}
export function extractZip(file, dir) {
  const z = openZip(file); let n = 0;
  // all names are checked before the first file is written
  const plan = z.entries.filter(e => !/[\\/]$/.test(e.name)).map(e => [e, inside(dir, relative(e.name).replace(/[<>:"|?*]/g, '_'))]);
  for (const [e, out] of plan) {
    fs.mkdirSync(path.dirname(out), { recursive: true }); fs.writeFileSync(out, z.data(e)); n++;
  }
  z.close(); return n;
}
