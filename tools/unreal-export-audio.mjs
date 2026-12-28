// Renders every sound the browser build synthesises (client/src/audio/synth.js) to 16-bit mono WAV in
// unreal/Content/Data/audio. The Unreal client reads them at run time, so nothing is imported by hand.
// usage: node tools/unreal-export-audio.mjs
import fs from 'node:fs';
import { RECIPES, render, SR } from '../client/src/audio/synth.js';
import { WILD, renderWild } from './lib/wild-sounds.mjs';

const out = new URL('../unreal/Content/Data/audio/', import.meta.url);
fs.mkdirSync(out, { recursive: true });
for (const f of fs.readdirSync(out)) if (f.endsWith('.wav')) fs.rmSync(new URL(f, out));

function wav16(samples) {
  const n = samples.length, b = Buffer.alloc(44 + n * 2);
  b.write('RIFF', 0); b.writeUInt32LE(36 + n * 2, 4); b.write('WAVE', 8); b.write('fmt ', 12); b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22);
  b.writeUInt32LE(SR, 24); b.writeUInt32LE(SR * 2, 28); b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write('data', 36); b.writeUInt32LE(n * 2, 40);
  for (let i = 0; i < n; i++) b.writeInt16LE(Math.max(-32767, Math.min(32767, Math.round(samples[i] * 32767))), 44 + i * 2);
  return b;
}

let files = 0, size = 0;
for (const name of Object.keys(RECIPES)) {
  RECIPES[name].forEach((_, v) => {
    // 'loop:horde_far' variant 0 -> loop_horde_far_0.wav
    const data = wav16(render(name, v));
    fs.writeFileSync(new URL(`${name.replace(/[^a-z0-9_]/gi, '_')}_${v}.wav`, out), data);
    files++; size += data.length;
  });
}
// animals, birds and the small noises of a place
for (const name of Object.keys(WILD)) {
  WILD[name].forEach((_, v) => {
    const data = wav16(renderWild(name, v));
    fs.writeFileSync(new URL(`${name}_${v}.wav`, out), data);
    files++; size += data.length;
  });
}
console.log(`wrote ${files} sounds, ${(size / 1e6).toFixed(1)} MB`);
