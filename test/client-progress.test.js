// The browser's view of loot, crafting and progression: pure logic, no DOM.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import * as L from '../client/src/ui/logic.js'; import { RECIPES } from '../shared/items.js'; import { STAGES } from '../shared/progress.js';

test('locked recipes show but cannot be made, and sort below the ones you can make', () => {
  const r = RECIPES.find(q => q.id === 'ext_mag'), inv = [['scrap', 9], ['duct_tape', 2], ['electronics', 1], ...new Array(21).fill(null)];
  assert.deepEqual([L.recipeState(r, inv, true).locked, L.recipeState(r, inv, true).ok], [true, false]); assert.equal(L.recipeState(r, inv, true, ['ext_mag']).ok, true);
  const list = L.sortedRecipes(inv, true); const firstLocked = list.findIndex(e => e.s.locked); assert.ok(list.slice(firstLocked).every(e => e.s.locked || !e.s.ok), 'locked last');
});
test('the pack offers mending, reading and the long magazine only when they make sense', () => {
  const inv = [['pistol', 1, { mag: 3, cond: 40 }], null, null, null, null, null, ['repair_kit', 1], ['schematic', 1, { r: 'sheet_metal' }], ['ext_mag', 1], ...new Array(15).fill(null)];
  assert.equal(L.itemActions(inv, 6, 0)[0], 'use'); assert.equal(L.itemActions(inv, 7, 0)[0], 'use'); assert.equal(L.itemActions(inv, 8, 0)[0], 'attach');
  inv[0] = ['pistol', 1, { mag: 3, cond: 100, ext: 1 }]; assert.ok(!L.itemActions(inv, 6, 0).includes('use'), 'nothing to mend'); assert.ok(!L.itemActions(inv, 8, 0).includes('attach'), 'already fitted');
  inv[0] = ['rifle', 1, { mag: 0 }]; assert.ok(!L.itemActions(inv, 8, 0).includes('attach'), 'does not fit a rifle');
  assert.equal(L.heldLabel('pistol', { mag: 3, cond: 0, ext: 1 }), 'Service Pistol, long magazine, jammed'); assert.equal(L.heldLabel('knife', { cond: 10 }), 'Survival Knife, falling apart'); assert.equal(L.heldLabel('pistol'), 'Service Pistol');
  const f = Object.fromEntries(L.itemFacts('pistol', { mag: 20, ext: 1, cond: 30 })); assert.equal(f.Magazine, '20 of 24'); assert.equal(f.Condition, '30%, worn'); assert.equal(f.Rarity, 'Rare');
});
test('the road page counts towards each milestone and knows the rank', () => {
  const v = L.roadView({ record: { done: ['search10', 'make1', 'day1', 'bed'], searched: 14, made: 3, bestDays: 1.4, built: ['spawn'] } }); assert.equal(v.rank, 1); assert.equal(v.name, 'Scavenger');
  const settler = v.stages[2]; assert.ok(settler.next); assert.deepEqual(settler.milestones.find(m => m.id === 'make15'), { id: 'make15', text: 'Make 15 things', done: false, have: 3, goal: 15 }); assert.equal(settler.milestones.find(m => m.id === 'bed').done, true);
  assert.equal(L.roadView(undefined).rank, 0); assert.equal(v.stages.length, STAGES.length); assert.equal(L.rankName(3), 'Outfitter');
  assert.deepEqual(L.skillView({ skills: { scav: 130 } }).map(k => k.level), [2, 0, 0]);
});
