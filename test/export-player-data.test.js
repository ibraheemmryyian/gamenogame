import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { playerData } from '../tools/export-player-data.mjs';
import { ITEMS } from '../shared/items.js';
import { SPEED } from '../shared/constants.js';

test('the Godot player reads the same items and speeds as the web client', () => {
  const d = playerData();
  assert.deepEqual(d.itemOrder, Object.keys(ITEMS)); // the actor snapshot's held byte depends on this order
  assert.equal(d.items.carbine.rpm, ITEMS.carbine.rpm); assert.deepEqual(d.constants.SPEED, SPEED);
  const saved = JSON.parse(fs.readFileSync(new URL('../godot/player/data/player_data.json', import.meta.url), 'utf8'));
  assert.deepEqual(saved, JSON.parse(JSON.stringify(d)), 'godot/player/data/player_data.json is stale: run node tools/export-player-data.mjs');
});
