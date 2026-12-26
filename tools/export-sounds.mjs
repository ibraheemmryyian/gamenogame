// Renders every sound the browser build synthesises (client/src/audio/synth.js) to files the Godot client plays.
// usage: node tools/export-sounds.mjs [outDir] [--wav]
// The web client makes these at load time in a worker; Godot cannot run that code, so the same recipes and the same
// seeds are rendered here once. Output: one file per variant plus manifest.json. With ffmpeg on the PATH the files are
// Ogg Vorbis (about a tenth of the size); without it, or with --wav, they are 16-bit WAV. Both play the same in Godot.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { RECIPES, render, SR } from '../client/src/audio/synth.js';

/** file name for a recipe variant: 'loop:horde_far' 0 -> 'loop_horde_far_0' */
export const fileBase = (name, v) => `${name.replace(/[^a-z0-9_]/gi, '_')}_${v}`;

/** 16-bit mono PCM WAV */
export function wav16(samples, rate = SR) {
  const n = samples.length, b = Buffer.alloc(44 + n * 2);
  b.write('RIFF', 0); b.writeUInt32LE(36 + n * 2, 4); b.write('WAVE', 8); b.write('fmt ', 12); b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22);
  b.writeUInt32LE(rate, 24); b.writeUInt32LE(rate * 2, 28); b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write('data', 36); b.writeUInt32LE(n * 2, 40);
  for (let i = 0; i < n; i++) b.writeInt16LE(Math.max(-32767, Math.min(32767, Math.round(samples[i] * 32767))), 44 + i * 2);
  return b;
}

const hasFfmpeg = () => { try { return spawnSync('ffmpeg', ['-version'], { stdio: 'ignore' }).status === 0; } catch { return false; } };

/** renders everything; returns the manifest. names: optional subset (tests) */
export function exportSounds(outDir, { wav = false, names = Object.keys(RECIPES), log = () => {} } = {}) {
  fs.mkdirSync(outDir, { recursive: true });
  const ogg = !wav && hasFfmpeg(), tmp = ogg ? fs.mkdtempSync(path.join(os.tmpdir(), 'z1-sfx-')) : null;
  const manifest = { rate: SR, format: ogg ? 'ogg' : 'wav', source: 'client/src/audio/synth.js', sounds: {} };
  for (const f of fs.readdirSync(outDir)) if (/\.(ogg|wav)$/.test(f)) fs.rmSync(path.join(outDir, f));
  for (const name of names) {
    const files = [], seconds = [];
    RECIPES[name].forEach((_, v) => {
      const b = render(name, v), base = fileBase(name, v), data = wav16(b);
      if (ogg) {
        const src = path.join(tmp, base + '.wav'), dst = path.join(outDir, base + '.ogg'); fs.writeFileSync(src, data);
        const r = spawnSync('ffmpeg', ['-v', 'error', '-y', '-i', src, '-c:a', 'libvorbis', '-q:a', '6', dst]);
        if (r.status !== 0) throw new Error(`ffmpeg failed on ${base}: ${r.stderr}`); files.push(base + '.ogg');
      } else { fs.writeFileSync(path.join(outDir, base + '.wav'), data); files.push(base + '.wav'); }
      seconds.push(Math.round(b.length / SR * 1000) / 1000);
    });
    manifest.sounds[name] = { files, seconds, loop: name.startsWith('loop:') };
    log(name);
  }
  if (tmp) fs.rmSync(tmp, { recursive: true, force: true });
  fs.writeFileSync(path.join(outDir, 'manifest.json'), JSON.stringify(manifest, null, 1) + '\n');
  return manifest;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const args = process.argv.slice(2), wav = args.includes('--wav'), dir = args.find(a => !a.startsWith('--'));
  const out = path.resolve(dir || path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'godot', 'audio', 'sfx'));
  const t0 = Date.now(), m = exportSounds(out, { wav });
  const n = Object.values(m.sounds).reduce((a, s) => a + s.files.length, 0);
  console.log(`wrote ${n} sounds (${Object.keys(m.sounds).length} names, ${m.format}) to ${out} in ${Date.now() - t0} ms`);
}
