// shared/timber-spec.json is what the Godot port checks itself against: it must say what shared/timber.js does today.
import { test } from 'node:test'; import assert from 'node:assert/strict'; import { readFileSync } from 'node:fs';
import { spec } from '../tools/timber-spec.mjs';
test('the timber spec for other clients is up to date (node tools/timber-spec.mjs rewrites it)', () => { assert.equal(readFileSync(new URL('../shared/timber-spec.json', import.meta.url), 'utf8'), spec); const s = JSON.parse(spec); assert.ok(s.cases.length >= 12 && s.probes.some(p => p.solid) && s.probes.some(p => !p.solid)); });
