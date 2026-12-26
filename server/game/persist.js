// One JSON save file, written atomically: temp file, flush, rename. The previous save is kept as .bak.
import fs from 'node:fs'; import fsp from 'node:fs/promises'; import path from 'node:path';

export class Store {
  constructor(dir) { this.dir = path.resolve(dir); this.file = path.join(this.dir, 'world.json'); this.tail = Promise.resolve(); }
  /** null = no save. A save that cannot be read is an error: never start a new world over somebody's old one. */
  load() {
    if (!fs.existsSync(this.file)) return null; const text = fs.readFileSync(this.file, 'utf8');
    try { return JSON.parse(text); } catch (e) { throw new Error(`save ${this.file} is damaged (${e.message}). Restore ${this.file}.bak or start with --fresh`); }
  }
  archive() { if (fs.existsSync(this.file)) { const to = `${this.file}.${Date.now()}.old`; fs.renameSync(this.file, to); return to; } return null; }
  /** saves queue behind each other; a failure rejects the caller's promise and does not block the next save */
  save(data) { const text = JSON.stringify(data), run = this.tail.then(() => this._write(text)); this.tail = run.then(() => {}, () => {}); return run; }
  async _write(text) { await fsp.mkdir(this.dir, { recursive: true }); const tmp = this.file + '.tmp', h = await fsp.open(tmp, 'w'); try { await h.writeFile(text); await h.sync(); } finally { await h.close(); } if (fs.existsSync(this.file)) await fsp.copyFile(this.file, this.file + '.bak'); await fsp.rename(tmp, this.file); return text.length; }
}
