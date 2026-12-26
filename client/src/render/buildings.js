// Architecture from world.edges and layouts. Per building: far shell, detailed shell, openings
// (glass, shards, doors as instances) and interiors built storey by storey near the camera.
import * as THREE from 'three';
import { N, HALF, FLOOR_H, WALL_T, DOOR_H, SILL_H, WIN_TOP, EDGE, NF, DX, DZ, STAIR_LEN } from '../../../shared/constants.js';
import { baseKind } from '../../../shared/timber-world.js';
import { RNG, hash32 } from '../../../shared/rng.js';
import { Geo } from './geo.js';
import { L } from './materials.js';
import { patch, U, SUN_ONLY, DETAIL } from './core.js';
import { decorate, STYLES, signTexture } from './facade.js';
import { instancedDepth } from './props.js';

const T2 = WALL_T / 2, isWin = k => k === EDGE.WINDOW || k === EDGE.WINDOW_BROKEN, isDoor = k => k === EDGE.DOOR || k === EDGE.DOOR_OPEN;
const solidish = k => k !== EDGE.OPEN && k !== EDGE.RAIL;
const CEIL = FLOOR_H - .25, GONE = new THREE.Matrix4().makeScale(0, 0, 0), ROT = new THREE.Matrix4(), FLIP = new THREE.Vector3(-1, 1, 1);
const INT_MAX = 46, DET_MAX = 135;
const TALL = 6, CHUNK = 4; // a building taller than TALL storeys loads its interior CHUNK storeys at a time, only around the camera's storey

const ROOM = { // wall [layer,tint], dado tint, floor [layer,tint], grime
  ward: [[L.plaster, 0xd3d8cf], 0x8fa79a, [L.tiles, 0xc9cdc6], 120], icu: [[L.plaster, 0xcfd6d6], 0x86a0a6, [L.tiles, 0xc4cbcb], 110], pharmacy: [[L.plaster, 0xd9d9d0], 0x9fb1a4, [L.tiles, 0xd0d0c8], 100],
  corridor: [[L.plaster, 0xc9cabf], 0x93a097, [L.tiles, 0xb8b9b0], 150], lobby: [[L.plaster, 0xd6d1c4], 0, [L.tiles, 0xc8c2b4], 120], office: [[L.plaster, 0xcfcdc6], 0, [L.carpet, 0xb0b4ba], 90], meeting: [[L.plaster, 0xd2cec2], 0, [L.carpet, 0xa8adb0], 80],
  storage: [[L.concrete, 0xb9b8b2], 0, [L.concrete_floor, 0xa9a8a2], 160], stairs: [[L.concrete, 0xbcbab2], 0x8b8f88, [L.concrete_floor, 0xa8a69f], 170], bedroom: [[L.plaster_old, 0xcabfae], 0, [L.wood_floor, 0xcdbfae], 90], living: [[L.plaster_old, 0xc6b998], 0, [L.wood_floor, 0xc9b69e], 100],
  kitchen: [[L.plaster, 0xd3cbb0], 0, [L.tiles, 0xc7beab], 120], bath: [[L.tiles, 0xd6dbd8], 0, [L.tiles, 0xc3c8c8], 130], retail: [[L.plaster, 0xd3d1c8], 0, [L.tiles, 0xc4c3bb], 120], armory: [[L.concrete, 0xb4b6b0], 0x7f8577, [L.concrete_floor, 0xa7a8a2], 120],
};
const RAW = { barn: [[L.planks, 0xb39a7c], 0, [L.mud, 0xc0b09a], 120], cabin: [[L.planks, 0xc2a077], 0, [L.wood_floor, 0xbd9c78], 80], warehouse: [[L.corrugated, 0xa6a8a6], 0, [L.concrete_floor, 0xa6a49c], 140] };

export class Buildings {
  constructor(world, assets, arr, surfMat, sky, props, quality) {
    this.w = world; this.mat = surfMat; this.sky = sky; this.props = props; this.q = quality; this.group = new THREE.Group(); this.group.name = 'buildings'; this.active = [];
    this.signTex = signTexture();
    this.signMat = patch(new THREE.MeshStandardMaterial({ map: this.signTex, roughness: .55, metalness: .1 }), { key: 'sign', wet: true });
    this._parts();
    this.b = world.buildings.map(b => {
      const o = { b, x: b.x + b.w / 2 - HALF, z: b.z + b.d / 2 - HALF, r: Math.hypot(b.w, b.d) / 2, g: Object.assign(new THREE.Group(), { matrixAutoUpdate: false }), far: null, det: null, dark: null, signs: null, floors: new Array(b.floors).fill(null), loaded: 0, open: false, agit: 0, agitT: 0, st: STYLES[b.type] || STYLES.office, rooms: null, shake: [0, 0, 0] };
      o.box = new THREE.Box3(new THREE.Vector3(b.x - HALF, b.baseY - 1, b.z - HALF), new THREE.Vector3(b.x + b.w - HALF, b.topY + 6, b.z + b.d - HALF)); this.group.add(o.g);
      o.far = new THREE.Mesh(this._shell(o, true).build(), surfMat); o.far.receiveShadow = true; o.g.add(o.far); o.sh = new THREE.Mesh(o.far.geometry, surfMat); o.sh.castShadow = true; o.sh.layers.set(SUN_ONLY); o.g.add(o.sh); return o;
    });
  }
  // ---- shared opening parts
  _parts() {
    const glass = this.glassMat = new THREE.MeshStandardMaterial({ color: 0x0e1413, roughness: .07, metalness: 0, transparent: true, opacity: .5, side: THREE.DoubleSide, depthWrite: false, envMapIntensity: 1.35, forceSinglePass: true }); // two passes would also rebuild the material twice per draw
    patch(glass, { sky: 'none', key: 'glass', vertexPars: 'varying vec2 vG; varying float vGs; attribute float aRat; uniform float uRat;', vertexSetup: 'vG = uv; vGs = instanceMatrix[3].x*3.1 + instanceMatrix[3].z*1.7 + instanceMatrix[3].y;', uniforms: { uRat: this.uRat = { value: 0 } },
      vertexPos: 'transformed.z += aRat * sin(uTime*(61.0 + 17.0*fract(vGs)) + vGs) * 0.035 * (1.0 - pow(abs(uv.x*2.0-1.0),3.0));',
      fragPars: 'varying vec2 vG; varying float vGs;', fragColor: `vec3 gn = texture2D(uNoise, vG*vec2(0.31,0.42) + fract(vGs*0.371)).rgb; float dirt = smoothstep(0.35, 0.95, gn.g*0.6 + gn.r*0.4) * 0.5 + 0.45*smoothstep(0.25, 0.0, vG.y) * gn.r; diffuseColor.rgb = mix(diffuseColor.rgb, vec3(0.16,0.155,0.135), dirt); float gdirt = dirt;`,
      fragRough: 'roughnessFactor = mix(0.05, 0.55, gdirt);', fragNormal: 'normal = normalize(normal + (texture2D(uNoise, vG*0.13+fract(vGs*0.77)).rgb - 0.5) * 0.045);',
      fragEnd: 'float gf = pow(1.0 - abs(dot(normalize(vViewPosition), normal)), 3.0); gl_FragColor.a = clamp(0.26 + gdirt * 0.55 + gf * 0.65, 0.0, 0.96);' });
    const pg = this.paneGeo = new THREE.PlaneGeometry(1, 1);
    // shards: jagged teeth left around the frame
    this.shardGeos = [1, 2, 3].map(seed => { const r = new RNG(seed * 977), p = [], uv = [], ix = []; const tooth = (a, b, c) => { const i = p.length / 3; for (const q of [a, b, c]) { p.push(q[0] - .5, q[1] - .5, (r.next() - .5) * .006); uv.push(...q); } ix.push(i, i + 1, i + 2); };
      const side = (f, big) => { let t = 0; while (t < 1) { const w = r.range(.05, .2), e = Math.min(1, t + w), h = r.chance(.22) ? 0 : r.range(.03, big); if (h) tooth(f(t, 0), f(e, 0), f(t + (e - t) * r.range(.15, .85), h)); t = e; } };
      side((t, h) => [t, h * .74], .34); side((t, h) => [t, 1 - h * .74], .2); side((t, h) => [h, t], .24); side((t, h) => [1 - h, t], .24);
      const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(p, 3)); g.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2)); g.setIndex(ix); g.computeVertexNormals(); return g; });
    const door = (glassy, tint, layer) => { // hinge at x=0, panel extends +x, faces +z outside
      const g = new Geo(512), W = .86, H = DOOR_H - .06, t = .022; g.mat(layer, tint, 110);
      if (glassy) { g.bbox(0, .02, -t, .1, H, t, .006); g.bbox(W - .1, .02, -t, W, H, t, .006); g.bbox(.1, .02, -t, W - .1, .26, t, .006); g.bbox(.1, H - .1, -t, W - .1, H, t, .006); g.bbox(.1, 1.0, -t, W - .1, 1.07, t, .006); g.mat(L.plain_metal, 0x9a9a98, 40); g.tube(W - .16, .85, .06, W - .16, 1.35, .06, .012, .012, 8); g.tube(W - .16, .85, -.06, W - .16, 1.35, -.06, .012, .012, 8); g.mat(L.plain, 0x0b0f10, 20); g.box(.1, .26, -.004, W - .1, H - .1, .004, 15); }
      else { g.bbox(0, .015, -t, W, H, t, .005); g.mat(layer, tint, 150, .8); for (const [y0, y1] of [[.18, .95], [1.1, H - .16]]) for (const [x0, x1] of [[.1, .4], [.47, .77]]) for (const s of [-1, 1]) g.bbox(x0, y0, s > 0 ? t - .004 : -t - .008, x1, y1, s > 0 ? t + .008 : -t + .004, .007); g.mat(L.plain_metal, 0x8f7f5a, 60); for (const s of [-1, 1]) { g.tube(W - .07, 1.0, s * t, W - .07, 1.0, s * .07, .013, .013, 8); g.tube(W - .07, 1.0, s * .065, W - .17, 1.0, s * .065, .011, .009, 8); } }
      return g.build(); };
    this.doorGeos = { glass: door(true, 0x4c4f50, L.metal), wood: door(false, 0x8b6f52, L.planks), paint: door(false, 0x5b6a63, L.metal), white: door(false, 0xb9b5aa, L.planks) };
  }
  // side frame: s runs to the right seen from outside, y from the ground floor, o outwards
  side(b, q) {
    const X0 = b.x - HALF, Z0 = b.z - HALF, y = b.baseY; const len = q & 1 ? b.d : b.w;
    const m = q === 2 ? [1, 0, 0, 0, 1, 0, 0, 0, 1, X0, y, Z0 + b.d] : q === 0 ? [-1, 0, 0, 0, 1, 0, 0, 0, -1, X0 + b.w, y, Z0] : q === 1 ? [0, 0, -1, 0, 1, 0, 1, 0, 0, X0 + b.w, y, Z0 + b.d] : [0, 0, 1, 0, 1, 0, -1, 0, 0, X0, y, Z0];
    const cell = s => q === 2 ? [s, b.d - 1] : q === 0 ? [b.w - 1 - s, 0] : q === 1 ? [b.w - 1, b.d - 1 - s] : [0, s];
    return { m, len, cell, q, node: (f, s) => { const [x, z] = cell(s); return this.w.bnode(b, f, x, z); }, kind: (f, s) => { const [x, z] = cell(s); return baseKind(this.w, this.w.bnode(b, f, x, z), q); } }; // logs barring a door leave the door drawn behind them
  }
  _shell(o, lo) {
    const { b, st } = o, g = new Geo(lo ? 4096 : 32768), rng = new RNG(b.seed ^ 0x51ab), pick = st.walls[hash32(b.seed, 3) % st.walls.length];
    o.wall = pick; const wallMat = (f) => { const w = f === 0 && st.base ? st.base : pick; g.mat(w[0], w[1], w[2] ?? 90); };
    const pitched = !!st.pitch, H = b.floors * FLOOR_H, lowest = this._lowest(b);
    for (let q = 0; q < 4; q++) {
      const S = this.side(b, q), n = S.len; g.frame(S.m);
      // foundation
      g.mat(L.concrete_dirty, 0xb0aea6, 170); if (lo) g.quad(-T2, lowest, T2, n + T2, lowest, T2, n + T2, 0, T2, -T2, 0, T2); else { g.box(-T2 - .05, lowest, 0, n + T2 + .05, .12, T2 + .05, 4 | 16); }
      for (let f = 0; f < b.floors; f++) {
        const y0 = f * FLOOR_H, y1 = y0 + FLOOR_H, k = []; for (let s = 0; s < n; s++) k.push(S.kind(f, s));
        const E = s => s <= 0 ? -T2 : s >= n ? n + T2 : s, under = st.band && f < b.floors - 1 ? y1 - .3 : y1, // water runs down from ledges: walls are darkest right below a band or sill and at the splash line, and clear further down
          clean = (y, sill) => Math.min(f === 0 ? .5 + .5 * Math.min(1, (y - y0) / .85) : 1, y > under ? .5 : .56 + .44 * Math.min(1, (under - y) / .75), sill ? .42 + .58 * Math.min(1, (y1s - y) / .6) : 1), y1s = y0 + SILL_H,
          face = (s0, s1, a, c, sill) => { if (c - a < 1e-3) return; const ys = [a, ...[y0 + .85, y1s - .6, under - .75, under].sort((p, q) => p - q).filter((y, i, l) => y > a + .04 && y < c - .04 && !(l[i - 1] > y - .04)), c]; for (let i = 0; i < ys.length - 1; i++) { const p = clean(ys[i], sill), q = clean(ys[i + 1], sill); g.quad(E(s0), ys[i], T2, E(s1), ys[i], T2, E(s1), ys[i + 1], T2, E(s0), ys[i + 1], T2, [p, p, q, q]); } };
        for (let s = 0; s < n;) {
          let e = s + 1; const w = isWin(k[s]), d = isDoor(k[s]); while (e < n && isWin(k[e]) === w && isDoor(k[e]) === d) e++;
          wallMat(f);
          if (!w && !d) { face(s, e, y0, y1); s = e; continue; }
          const top = y0 + (d ? DOOR_H : WIN_TOP), bot = d ? y0 : y0 + SILL_H, a = s + .07, c = e - .07;
          face(s, e, top, y1); if (w) face(s, e, y0, bot, true);
          g.quad(E(s), bot, T2, a, bot, T2, a, top, T2, E(s), top, T2); g.quad(c, bot, T2, E(e), bot, T2, E(e), top, T2, c, top, T2);
          if (lo) { if (w) { g.mat(L.plain, 0x15191b, 30); g.quad(a, bot, 0, c, bot, 0, c, top, 0, a, top, 0); for (let i = s; i <= e; i += Math.max(1, st.mull || 1)) { g.mat(st.frame[0], st.frame[1], 60); const m = Math.min(Math.max(i, a), c); g.quad(m - .035, bot, .02, m + .035, bot, .02, m + .035, top, .02, m - .035, top, .02); } } else { g.mat(L.planks, 0x5a4c40, 100); g.quad(a, bot, .0, c, bot, .0, c, top, .0, a, top, .0); } s = e; continue; }
          // reveals (outer half, the inner half belongs to the interior)
          const R0 = -.02, rv = [.75, .5, .5, .75]; g.quad(a, bot, T2, a, bot, R0, a, top, R0, a, top, T2, rv); g.quad(c, bot, R0, c, bot, T2, c, top, T2, c, top, R0, [.5, .75, .75, .5]); g.quad(a, top, R0, c, top, R0, c, top, T2, a, top, T2, [.35, .35, .6, .6]);
          if (w) g.quad(a, bot, T2, c, bot, T2, c, bot, R0, a, bot, R0);
          g.mat(st.frame[0], st.frame[1], 70); const fw = .045, z0 = -.035, z1 = .035;
          if (w) {
            // above the second storey of a tall building nobody gets close to the frames: flat strips instead of bevelled bars keep a tower's shell small
            const fb = b.floors > TALL && f >= 2 ? (x0, y0, _, x1, y1, zf) => g.quad(x0, y0, zf, x1, y0, zf, x1, y1, zf, x0, y1, zf) : (...p) => g.bbox(...p, .006);
            fb(a, bot, z0, a + fw, top, z1); fb(c - fw, bot, z0, c, top, z1); fb(a + fw, bot, z0, c - fw, bot + fw, z1); fb(a + fw, top - fw, z0, c - fw, top, z1);
            for (let i = s + 1; i < e; i++) fb(i - .03, bot + fw, z0, i + .03, top - fw, z1);
            if (st.transom) { const ty = bot + (top - bot) * st.transom; for (let i = s; i < e; i++) g.bbox(Math.max(a, i) + .03, ty - .016, z0 * .7, Math.min(c, i + 1) - .03, ty + .016, z1 * .7, .005); }
            if (st.grid) for (let i = s; i < e; i++) g.bbox(i + .485, bot + fw, z0 * .6, i + .515, top - fw, z1 * .6, .005);
            g.mat(st.sill[0], st.sill[1], 120); g.bbox(a - .07, bot - .075, T2 - .06, c + .07, bot + .012, T2 + st.sillOut, .012);
            if (st.lintel) { g.mat(st.lintel[0], st.lintel[1], 90); g.bbox(a - .12, top - .005, T2 - .05, c + .12, top + .2, T2 + .03, .012); }
            if (st.casing) { g.mat(st.casing[0], st.casing[1], 60); g.bbox(a - .11, bot - .02, T2 - .02, a, top + .02, T2 + .028, .008); g.bbox(c, bot - .02, T2 - .02, c + .11, top + .02, T2 + .028, .008); g.bbox(a - .14, top, T2 - .02, c + .14, top + .14, T2 + .035, .008); }
          } else {
            g.bbox(a, y0, -T2, a + .05, top, .05, .008); g.bbox(c - .05, y0, -T2, c, top, .05, .008); g.bbox(a, top - .06, -T2, c, top, .05, .008);
            if (e - s > 2) for (let i = s + 1; i < e; i++) g.bbox(i - .03, y0, -.05, i + .03, top - .06, .05, .008);
            if (st.casing) { g.mat(st.casing[0], st.casing[1], 60); g.bbox(a - .12, y0, T2 - .02, a, top + .02, T2 + .03, .008); g.bbox(c, y0, T2 - .02, c + .12, top + .02, T2 + .03, .008); g.bbox(a - .15, top, T2 - .02, c + .15, top + .15, T2 + .04, .008); }
            // threshold and steps down to the real ground
            g.mat(L.concrete, 0xa5a39b, 140); g.bbox(a, y0 - .1, -T2, c, y0 + .012, T2 + .05, .01);
            const [cx, cz] = S.cell(s), gx = b.x + cx + .5 + DX[q] * 1.2, gz = b.z + cz + .5 + DZ[q] * 1.2, drop = b.baseY - this.w.cellHeight(gx, gz); if (f === 0 && drop > .2) { const ns = Math.ceil(drop / .18); for (let i = 1; i <= ns; i++) g.bbox(s - .15, -drop - .4, T2 + (i - 1) * .3, e + .15, -i * drop / (ns + 1) + 0, T2 + i * .3 + .02, .015); }
          }
          s = e;
        }
      }
    }
    g.frame(null); o.signList = []; decorate(g, o, this, { lo, rng, H, pitched, T2 }); g.frame(null); return g;
  }
  _lowest(b) { let lo = 0; for (let x = 0; x <= b.w; x += 2) for (const z of [0, b.d]) lo = Math.min(lo, this.w.cellHeight(b.x + x, b.z + z) - b.baseY); for (let z = 0; z <= b.d; z += 2) for (const x of [0, b.w]) lo = Math.min(lo, this.w.cellHeight(b.x + x, b.z + z) - b.baseY); return lo - .4; }
  _detail(o) {
    const m = o.det = new THREE.Mesh(this._shell(o, false).build(), this.mat); m.castShadow = m.receiveShadow = true; o.g.add(m);
    if (o.signList.length) { // sign quads: [frame, s0,y0,s1,y1,o, u0,v0,u1,v1]
      const p = [], uv = [], nr = [], ix = []; for (const [F, s0, y0, s1, y1, z, u0, v0, u1, v1] of o.signList) { const i = p.length / 3; for (const [s, y, u, v] of [[s0, y0, u0, v0], [s1, y0, u1, v0], [s1, y1, u1, v1], [s0, y1, u0, v1]]) { p.push(F[0] * s + F[3] * y + F[6] * z + F[9], F[1] * s + F[4] * y + F[7] * z + F[10], F[2] * s + F[5] * y + F[8] * z + F[11]); nr.push(F[6], F[7], F[8]); uv.push(u, v); } ix.push(i, i + 1, i + 2, i, i + 2, i + 3); }
      const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(p, 3)); g.setAttribute('normal', new THREE.Float32BufferAttribute(nr, 3)); g.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2)); g.setIndex(ix); const s = new THREE.Mesh(g, this.signMat); s.receiveShadow = true; o.g.add(s);
    }
    this._dark(o); this.openings(o);
  }
  // shallow fake rooms behind the glass while the interior is not loaded
  _dark(o) {
    const { b } = o, step = b.floors > TALL ? CHUNK : b.floors; o.darks = [];
    for (let f0 = 0; f0 < b.floors; f0 += step) { // one mesh per chunk of storeys, so a chunk whose real rooms are loaded can hide its fake ones
      const f1 = Math.min(b.floors, f0 + step), m = this._darkPart(o, f0, f1); if (m) { m.userData.f0 = f0; m.userData.f1 = f1; o.darks.push(m); }
    }
    o.dark = o.darks[0] || null;
  }
  _darkPart(o, f0, f1) {
    const { b } = o, g = new Geo(2048), r = new RNG(b.seed ^ 99 ^ f0 * 131);
    for (let q = 0; q < 4; q++) { const S = this.side(b, q); g.frame(S.m); for (let f = f0; f < f1; f++) for (let s = 0; s < S.len; s++) { const k = S.kind(f, s); if (!isWin(k) && !isDoor(k)) continue; const y0 = f * FLOOR_H, y1 = y0 + FLOOR_H, z = -.55;
      if (b.floors > TALL && isWin(k)) { // a tall building's glass runs whole bays: one dark box per run of windows instead of one per pane
        let e = s + 1; while (e < S.len && isWin(S.kind(f, e))) e++;
        g.mat(L.plaster, 0x1b1c1b, 0); g.quad(s, y0, z, e, y0, z, e, y1, z, s, y1, z); g.mat(L.plaster, 0x131413, 0); g.quad(s, y0, -T2, s, y0, z, s, y1, z, s, y1, -T2); g.quad(e, y0, z, e, y0, -T2, e, y1, -T2, e, y1, z);
        g.quad(s, y0 + SILL_H, -T2, e, y0 + SILL_H, -T2, e, y0 + SILL_H, z, s, y0 + SILL_H, z); g.quad(s, y0 + WIN_TOP, z, e, y0 + WIN_TOP, z, e, y0 + WIN_TOP, -T2, s, y0 + WIN_TOP, -T2);
        for (let i = s; i < e; i++) if (r.chance(.3)) { const c = r.pick([0x8d877a, 0x7b7466, 0x99958a, 0x5f5a52]), d = r.range(.25, 1.35); g.mat(L.fabric, c, 60); g.quad(i, y0 + WIN_TOP - d, -.16, i + 1, y0 + WIN_TOP - d, -.16, i + 1, y0 + WIN_TOP, -.14, i, y0 + WIN_TOP, -.14); }
        s = e - 1; continue;
      }
      g.mat(L.plaster, 0x1b1c1b, 0); g.quad(s, y0, z, s + 1, y0, z, s + 1, y1, z, s, y1, z); g.mat(L.plaster, 0x131413, 0); if (s === 0 || !isWin(S.kind(f, s - 1))) g.quad(s, y0, -T2, s, y0, z, s, y1, z, s, y1, -T2); if (s === S.len - 1 || !isWin(S.kind(f, s + 1))) g.quad(s + 1, y0, z, s + 1, y0, -T2, s + 1, y1, -T2, s + 1, y1, z); g.quad(s, y0 + SILL_H, -T2, s + 1, y0 + SILL_H, -T2, s + 1, y0 + SILL_H, z, s, y0 + SILL_H, z); g.quad(s, y0 + WIN_TOP, z, s + 1, y0 + WIN_TOP, z, s + 1, y0 + WIN_TOP, -T2, s, y0 + WIN_TOP, -T2);
      if (isWin(k) && r.chance(.3)) { const c = r.pick([0x8d877a, 0x7b7466, 0x99958a, 0x5f5a52]), d = r.range(.25, 1.35); g.mat(L.fabric, c, 60); g.quad(s, y0 + WIN_TOP - d, -.16, s + 1, y0 + WIN_TOP - d, -.16, s + 1, y0 + WIN_TOP, -.14, s, y0 + WIN_TOP, -.14); } } }
    if (!g.n) return null; const m = new THREE.Mesh(g.build(), this.mat); o.g.add(m); return m;
  }
  /** every window owns a pane and a set of shards, every door leaf an instance; a change only edits those */
  openings(o) {
    const { b, st } = o; for (const m of o.inst || []) { o.g.remove(m); m.dispose(); if (m.userData.own) m.geometry.dispose(); } o.inst = []; o.slots = new Map(); o.glass = null;
    const panes = [], sh = [[], [], []], doors = [[], []];
    for (let q = 0; q < 4; q++) { const S = this.side(b, q), F = new THREE.Matrix4().set(S.m[0], S.m[3], S.m[6], S.m[9], S.m[1], S.m[4], S.m[7], S.m[10], S.m[2], S.m[5], S.m[8], S.m[11], 0, 0, 0, 1);
      for (let f = 0; f < b.floors; f++) for (let s = 0; s < S.len; s++) { const k = S.kind(f, s), y0 = f * FLOOR_H; if (!isWin(k) && !isDoor(k)) continue; const slot = { k: -1, q, f, s, F, y0, win: isWin(k) }; o.slots.set((f * 512 + s) * 4 + q, slot);
        if (slot.win) { slot.M = new THREE.Matrix4().makeScale(.94, WIN_TOP - SILL_H - .05, 1).setPosition(s + .5, y0 + (WIN_TOP + SILL_H) / 2, 0).premultiply(F); slot.v = hash32(b.seed, f * 64 + s, q) % 3; slot.i = panes.push(slot) - 1; slot.j = sh[slot.v].push(slot) - 1; }
        else { slot.left = s > 0 && isDoor(S.kind(f, s - 1)); slot.M = new THREE.Matrix4(); slot.i = doors[+slot.left].push(slot) - 1; } } } // second leaf hinges on the other jamb
    const mk = (geo, mat, list, shadow, own) => { const im = new THREE.InstancedMesh(geo, mat, list.length); list.forEach((q, i) => im.setMatrixAt(i, q.win ? q.M : this._leaf(o, q, EDGE.DOOR))); im.instanceMatrix.setUsage(THREE.DynamicDrawUsage); im.computeBoundingSphere(); im.castShadow = shadow; im.receiveShadow = true; im.customDepthMaterial = instancedDepth; im.matrixAutoUpdate = false; im.userData.own = own; o.g.add(im); o.inst.push(im); return im; };
    const rat = (g, n) => { const c = new THREE.BufferGeometry(); for (const k in g.attributes) c.setAttribute(k, g.attributes[k]); c.setIndex(g.index); c.setAttribute('aRat', new THREE.InstancedBufferAttribute(new Float32Array(n), 1).setUsage(THREE.DynamicDrawUsage)); return c; };
    if (panes.length) { o.glass = mk(rat(this.paneGeo, panes.length), this.glassMat, panes, false, true); o.glass.renderOrder = 3; } o.shards = sh.map((l, i) => { if (!l.length) return null; const m = mk(rat(this.shardGeos[i], l.length), this.glassMat, l, false, true); m.renderOrder = 3; return m; });
    o.leaves = doors.map(l => l.length ? mk(this.doorGeos[st.door], this._doorMat(), l, true, false) : null); for (const q of o.slots.values()) this._open(o, q);
  }
  _leaf(o, q, k) { const open = k === EDGE.DOOR_OPEN ? 1.65 + (hash32(o.b.seed, q.s, q.q) % 40) / 100 : 0; q.M.makeTranslation(q.left ? q.s + .93 : q.s + .07, q.y0 + .01, 0); if (q.left) q.M.scale(FLIP); return q.M.multiply(ROT.makeRotationY(open)).premultiply(q.F); }
  /** bring one opening in line with the world */
  _open(o, q) {
    const k = this.side(o.b, q.q).kind(q.f, q.s); if (k === q.k) return; q.k = k; const put = (m, i, M) => { m.setMatrixAt(i, M); m.instanceMatrix.addUpdateRange(i * 16, 16); m.instanceMatrix.needsUpdate = true; };
    if (q.win) { put(o.glass, q.i, k === EDGE.WINDOW ? q.M : GONE); const sh = o.shards[q.v]; put(sh, q.j, k === EDGE.WINDOW_BROKEN ? q.M : GONE); sh.userData.n = (sh.userData.n || 0) + (k === EDGE.WINDOW_BROKEN ? 1 : 0); sh.userData.any = sh.userData.n > 0; } else put(o.leaves[+q.left], q.i, isDoor(k) ? this._leaf(o, q, k) : GONE);
  }
  _doorMat() { return this._dm ||= (() => { const m = this.mat.clone(); m.onBeforeCompile = this.mat.onBeforeCompile; m.customProgramCacheKey = this.mat.customProgramCacheKey; m.side = THREE.DoubleSide; return m; })(); }
  _mirrorMat() { return this._doorMat(); }
  // ---- interiors
  _roomMap(o) { const { b } = o; return o.rooms ||= b.layout.floors.map((_, f) => { const a = new Array(b.w * b.d).fill('corridor'); for (const r of b.layout.rooms) if (r.f === f) for (let z = r.z; z < r.z + r.d; z++) for (let x = r.x; x < r.x + r.w; x++) a[z * b.w + x] = r.kind; return a; }); }
  _interior(o, f) {
    const { b } = o, w = this.w, W = b.w, D = b.d, g = new Geo(16384), rooms = this._roomMap(o)[f], X0 = b.x - HALF, Z0 = b.z - HALF, y = b.baseY + f * FLOOR_H, at = (x, z) => x >= 0 && z >= 0 && x < W && z < D, node = (x, z) => w.bnode(b, f, x, z), raw = RAW[b.type];
    g.floor = f; const E = (x, z, q) => at(x, z) ? w.edge(node(x, z), q) : 0, R = (x, z) => raw || ROOM[rooms[z * W + x]] || ROOM.storage, hole = (x, z, ff) => ff < b.floors && ff > 0 && !!(w.flags[w.bnode(b, ff, x, z)] & NF.HOLE);
    // floors and ceilings, greedy
    const greedy = (key, emit) => { const done = new Uint8Array(W * D); for (let z = 0; z < D; z++) for (let x = 0; x < W; x++) { if (done[z * W + x]) continue; const k = key(x, z); if (k == null) continue; let a = 1, c = 1; while (x + a < W && !done[z * W + x + a] && key(x + a, z) === k) a++; o: while (z + c < D) { for (let i = 0; i < a; i++) if (done[(z + c) * W + x + i] || key(x + i, z + c) !== k) break o; c++; } for (let j = 0; j < c; j++) done.fill(1, (z + j) * W + x, (z + j) * W + x + a); emit(x, z, a, c, k); } };
    greedy((x, z) => hole(x, z, f) ? null : R(x, z), (x, z, a, c, r) => { g.mat(r[2][0], r[2][1], r[3]); g.quad(X0 + x, y, Z0 + z + c, X0 + x + a, y, Z0 + z + c, X0 + x + a, y, Z0 + z, X0 + x, y, Z0 + z); });
    const top = f === b.floors - 1, cy = y + (top ? FLOOR_H - .06 : CEIL); g.mat(raw ? L.planks : L.plaster, raw ? 0x8d7c66 : 0xd6d4cc, 110);
    greedy((x, z) => hole(x, z, f + 1) ? null : 1, (x, z, a, c) => g.quad(X0 + x, cy, Z0 + z, X0 + x + a, cy, Z0 + z, X0 + x + a, cy, Z0 + z + c, X0 + x, cy, Z0 + z + c));
    // slab edges around stair holes (between this ceiling and the floor above)
    g.mat(L.concrete, 0xaaa89f, 110); for (let z = 0; z < D; z++) for (let x = 0; x < W; x++) if (hole(x, z, f + 1)) for (let q = 0; q < 4; q++) { const nx = x + DX[q], nz = z + DZ[q]; if (at(nx, nz) && hole(nx, nz, f + 1)) continue; let ex = X0 + x + .5 + DX[q] * .5, ez = Z0 + z + .5 + DZ[q] * .5, sx = -DZ[q] * .5, sz = DX[q] * .5; if (solidish(w.edge(w.bnode(b, f + 1, x, z), q))) { ex -= DX[q] * T2; ez -= DZ[q] * T2; } g.quad(ex - sx, y + CEIL, ez - sz, ex + sx, y + CEIL, ez + sz, ex + sx, y + FLOOR_H + .001, ez + sz, ex - sx, y + FLOOR_H + .001, ez - sz); }
    // wall faces, seen from each cell; q side frame has s to the right when looking at the wall from inside
    const cyl = cy - y;
    for (let q = 0; q < 4; q++) {
      // looking along +dir q: right hand = up x (-dir)... frame columns: s, up, towards the room
      const nX = -DX[q], nZ = -DZ[q], sX = nZ, sZ = -nX, len = q & 1 ? D : W, dep = q & 1 ? W : D;
      for (let r = 0; r < dep; r++) {
        const cell = i => { const u = (sX + sZ) > 0 ? i : len - 1 - i; return q & 1 ? [r, u] : [u, r]; };
        const [cx0, cz0] = cell(0), ox = X0 + cx0 + .5 + DX[q] * .5 - sX * .5, oz = Z0 + cz0 + .5 + DZ[q] * .5 - sZ * .5; let framed = false;
        for (let i = 0; i < len;) {
          const [x, z] = cell(i), k = E(x, z, q); if (!solidish(k)) { i++; continue; }
          if (hole(x, z, f) && !(at(x + DX[q], z + DZ[q]) === false || k === EDGE.WALL)) { i++; continue; }
          if (!framed) { g.frame([sX, 0, sZ, 0, 1, 0, nX, 0, nZ, ox, y, oz]); framed = true; }
          const room = R(x, z), left = this._perp(E, x, z, q, -1, sX, sZ, at), right = j => { const [a, c] = cell(j); return this._perp(E, a, c, q, 1, sX, sZ, at); };
          const s0 = i + (left ? T2 : 0); const Tz = T2, wall = (a, c, y0, y1, aos) => { if (y1 - y0 < 1e-3 || c - a < 1e-3) return; const dado = room[1] && y0 < 1.15; if (dado) { const m = Math.min(1.15, y1); g.mat(room[0][0], room[1], room[3]); g.quad(a, y0, Tz, c, y0, Tz, c, m, Tz, a, m, Tz); if (y1 <= 1.15) return; y0 = m; } g.mat(room[0][0], room[0][1], room[3]); g.quad(a, y0, Tz, c, y0, Tz, c, y1, Tz, a, y1, Tz, aos); };
          const base = (a, c) => { g.mat(raw ? L.planks : L.plain, raw ? 0x6d5a45 : 0x55524c, 140); g.box(a, 0, Tz - .001, c, .1, Tz + .014, 1 | 2 | 4 | 16); };
          if (k === EDGE.WALL || k === EDGE.STRUCT || k === EDGE.FENCE) {
            let e = i + 1; while (e < len && !right(e - 1)) { const [a, c] = cell(e); if (E(a, c, q) !== k || R(a, c) !== room || (hole(a, c, f) !== hole(x, z, f))) break; e++; }
            const s1 = e - (right(e - 1) ? T2 : 0); const low = hole(x, z, f) ? 0 : 0; wall(s0, s1, low, cyl); if (!hole(x, z, f)) base(s0, s1); i = e; continue;
          }
          const s1 = i + 1 - (right(i) ? T2 : 0), a = i + .07, c = i + .93, win = isWin(k), y0 = win ? SILL_H : 0, y1 = win ? WIN_TOP : DOOR_H;
          const pw = win && i > 0 && !left && (() => { const [p, r2] = cell(i - 1); return isWin(E(p, r2, q)); })(), nw = win && i + 1 < len && !right(i) && (() => { const [p, r2] = cell(i + 1); return isWin(E(p, r2, q)); })(); const aa = pw ? i : a, cc = nw ? i + 1 : c;
          wall(s0, s1, y1, cyl); if (win) { wall(s0, s1, 0, y0); base(s0, s1); } if (!pw) wall(s0, a, y0, y1); if (!nw) wall(c, s1, y0, y1);
          // reveals to the middle of the wall
          g.mat(room[0][0], room[0][1], room[3]); const Zm = isDoor(k) || win ? -.02 : 0; if (!pw) g.quad(aa, y0, Tz, aa, y0, Zm, aa, y1, Zm, aa, y1, Tz); if (!nw) g.quad(cc, y0, Zm, cc, y0, Tz, cc, y1, Tz, cc, y1, Zm); g.quad(aa, y1, Zm, cc, y1, Zm, cc, y1, Tz, aa, y1, Tz);
          if (win) { g.mat(raw ? L.planks : L.plain, raw ? 0x7a6650 : 0xaaa79e, 110); g.bbox(aa - (pw ? 0 : .05), y0 - .035, 0, cc + (nw ? 0 : .05), y0 + .008, Tz + .045, .008); }
          else { g.mat(raw ? L.planks : L.plain, raw ? 0x6d5a45 : 0x77736a, 120); g.bbox(a - .07, 0, Tz - .01, a + .012, y1 + .07, Tz + .02, .006); g.bbox(c - .012, 0, Tz - .01, c + .07, y1 + .07, Tz + .02, .006); g.bbox(a + .012, y1 - .012, Tz - .01, c - .012, y1 + .07, Tz + .02, .006); if (s0 < a - .07) base(s0, a - .07); if (s1 > c + .07) base(c + .07, s1); }
          i++;
        }
      }
    }
    g.frame(null); this._dress(g, o, f, y, X0, Z0, rooms, E, R, at, raw);
    // posts close free wall ends and convex corners
    for (let vz = 1; vz < D; vz++) for (let vx = 1; vx < W; vx++) {
      const e = [solidish(E(vx, vz - 1, 3)) || solidish(E(vx - 1, vz - 1, 1)), solidish(E(vx, vz - 1, 2)) || solidish(E(vx, vz, 0)), solidish(E(vx, vz, 3)) || solidish(E(vx - 1, vz, 1)), solidish(E(vx - 1, vz - 1, 2)) || solidish(E(vx - 1, vz, 0))]; const c = e[0] + e[1] + e[2] + e[3]; if (!c || c === 4) continue;
      const px = X0 + vx, pz = Z0 + vz; for (let q = 0; q < 4; q++) { if (e[q] || (e[(q + 1) % 4] && e[(q + 3) % 4])) continue; const rx = vx - (q === 3 ? 1 : 0), rz = vz - (q === 0 ? 1 : 0), room = R(Math.min(W - 1, rx), Math.min(D - 1, rz)); const n = [DX[q], DZ[q]], s = [n[1], -n[0]], P = (t, h) => [px + n[0] * T2 + s[0] * t, y + h, pz + n[1] * T2 + s[1] * t];
        const seg = (h0, h1) => g.quad(...P(-T2, h0), ...P(T2, h0), ...P(T2, h1), ...P(-T2, h1)); if (room[1]) { g.mat(room[0][0], room[1], room[3]); seg(0, 1.15); } g.mat(room[0][0], room[0][1], room[3]); seg(room[1] ? 1.15 : 0, cyl); }
    }
    // stairs and rails
    for (let z = 0; z < D; z++) for (let x = 0; x < W; x++) {
      const n = node(x, z), r = w.ramp[n]; const cx = X0 + x + .5, cz = Z0 + z + .5;
      if (r) { const q = r - 1, st = w.rampStep[n], rise = FLOOR_H / STAIR_LEN, h0 = st * rise, fr = [DZ[q], 0, -DX[q], 0, 1, 0, DX[q], 0, DZ[q], cx, y, cz]; g.frame(fr);
        const lx = x + DZ[q], lz = z - DX[q], rx = x - DZ[q], rz = z + DX[q], side = (a, c) => !at(a, c) || w.ramp[node(a, c)] !== r;
        for (let i = 0; i < 4; i++) { const zz = -.5 + i * .25, h = h0 + (i + .55) * rise / 4, ph = h - rise / 4; g.mat(L.concrete_floor, 0xb0aea6, 150); g.quad(-.5, h, zz + .25, .5, h, zz + .25, .5, h, zz - .015, -.5, h, zz - .015); g.mat(L.concrete, 0x8f8d86, 170); g.quad(.5, Math.max(0, ph), zz, -.5, Math.max(0, ph), zz, -.5, h, zz, .5, h, zz, [.6, .6, 1, 1]); g.mat(L.plain_metal, 0x6b6b68, 120); g.box(-.5, h - .018, zz - .02, .5, h + .003, zz + .012, 1 | 2 | 4);
          g.mat(L.plaster_grey, 0xa9a79e, 140); if (side(lx, lz)) g.quad(.5, 0, zz + .25, .5, 0, zz, .5, h, zz, .5, h, zz + .25); if (side(rx, rz)) g.quad(-.5, 0, zz, -.5, 0, zz + .25, -.5, h, zz + .25, -.5, h, zz); }
        if (st === STAIR_LEN - 1) { g.mat(L.plaster_grey, 0xa9a79e, 140); g.quad(-.5, 0, .5, .5, 0, .5, .5, h0 + rise, .5, -.5, h0 + rise, .5); }
        g.frame(null); }
      for (let q = 0; q < 4; q++) if (E(x, z, q) === EDGE.RAIL) {
        const nx = x + DX[q], nz = z + DZ[q], other = at(nx, nz) ? w.ramp[node(nx, nz)] : 0; if (!r && other) continue; if (!r && hole(x, z, f)) continue;
        const ex = cx + DX[q] * .5, ez = cz + DZ[q] * .5, tx = -DZ[q] * .5, tz = DX[q] * .5; let ya = y, yb = y; if (r) { const h0 = w.rampStep[n] * FLOOR_H / STAIR_LEN, d = r - 1, up = tx * DX[d] + tz * DZ[d]; const rise = FLOOR_H / STAIR_LEN; ya = y + h0 + (up > 0 ? 0 : up < 0 ? rise : 0); yb = y + h0 + (up > 0 ? rise : 0); }
        g.mat(L.plain_metal, 0x4b5150, 120); const ax = ex - tx, az = ez - tz, bx = ex + tx, bz = ez + tz; g.tube(ax, ya + .96, az, bx, yb + .96, bz, .024, .024, 8, false); g.tube(ax, ya + .5, az, bx, yb + .5, bz, .012, .012, 6, false); g.tube(ax, ya + .16, az, bx, yb + .16, bz, .012, .012, 6, false); for (const t of [0, .5]) { const px = ax + (bx - ax) * t, pz = az + (bz - az) * t, py = ya + (yb - ya) * t; g.tube(px, py, pz, px, py + .96, pz, .016, .016, 6, false); }
      }
    }
    // ceiling fixtures (dead tubes), skirting ducts in big plans
    if (!raw) { const rg = new RNG(b.seed + f * 31); for (const r of b.layout.rooms) { if (r.f !== f || r.kind === 'stairs' || r.kind === 'bedroom') continue; for (let zz = r.z + 1; zz < r.z + r.d; zz += 3) for (let xx = r.x + 1; xx < r.x + r.w; xx += 4) { if (hole(xx, zz, f + 1) || rg.chance(.15)) continue; const px = X0 + xx + .5, pz = Z0 + zz + .5, hang = rg.chance(.07) ? .35 : 0; g.frame(hang ? [.94, .34, 0, -.34, .94, 0, 0, 0, 1, px, cy - .2, pz] : [1, 0, 0, 0, 1, 0, 0, 0, 1, px, cy, pz]); g.mat(L.plain, 0xa9a9a2, 90); g.bbox(-.62, -.07, -.15, .62, 0, .15, .012); g.mat(L.plain, 0xd6d8d2, 70); g.tube(-.56, -.085, -.06, .56, -.085, -.06, .016, .016, 6); g.tube(-.56, -.085, .06, .56, -.085, .06, .016, .016, 6); } } g.frame(null); }
    // litter so floors are not sterile
    { const rg = new RNG(b.seed * 3 + f), n = Math.min(160, W * D / 5 | 0); for (let i = 0; i < n; i++) { const x = rg.range(.3, W - .3), z = rg.range(.3, D - .3), cx = x | 0, cz = z | 0, nd = node(cx, cz); if (w.ramp[nd] || hole(cx, cz, f)) continue; const s = rg.range(.035, .1), a = rg.range(0, 6.28), ca = Math.cos(a), sa = Math.sin(a), lx = x - cx, lz = z - cz; if (lx < .25 || lx > .75 || lz < .25 || lz > .75) continue; const paper = rg.chance(.6); g.mat(paper ? L.plain : L.concrete, paper ? 0xb7b4a6 : 0x8a8478, 120); const px = X0 + x, pz = Z0 + z, h = y + .006 + rg.next() * .004, k = paper ? 1.4 : 1; const P = (u, v) => [px + (u * ca * k - v * sa) * s, h + (paper ? 0 : Math.max(0, .5 - Math.abs(u)) * .05), pz + (u * sa * k + v * ca) * s]; g.quad(...P(-1, 1), ...P(1, 1), ...P(1, -1), ...P(-1, -1)); } }
    const lift = { register: .92, television: .52 }; for (const p of b.layout.props) if (p.f === f && lift[p.model]) { const h = lift[p.model], it = this._place(o, p, p.rot, y, 1, hash32(b.seed, p.x * 97 + p.z, f), X0, Z0); if (!it) continue; this.props.remove(it); const c = Geo.yaw(it.x, y, it.z, Math.atan2(DX[p.rot], DZ[p.rot])); g.frame(c); g.mat(L.planks, 0xa08a70, 110); g.bbox(-.46, .06, -.3, .46, h - .04, .28, .012); g.mat(L.plain, 0x2d2925, 90); g.box(-.43, 0, -.27, .43, .06, .24); g.mat(L.planks, 0xc0a886, 80); g.bbox(-.49, h - .04, -.33, .49, h, .33, .01); g.frame(null); }
    const m = new THREE.Mesh(g.build(), this.mat); m.receiveShadow = true; m.castShadow = true; o.g.add(m);
    const items = []; for (const p of b.layout.props) if (p.f === f) { const s = this.sky.at(node(p.x, p.z)), q = p.rot, h = hash32(b.seed, p.x * 97 + p.z, f); const it = this._place(o, p, q, y, s, h, X0, Z0); if (it) { items.push(it); if (lift[p.model]) { it.mt[13] += lift[p.model]; it.by += lift[p.model]; } const sz = it.m.size, stk = { crate_wood: 3, box_cardboard: 3, crate_plastic: 4, crate_military: 2 }[p.model]; if (stk && sz) { const n = 1 + (h >>> 7) % stk; for (let i = 1; i < n; i++) items.push(this.props.add(p.model, it.x + ((h >> i & 7) - 3.5) * .012, y + sz[1] * i, it.z + ((h >> i + 3 & 7) - 3.5) * .012, Math.atan2(DX[q], DZ[q]) + ((h >> i * 2 & 7) - 3.5) * .08, 1, s)); } } }
    return { mesh: m, items };
  }
  _place(o, p, q, y, sky, h, X0, Z0) {
    const m = this.props._model(p.model); if (!m) return null; const yaw = Math.atan2(DX[q], DZ[q]), size = m.size || [1, 1, 1]; // back against the wall behind it
    const depth = size[2] ?? size.z ?? .6, off = Math.max(-.6, Math.min(.38, .5 - T2 - .03 - depth / 2)), wall = p.model !== 'chair' || (h & 3), jit = wall ? 0 : ((h >> 4 & 63) / 63 - .5) * 2.4;
    const rot = yaw + jit + ((h >> 10 & 15) / 15 - .5) * .1, x = X0 + p.x + .5 - DX[q] * off, z = Z0 + p.z + .5 - DZ[q] * off, [ax, az] = this._inside(o.b, p, m, rot, x - X0 - p.x, z - Z0 - p.z); return this.props.add(p.model, x + ax, y, z + az, rot, 1, sky);
  }
  /** models can be wider than their cell: shift one so its footprint stays on this side of the walls around the cell */
  _inside(b, p, m, rot, cx, cz) {
    const g = m.lods[0].geo; if (!g.boundingBox) g.computeBoundingBox(); const { min, max } = g.boundingBox, s = Math.sin(rot), c = Math.cos(rot); let x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (const x of [min.x, max.x]) for (const z of [min.z, max.z]) { const X = cx + x * c + z * s, Z = cz - x * s + z * c; x0 = Math.min(x0, X); x1 = Math.max(x1, X); z0 = Math.min(z0, Z); z1 = Math.max(z1, Z); }
    const n = this.w.bnode(b, p.f, p.x, p.z), wall = q => { const k = this.w.edge(n, q); return k === EDGE.WALL || isWin(k); }, T = T2 + .012, fit = (lo, hi, a, z) => { const l = a ? Math.max(0, T - lo) : 0, r = z ? Math.max(0, hi - 1 + T) : 0; return l && r ? (l - r) / 2 : l - r; }, side = (dx, dz) => wall([0, 1, 2, 3].find(q => DX[q] === dx && DZ[q] === dz));
    return [fit(x0, x1, side(-1, 0), side(1, 0)), fit(z0, z1, side(0, -1), side(0, 1))];
  }
  // things on walls: radiators under windows, kitchen cupboards, pictures, pipes, notice boards
  _dress(g, o, f, y, X0, Z0, rooms, E, R, at, raw) {
    const { b } = o, W = b.w, D = b.d, rg = new RNG(b.seed ^ (f * 7717 + 5)); if (b.type === 'barn') return;
    for (let z = 0; z < D; z++) for (let x = 0; x < W; x++) for (let q = 0; q < 4; q++) {
      const k = E(x, z, q), nd = this.w.bnode(b, f, x, z); if (!(k === EDGE.WALL || isWin(k)) || this.w.ramp[nd] || this.w.flags[nd] & NF.HOLE) continue; const kind = rooms[z * W + x], u = rg.next(), v = rg.next(), nX = -DX[q], nZ = -DZ[q], sX = nZ, sZ = -nX;
      g.frame([sX, 0, sZ, 0, 1, 0, nX, 0, nZ, X0 + x + .5 + DX[q] * .5 - sX * .5, y, Z0 + z + .5 + DZ[q] * .5 - sZ * .5]); const T = T2;
      if (isWin(k)) { if (!raw && u < .4) { g.mat(L.plain, 0xb9b6aa, 120); for (let i = 0; i < 9; i++) g.bbox(.1 + i * .09, .14, T + .03, .165 + i * .09, .74, T + .12, .012); g.tube(.05, .12, T + .075, .95, .12, T + .075, .014, .014, 6, false); } else if (!raw && kind !== 'corridor' && u < .72) { const c = [0x8b8472, 0x6f6a5c, 0x9a9484, 0x7a6a58][(b.seed >>> 5) % 4], side = v < .5; g.mat(L.fabric, c, 110); for (const s of (v > .75 ? [0, 1] : [side ? 0 : 1])) for (let i = 0; i < 5; i++) { const x0 = s ? .76 + i * .05 : .0 + i * .05, dz = i % 2 ? .05 : .085; g.quad(x0, .3, T + dz, x0 + .05, .3, T + .135 - dz, x0 + .05, 2.42, T + .135 - dz, x0, 2.42, T + dz); g.quad(x0 + .05, .3, T + .134 - dz, x0, .3, T + dz - .001, x0, 2.42, T + dz - .001, x0 + .05, 2.42, T + .134 - dz); } g.mat(L.plain_metal, 0x7d7a72, 40); g.tube(0, 2.44, T + .07, 1, 2.44, T + .07, .011, .011, 6); } continue; }
      if (kind === 'kitchen' && u < .5) { g.mat(L.planks, 0xc6bfae, 120); g.bbox(.03, 1.45, T, .97, 2.12, T + .32, .01); g.mat(L.planks, 0xd6d0c0, 120); g.bbox(.05, 1.47, T + .315, .49, 2.1, T + .335, .006); g.bbox(.51, 1.47, T + .315, .95, 2.1, T + .335, .006); continue; }
      if ((kind === 'living' || kind === 'bedroom' || kind === 'lobby' || kind === 'meeting') && u < .2) { const w = .22 + v * .2, h = .2 + rg.next() * .25, t = (rg.next() - .5) * (rg.chance(.25) ? .5 : .04), m = g.m; g.frame(Geo.mul(m, [Math.cos(t), Math.sin(t), 0, -Math.sin(t), Math.cos(t), 0, 0, 0, 1, .5, 1.55, T])); g.mat(L.planks, 0x6c5642, 60); g.bbox(-w, -h, 0, w, h, .022, .008); g.mat(L.plain, [0x77806f, 0x8a7a62, 0x5f6d75, 0x94887a][(v * 4) | 0], 200); g.box(-w + .035, -h + .035, .022, w - .035, h - .035, .024, 31); g.frame(m); continue; }
      if ((kind === 'office' || kind === 'ward' || kind === 'corridor' || kind === 'icu') && u < .09) { g.mat(L.planks, 0xb39a77, 90); g.bbox(.06, 1.2, T, .94, 1.85, T + .02, .006); for (let i = 0; i < 6; i++) { const a = .12 + rg.next() * .6, h = 1.27 + rg.next() * .34; g.mat(L.plain, [0xcac6b8, 0xbdb59a, 0xa9b4b0][i % 3], 110); g.box(a, h, T + .02, a + .15, h + .2, T + .023 + i * .0006, 31); } continue; }
      if ((kind === 'storage' || kind === 'stairs' || kind === 'corridor' || kind === 'armory') && !raw && u < .10) { g.mat(L.plain, 0x7f7d74, 150); g.tube(.5, 0, T + .06, .5, CEIL, T + .06, .035, .035, 8, false); g.box(.42, 1.2, T, .58, 1.24, T + .1); continue; }
      if (kind === 'corridor' && u > .975) { g.mat(L.plain, 0x8f221b, 60); g.tube(.5, .75, T + .1, .5, 1.2, T + .1, .07, .07, 14); g.tube(.5, 1.2, T + .1, .5, 1.27, T + .1, .03, .02, 8); }
    }
    g.frame(null);
  }
  /** is there a wall perpendicular to q at the -1/+1 end of this cell's face (either side of the corner)? */
  _perp(E, x, z, q, dir, sX, sZ, at) {
    const d = dir * sX > 0 ? 1 : dir * sX < 0 ? 3 : dir * sZ > 0 ? 2 : 0, nx = x + DX[d], nz = z + DZ[d]; if (!at(nx, nz)) return true; if (solidish(E(x, z, d))) return true; if (!solidish(E(nx, nz, q))) return true; return false;
  }
  _unload(o, f) { const F = o.floors[f]; if (!F) return; o.g.remove(F.mesh); F.mesh.geometry.dispose(); for (const i of F.items) this.props.remove(i); o.floors[f] = null; o.loaded--; }
  _chunkIn(o, f0, f1) { for (let f = f0; f < f1; f++) if (!o.floors[f]) return false; return true; }
  /** storeys of a tall building worth having loaded: the camera's chunk, and the neighbouring chunk on the side the camera is nearer */
  _tallWant(o, cf) {
    const n = o.b.floors, c = Math.max(0, Math.min(n - 1, cf)), k = Math.floor(c / CHUNK), k2 = c % CHUNK < CHUNK / 2 ? k - 1 : k + 1, want = [];
    for (const kk of [k, k2]) for (let f = kk * CHUNK; f < kk * CHUNK + CHUNK; f++) if (f >= 0 && f < n) want.push(f);
    for (let f = 0; f < n; f++) if (o.floors[f] && Math.abs(Math.floor(f / CHUNK) - k) > 2) this._unload(o, f); // two chunks of slack, so stepping on a stair does not rebuild
    return want.sort((a, b) => Math.abs(a - cf) - Math.abs(b - cf));
  }
  update(cam, dt, time, budget = 1) {
    this.near = []; this.uRat.value = 1;
    for (const o of this.b) {
      const d = Math.max(0, o.box.distanceToPoint(cam)); o.d = d;
      if (!o.det && d < DET_MAX && (budget > 0 || d < 25)) { this._detail(o); budget--; }
      const det = !!o.det && d < DET_MAX + 15; o.far.visible = !det; for (const c of o.g.children) { c.matrixAutoUpdate = false; if (c !== o.far && c !== o.sh) c.layers.set(DETAIL); if (c !== o.far && c !== o.sh) c.visible = det && c.userData.any !== false; } if (o.det) o.det.castShadow = d < 48;
      if (d < INT_MAX) this.near.push(o); else if (o.loaded > 0 && d > INT_MAX + 12) { o.floors.forEach((_, f) => this._unload(o, f)); o.open = false; }
      if (o.darks) for (const m of o.darks) m.visible = det && !o.open && !this._chunkIn(o, m.userData.f0, m.userData.f1);
      // agitation: the whole facade trembles, panes rattle on their own
      if (o.agitT > time) { const k = o.agit * Math.min(1, (o.agitT - time) * 2), a = k * k * .02; o.g.position.set(Math.sin(time * 73) * a + Math.sin(time * 41) * a * .6, Math.sin(time * 97) * a * .35, Math.sin(time * 67 + 1) * a + Math.sin(time * 37) * a * .6); o.g.updateMatrix(); if (o.glass) this._rattle(o, k); } else if (o.agit) { o.agit = 0; o.g.position.set(0, 0, 0); o.g.updateMatrix(); if (o.glass) this._rattle(o, 0); }
    }
    this.near.sort((a, b) => a.d - b.d);
    for (const o of this.near) { if (!o.det) continue; const cf = Math.floor((cam.y - o.b.baseY) / FLOOR_H); let all = true;
      const tall = o.b.floors > TALL, order = tall ? this._tallWant(o, cf) : o.floors.map((_, f) => f).sort((a, b) => Math.abs(a - cf) - Math.abs(b - cf));
      for (const f of order) if (!o.floors[f]) { if (budget > 0) { o.floors[f] = this._interior(o, f); o.loaded++; budget--; } else all = false; } if (all && !tall) o.open = true;
    }
  }
  _rattle(o, k) { const a = o.glass.geometry.attributes.aRat; for (let i = 0; i < a.count; i++) a.array[i] = k * ((i * 7919 % 13) / 13 * .8 + .4); a.needsUpdate = true; }
  agitate(bi, level, until) { const o = this.b[bi]; if (o) { o.agit = level; o.agitT = until; } }
  edgeChanged(n, d) {
    const w = this.w; if (w.bOf[n] < 0) { n = w.neighbor(n, d); d = (d + 2) % 4; if (n < 0 || w.bOf[n] < 0) return; } const o = this.b[w.bOf[n]], b = o.b; if (!o.det) return; // built from the world when it comes near
    const x = w.cellX(n) - b.x, z = w.cellZ(n) - b.z; if (!(d === 0 ? z === 0 : d === 1 ? x === b.w - 1 : d === 2 ? z === b.d - 1 : x === 0)) return; // inner walls carry no leaves or panes
    const s = d === 0 ? b.w - 1 - x : d === 1 ? b.d - 1 - z : d === 2 ? x : z, q = o.slots.get((w.floorOf(n) * 512 + s) * 4 + d), k = w.edge(n, d); if (q && (q.win ? !isDoor(k) : !isWin(k))) this._open(o, q); else if (isWin(k) || isDoor(k)) this.openings(o);
  }
}
