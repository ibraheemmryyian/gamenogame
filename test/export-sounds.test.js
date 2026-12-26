// The Godot client plays the same sounds and reads the same tables as the browser build.
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { exportSounds, fileBase, wav16 } from '../tools/export-sounds.mjs';
import { exportUiData, logicCases } from '../tools/export-ui-data.mjs';
import { RECIPES, SR, render } from '../client/src/audio/synth.js';
import { ITEMS } from '../shared/items.js';
import { KEYS } from '../client/src/input.js';

test('file names are safe and unique for every recipe variant', () => {
  const seen = new Set();
  for (const [name, vs] of Object.entries(RECIPES)) vs.forEach((_, v) => { const f = fileBase(name, v); assert.match(f, /^[a-z0-9_]+$/i); assert.ok(!seen.has(f), f); seen.add(f); });
  assert.equal(fileBase('loop:horde_far', 0), 'loop_horde_far_0');
});

test('wav16 writes a playable 16-bit mono header and clips safely', () => {
  const b = wav16(new Float32Array([0, 1, -1, 2]));
  assert.equal(b.toString('ascii', 0, 4), 'RIFF'); assert.equal(b.toString('ascii', 8, 12), 'WAVE');
  assert.equal(b.readUInt16LE(22), 1); assert.equal(b.readUInt32LE(24), SR); assert.equal(b.readUInt16LE(34), 16); assert.equal(b.readUInt32LE(40), 8);
  assert.equal(b.readInt16LE(46), 32767); assert.equal(b.readInt16LE(48), -32767); assert.equal(b.readInt16LE(50), 32767);
});

test('export renders the same samples the browser synthesises, with a manifest', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'z1-sfx-test-'));
  try {
    const m = exportSounds(dir, { wav: true, names: ['hit_tick', 'loop:car_alarm', 'impact_metal'] });
    assert.equal(m.rate, SR); assert.equal(m.format, 'wav');
    assert.equal(m.sounds.impact_metal.files.length, RECIPES.impact_metal.length);
    assert.equal(m.sounds['loop:car_alarm'].loop, true); assert.equal(m.sounds.hit_tick.loop, false);
    const disk = fs.readFileSync(path.join(dir, m.sounds.hit_tick.files[1])), ref = render('hit_tick', 1);
    assert.equal((disk.length - 44) / 2, ref.length);
    for (const i of [10, 200, ref.length - 3]) assert.ok(Math.abs(disk.readInt16LE(44 + i * 2) / 32767 - ref[i]) < 1e-4);
    assert.deepEqual(JSON.parse(fs.readFileSync(path.join(dir, 'manifest.json'), 'utf8')), m);
  } finally { fs.rmSync(dir, { recursive: true, force: true }); }
});

test('the checked-in Godot sound set covers every recipe', () => {
  const m = JSON.parse(fs.readFileSync(new URL('../godot/audio/sfx/manifest.json', import.meta.url), 'utf8'));
  assert.deepEqual(Object.keys(m.sounds).sort(), Object.keys(RECIPES).sort());
  for (const [name, e] of Object.entries(m.sounds)) {
    assert.equal(e.files.length, RECIPES[name].length, name);
    for (const f of e.files) assert.ok(fs.existsSync(new URL(`../godot/audio/sfx/${f}`, import.meta.url)), f);
  }
});

test('UI data carries every item and the web key table, and the checked-in copy is current', () => {
  const d = exportUiData();
  assert.deepEqual(Object.keys(d.items), Object.keys(ITEMS));
  assert.deepEqual(d.keys.map(k => k.action), Object.keys(KEYS));
  const disk = JSON.parse(fs.readFileSync(new URL('../godot/ui/data/game_data.json', import.meta.url), 'utf8'));
  assert.deepEqual(disk, JSON.parse(JSON.stringify(d)));
  const cases = JSON.parse(fs.readFileSync(new URL('../godot/tests/logic_cases.json', import.meta.url), 'utf8'));
  assert.deepEqual(cases, JSON.parse(JSON.stringify(logicCases())));
});
