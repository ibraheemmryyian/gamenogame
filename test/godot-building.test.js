// The Godot building and vehicles modules read data exported from the shared code: keep it in step.
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { exportCars } from '../tools/godot/export-cars.mjs';
import { buildablesData } from '../tools/godot/export-building-data.mjs';

test('godot/vehicles/data/cars.json matches worldgen (run node tools/godot/export-cars.mjs after a worldgen change)', () => {
  const now = JSON.parse(fs.readFileSync(new URL('../godot/vehicles/data/cars.json', import.meta.url)));
  assert.deepEqual(now.cars, exportCars(now.seed).cars);
});

test('godot/building/data/buildables.json matches shared/buildables.js (run node tools/godot/export-building-data.mjs)', () => {
  const now = JSON.parse(fs.readFileSync(new URL('../godot/building/data/buildables.json', import.meta.url)));
  assert.deepEqual(now, JSON.parse(JSON.stringify(buildablesData())));
});
