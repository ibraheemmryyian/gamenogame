// Wire format. Text frames are JSON {t:<type>,...}; binary frames start with a u8 kind.
// See docs/plans/2026-12-25-contracts.md for every message.
export const BIN = { ZOMBIES: 1, ACTORS: 2, SWARM: 3 };
export const Q = 16; // position quantisation: 1/16 m
export const ZREC = 12, AREC = 20;
// zombie record: u16 id | i16 x | i16 z | i16 y | u8 yaw | u8 state(low4)|type(high4) | u8 speed*20 | u8 flags
// flags: 1 = attacking a structure, 2 = burning, 4 = recently hit
export const encYaw = a => Math.round(((a % (Math.PI * 2) + Math.PI * 2) % (Math.PI * 2)) / (Math.PI * 2) * 256) & 255;
export const decYaw = b => b / 256 * Math.PI * 2;
/** header: u8 kind | u8 full(1 = ids absent are out of interest) | u16 count | f64 serverTime(seconds) */
export function encodeZombies(time, count, full, get) {
  const buf = new ArrayBuffer(12 + count * ZREC), v = new DataView(buf);
  v.setUint8(0, BIN.ZOMBIES); v.setUint8(1, full ? 1 : 0); v.setUint16(2, count, true); v.setFloat64(4, time, true);
  for (let i = 0, o = 12; i < count; i++, o += ZREC) {
    const z = get(i);
    v.setUint16(o, z.id, true); v.setInt16(o + 2, Math.round(z.x * Q), true); v.setInt16(o + 4, Math.round(z.z * Q), true); v.setInt16(o + 6, Math.round(z.y * Q), true);
    v.setUint8(o + 8, encYaw(z.yaw)); v.setUint8(o + 9, z.state | z.type << 4); v.setUint8(o + 10, Math.min(255, Math.round(z.speed * 20))); v.setUint8(o + 11, z.flags || 0);
  }
  return buf;
}
/** calls cb(id,x,y,z,yaw,state,type,speed,flags) per record; returns {time,full,count} */
export function decodeZombies(buf, cb) {
  const v = new DataView(buf), count = v.getUint16(2, true);
  for (let i = 0, o = 12; i < count; i++, o += ZREC) { const s = v.getUint8(o + 9); cb(v.getUint16(o, true), v.getInt16(o + 2, true) / Q, v.getInt16(o + 6, true) / Q, v.getInt16(o + 4, true) / Q, decYaw(v.getUint8(o + 8)), s & 15, s >> 4, v.getUint8(o + 10) / 20, v.getUint8(o + 11)); }
  return { time: v.getFloat64(4, true), full: v.getUint8(1) === 1, count };
}
// SWARM: the far horde as a crowd, not as people. Cells of SWARM_CELL m over the whole map that hold zombies outdoors,
// only those whose centre is further than INTEREST_R from the receiver (nearer ones arrive one by one in ZOMBIES).
// Complete every time: a cell that is absent is empty. About once a second.
// header: u8 kind | u8 cell size m | u16 count | f64 serverTime;  record: u8 gx | u8 gz | u8 bodies | u8 awake | i8 vx*16 | i8 vz*16
// gx,gz: cell = floor((x + HALF) / size); centre x = (gx + .5) * size - HALF. bodies and awake are capped at 255; v = mean velocity m/s.
export const SWARM_CELL = 8, SREC = 6;
export function encodeSwarm(time, cells) {
  const n = cells.length / 5, buf = new ArrayBuffer(12 + n * SREC), v = new DataView(buf);
  v.setUint8(0, BIN.SWARM); v.setUint8(1, SWARM_CELL); v.setUint16(2, n, true); v.setFloat64(4, time, true);
  for (let i = 0, o = 12; i < n; i++, o += SREC) { const c = cells[i * 5], q = i * 5; v.setUint8(o, c & 255); v.setUint8(o + 1, c >> 8); v.setUint8(o + 2, Math.min(255, cells[q + 1])); v.setUint8(o + 3, Math.min(255, cells[q + 2])); v.setInt8(o + 4, Math.max(-127, Math.min(127, Math.round(cells[q + 3] * 16)))); v.setInt8(o + 5, Math.max(-127, Math.min(127, Math.round(cells[q + 4] * 16)))); }
  return buf;
}
/** calls cb(x, z, bodies, awake, vx, vz) per cell, x/z = cell centre in world metres; returns {time, count, size} */
export function decodeSwarm(buf, cb, half) {
  const v = new DataView(buf), size = v.getUint8(1), n = v.getUint16(2, true);
  for (let i = 0, o = 12; i < n; i++, o += SREC) cb((v.getUint8(o) + 0.5) * size - half, (v.getUint8(o + 1) + 0.5) * size - half, v.getUint8(o + 2), v.getUint8(o + 3), v.getInt8(o + 4) / 16, v.getInt8(o + 5) / 16);
  return { time: v.getFloat64(4, true), count: n, size };
}
// actor record (players + NPCs): u16 id | i16 x | i16 z | i16 y | u8 yaw | i8 pitch | u8 anim | u8 flags | u8 heldItemIndex | u8 hp% | u16 spare | f32 speed
export const ANIM = { IDLE: 0, MOVE: 1, SNEAK: 2, AIM: 3, FIRE: 4, MELEE: 5, RELOAD: 6, USE: 7, DOWN: 8, DEAD: 9, SIT: 10, WORK: 11 };
export const AF = { NPC: 1, HOSTILE: 2, CROUCH: 4, LIGHT: 8, AIMING: 16 };
export function encodeActors(time, list) {
  const buf = new ArrayBuffer(12 + list.length * AREC), v = new DataView(buf);
  v.setUint8(0, BIN.ACTORS); v.setUint8(1, 1); v.setUint16(2, list.length, true); v.setFloat64(4, time, true);
  list.forEach((a, i) => { const o = 12 + i * AREC; v.setUint16(o, a.id, true); v.setInt16(o + 2, Math.round(a.x * Q), true); v.setInt16(o + 4, Math.round(a.z * Q), true); v.setInt16(o + 6, Math.round(a.y * Q), true); v.setUint8(o + 8, encYaw(a.yaw)); v.setInt8(o + 9, Math.max(-127, Math.min(127, Math.round((a.pitch || 0) * 80)))); v.setUint8(o + 10, a.anim); v.setUint8(o + 11, a.flags || 0); v.setUint8(o + 12, a.held || 0); v.setUint8(o + 13, Math.max(0, Math.min(100, Math.round(a.hp)))); v.setFloat32(o + 16, a.speed || 0, true); });
  return buf;
}
export function decodeActors(buf) {
  const v = new DataView(buf), n = v.getUint16(2, true), list = [];
  for (let i = 0; i < n; i++) { const o = 12 + i * AREC; list.push({ id: v.getUint16(o, true), x: v.getInt16(o + 2, true) / Q, z: v.getInt16(o + 4, true) / Q, y: v.getInt16(o + 6, true) / Q, yaw: decYaw(v.getUint8(o + 8)), pitch: v.getInt8(o + 9) / 80, anim: v.getUint8(o + 10), flags: v.getUint8(o + 11), held: v.getUint8(o + 12), hp: v.getUint8(o + 13), speed: v.getFloat32(o + 16, true) }); }
  return { time: v.getFloat64(4, true), list };
}
