import { test } from 'node:test'; import assert from 'node:assert/strict'; import path from 'node:path';
import { inside, polyUrl } from '../tools/lib/safe.mjs';
test('normal include paths stay under the root', () => assert.equal(inside('cache/x', 'textures/a.jpg'), path.resolve('cache/x/textures/a.jpg')));
test('escaping paths are refused', () => { for (const p of ['../a', 'a/../../b', 'a\\..\\..\\b', '/etc/a', '\\\\host\\a', 'C:\\a', 'C:a', 'a:stream', '', '.']) assert.throws(() => inside('cache/x', p), undefined, p); });
test('only the asset CDN over https is accepted', () => { assert.equal(polyUrl('https://dl.polyhaven.org/f/a.jpg'), 'https://dl.polyhaven.org/f/a.jpg'); for (const u of ['http://dl.polyhaven.org/a', 'https://dl.polyhaven.org.evil.example/a', 'https://dl.polyhaven.org@evil.example/a', 'file:///c:/a', 'https://127.0.0.1/a']) assert.throws(() => polyUrl(u), undefined, u); });
