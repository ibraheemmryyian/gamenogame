import { test } from 'node:test'; import assert from 'node:assert/strict';
import { pickEndpoint, tokenKeyFor } from '../client/src/endpoint.js';
const at = { protocol: 'http:', host: 'game.lan:3000' }, same = 'ws://game.lan:3000/ws';
test('production ignores ?ws= entirely', () => { for (const o of ['wss://evil.example/ws', 'ws://localhost:3100/ws']) assert.equal(pickEndpoint(at, o, false), same); });
test('development refuses non-local hosts and lookalikes', () => { for (const o of ['wss://evil.example/ws', 'ws://localhost.evil.example/ws', 'ws://localhost@evil.example/ws', 'http://localhost/ws', 'nonsense']) assert.equal(pickEndpoint(at, o, true), same); });
test('development accepts this machine', () => assert.equal(pickEndpoint(at, 'ws://localhost:3100/ws', true), 'ws://localhost:3100/ws'));
test('https pages use wss', () => assert.equal(pickEndpoint({ protocol: 'https:', host: 'h' }, null, false), 'wss://h/ws'));
test('token key differs per server', () => assert.notEqual(tokenKeyFor(same, 'A'), tokenKeyFor('ws://other:3000/ws', 'A')));
