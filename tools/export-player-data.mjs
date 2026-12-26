// Writes the item table and the movement constants the Godot player module reads (godot/player/data/player_data.json).
// usage: node tools/export-player-data.mjs [outFile]
// shared/items.js and shared/constants.js stay the source of truth: rerun this after changing a weapon or a speed.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { ITEMS } from '../shared/items.js';
import { SPEED, PLAYER_R, PLAYER_H, SILL_H, HALF, N } from '../shared/constants.js';
import { ANIM, AF } from '../shared/protocol.js';

export function playerData() {
  const items = {};
  for (const [id, d] of Object.entries(ITEMS)) items[id] = JSON.parse(JSON.stringify(d));
  return {
    format: 1,
    // the actor snapshot's held byte is 1 + the item's index in this order (0 = empty hands)
    itemOrder: Object.keys(ITEMS),
    items,
    constants: { SPEED, PLAYER_R, PLAYER_H, SILL_H, HALF, N },
    anim: ANIM, actorFlags: AF,
  };
}

if (process.argv[1] && fileURLToPath(import.meta.url) === path.resolve(process.argv[1])) {
  const here = path.dirname(fileURLToPath(import.meta.url));
  const out = process.argv[2] || path.join(here, '..', 'godot', 'player', 'data', 'player_data.json');
  fs.mkdirSync(path.dirname(out), { recursive: true });
  fs.writeFileSync(out, JSON.stringify(playerData(), null, 1) + '\n');
  console.log(`wrote ${out}: ${Object.keys(ITEMS).length} items`);
}
