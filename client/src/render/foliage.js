// Trees with baked impostors and wind, undergrowth, rocks, and a GPU-placed ring of grass around the camera.
import * as THREE from 'three';
import { HALF, N, TN, TGRID, WATER_Y } from '../../../shared/constants.js';
import { hash32, RNG } from '../../../shared/rng.js';
import { PropField } from './props.js';
import { patch, U, clamp, CLEAR_PARS, CLEAR_FRAG } from './core.js';
import { KERB } from './ground.js';

const WIND = `{ vec3 io = instanceMatrix[3].xyz; float ph = io.x*0.13 + io.z*0.17, hh = max(position.y, 0.0), g = 0.6 + 0.4*sin(uTime*0.37 + io.x*0.02); float sw = uWind.z * g * hh * hh * 0.00085;
  transformed.x += sw * (sin(uTime*1.1 + ph) + 0.35*sin(uTime*2.7 + ph*2.0)); transformed.z += sw * (cos(uTime*0.9 + ph*1.3) + 0.3*sin(uTime*3.1 + ph)); LEAF }`;
const LEAF = 'transformed += 0.035 * uWind.z * g * vec3(sin(uTime*5.3 + position.x*4.0 + position.y*2.0 + ph), sin(uTime*4.1 + position.z*5.0), cos(uTime*4.7 + position.y*3.0 + ph));';
const VIEWS = 8, GRASS = 34000;

export class Foliage {
  constructor(R) {
    this.R = R; const w = R.world, q = R.q; this.falling = []; this.hits = new Map();
    const T = this.trees = new PropField(R.assets, { key: 'tree', shadowDist: 55, max: 620 * q.trees, lodScale: q.lodScale, wet: false, patchOpts: m => ({ key: m.userData?.foliage ? 'treeL' : 'treeB', cutout: true, vertexPos: WIND.replace('LEAF', m.userData?.foliage ? LEAF : ''), fragColor: 'diffuseColor.rgb *= 0.82 + 0.3 * fract(sin(dot(floor(vTr), vec2(12.9898,78.233))) * 43758.5453);', vertexPars: 'varying vec2 vTr;', vertexSetup: 'vTr = instanceMatrix[3].xz;', fragPars: CLEAR_PARS + 'varying vec2 vTr; vec3 hushTrans(vec3 n){ vec3 s = (viewMatrix * vec4(uSunDir, 0.0)).xyz; return uFogSun * 2.0 * (0.4 + 0.6 * max(0.0, dot(normalize(vViewPosition), -s))); }', fragRough: CLEAR_FRAG + (m.userData?.foliage ? 'roughnessFactor = max(roughnessFactor, 0.62); diffuseColor.rgb = mix(vec3(dot(diffuseColor.rgb, vec3(0.3,0.6,0.1))), diffuseColor.rgb, 0.78) * 1.45;' : ''), fragLight: m.userData?.foliage ? 'reflectedLight.directDiffuse += diffuseColor.rgb * hushTrans(normal) * 0.5; reflectedLight.indirectDiffuse *= 1.2;' : '' }) }); R.scene.add(T.group);
    const kinds = ['pine', 'fir', 'broadleaf', 'dead']; this.kinds = kinds; this.items = new Array(w.trees.length);
    this.names = {}; for (const k of kinds) { const vs = ['', '1', '2', '3', '4'].map(s => 'tree_' + k + s).filter(n => (R.assets?.hasProp ? R.assets.hasProp(n) : false) && T.has(n)); this.names[k] = vs.length ? vs : null; }
    const any = Object.values(this.names).find(Boolean); for (const k of kinds) this.names[k] ||= any || null;
    if (any) { for (const n of new Set(kinds.flatMap(k => this.names[k]))) this._impostor(T.models.get(n), n); for (const t of w.trees) if (!t.felled) this.items[t.id] = this._add(t); } else console.warn('[render] no tree models yet');
    this._under(R); this._grass(R);
  }
  setQuality(q) { this.trees.max = 620 * q.trees; this.under.max = 85 * q.trees; this.trees.lodScale = this.under.lodScale = q.lodScale; this.grass.geometry.instanceCount = Math.floor(GRASS * q.grass); }
  _add(t) { const ns = this.names[t.kind], n = ns[hash32(t.id, 5) % ns.length]; return this.trees.add(n, t.x, t.y + this.R.ground.offset(t.x, t.z) - .06, t.z, t.rot, t.s, 1); }
  _impostor(m, name) {
    const p = this.R.assets.prop(name), g = p.lods[0].geometry; g.computeBoundingBox(); const bb = g.boundingBox, hw = Math.max(-bb.min.x, bb.max.x, -bb.min.z, bb.max.z) * 1.02, y0 = Math.min(0, bb.min.y), H = bb.max.y - y0, r = this.R.r, CW = 256, CH = 512;
    const mk = () => new THREE.WebGLRenderTarget(CW * VIEWS, CH, { generateMipmaps: true, minFilter: THREE.LinearMipmapLinearFilter, magFilter: THREE.LinearFilter, samples: 4 }); const A = mk(), Nn = mk(); (this.targets ||= []).push(A, Nn); A.texture.colorSpace = THREE.SRGBColorSpace; A.texture.anisotropy = Nn.texture.anisotropy = 4;
    const sc = new THREE.Scene(), cam = new THREE.OrthographicCamera(-hw, hw, H, 0, .1, hw * 4 + 10), src = Array.isArray(p.lods[0].material) ? p.lods[0].material : [p.lods[0].material];
    const mats = pass => { const a = src.map(s => { const m2 = new THREE.ShaderMaterial({ side: THREE.DoubleSide, uniforms: { map: { value: s.map }, col: { value: s.color }, at: { value: s.alphaTest || 0 }, hm: { value: s.map ? 1 : 0 } }, vertexShader: 'varying vec2 vUv; varying vec3 vN; void main(){ vUv = uv; vN = normal; gl_Position = projectionMatrix*modelViewMatrix*vec4(position,1.0); }', fragmentShader: `varying vec2 vUv; varying vec3 vN; uniform sampler2D map; uniform vec3 col; uniform float at, hm; void main(){ vec4 c = hm>0.5 ? texture2D(map, vUv) : vec4(1.0); if (c.a < at) discard; vec3 n = normalize(vN); ${pass ? 'gl_FragColor = vec4(n*0.5+0.5, 1.0);' : 'gl_FragColor = vec4(c.rgb*col, 1.0);'} }` }); return m2; }); return a.length > 1 ? a : a[0]; };
    const mesh = new THREE.Mesh(g, null); mesh.position.y = -y0; sc.add(mesh); const cc = new THREE.Color(); r.getClearColor(cc); const ca = r.getClearAlpha(), sm = r.shadowMap.enabled; r.shadowMap.enabled = false;
    for (const [rt, pass, bg] of [[A, 0, 0x1c2114], [Nn, 1, 0x8080ff]]) { mesh.material = mats(pass); r.setClearColor(bg, 0); r.setRenderTarget(rt); r.clear(); const ac = r.autoClear; r.autoClear = false; for (let v = 0; v < VIEWS; v++) { const a = v / VIEWS * Math.PI * 2; cam.position.set(Math.sin(a) * hw * 2, 0, Math.cos(a) * hw * 2); cam.lookAt(0, 0, 0); cam.updateMatrixWorld(); rt.viewport.set(v * CW, 0, CW, CH); rt.scissor.set(v * CW, 0, CW, CH); rt.scissorTest = true; r.setRenderTarget(rt); r.render(sc, cam); } r.autoClear = ac; }
    r.setRenderTarget(null); r.setClearColor(cc, ca); r.shadowMap.enabled = sm;
    const mat = new THREE.MeshStandardMaterial({ map: A.texture, alphaTest: .38, roughness: .95, metalness: 0, side: THREE.DoubleSide }); mat.alphaToCoverage = true;
    patch(mat, { sky: 'attr', key: 'impostor', uniforms: { uIN: { value: Nn.texture } }, vertexPars: 'varying vec2 vRot; varying vec2 vTr;', vertexSetup: 'vTr = instanceMatrix[3].xz;',
      vertexNormal: `vec3 io = instanceMatrix[3].xyz, lc = (cameraPosition - io) * mat3(instanceMatrix); lc.y = 0.0; lc = normalize(lc); float an = atan(lc.x, lc.z), vw = floor(an / 6.2831853 * ${VIEWS}.0 + 0.5); vRot = normalize(vec2(instanceMatrix[0].x, instanceMatrix[2].x)); objectNormal = lc;`,
      vertexPos: `transformed = vec3(lc.z, 0.0, -lc.x) * position.x + vec3(0.0, position.y, 0.0); vMapUv = vec2((mod(vw, ${VIEWS}.0) + uv.x) / ${VIEWS}.0, uv.y);`,
      fragPars: 'varying vec2 vRot; varying vec2 vTr; uniform sampler2D uIN;', fragColor: 'diffuseColor.rgb *= 0.82 + 0.3 * fract(sin(dot(floor(vTr), vec2(12.9898,78.233))) * 43758.5453);',
      fragNormal: '{ vec3 q = texture2D(uIN, vMapUv).xyz * 2.0 - 1.0; vec3 wn = vec3(q.x*vRot.x + q.z*vRot.y, q.y, -q.x*vRot.y + q.z*vRot.x); normal = normalize(mat3(viewMatrix) * normalize(wn + vec3(0.0,0.25,0.0))); }', fragLight: 'reflectedLight.indirectDiffuse *= mix(0.55, 1.0, vMapUv.y);' });
    const q = new THREE.PlaneGeometry(hw * 2, H); q.translate(0, H / 2 + y0, 0); const far = Math.max(42, (m.lods.at(-1).dist || 0) * 1.0); m.lods = m.lods.filter(l => l.dist < 70); m.lods.push({ geo: q, mat, dist: Math.max(75, m.lods.at(-1).dist + 20), mesh: null, n: 0 });
  }
  _under(R) {
    const w = R.world, f = this.under = new PropField(R.assets, { key: 'under', shadowDist: 16, max: 85 * R.q.trees, minPx: .004, lodScale: R.q.lodScale, wet: false, patchOpts: m => ({ key: 'under' + (m.userData?.foliage ? 'F' : ''), cutout: true, vertexPos: m.userData?.foliage ? '{ float hh = max(position.y,0.0); vec3 io = instanceMatrix[3].xyz; transformed.x += hh*0.05*uWind.z*sin(uTime*2.1 + io.x + position.y*2.0); transformed.z += hh*0.04*uWind.z*cos(uTime*1.7 + io.z); }' : '', fragPars: CLEAR_PARS, fragRough: CLEAR_FRAG + 'roughnessFactor = max(roughnessFactor, 0.6);' + (m.userData?.foliage ? 'diffuseColor.rgb = mix(vec3(dot(diffuseColor.rgb, vec3(0.3,0.6,0.1))) * vec3(1.02,1.0,0.86), diffuseColor.rgb, 0.52) * 0.82;' : '') }) }); R.scene.add(f.group);
    const c2 = R.ground.c2, at = (x, z, ch) => c2[(Math.floor(z) * N + Math.floor(x)) * 4 + ch]; const S = 3.6;
    for (let j = 1; j < N / S - 1; j++) for (let i = 1; i < N / S - 1; i++) {
      const h = hash32(i, j, 909), x = i * S + (h & 255) / 255 * S, z = j * S + (h >>> 8 & 255) / 255 * S, r = (h >>> 16 & 1023) / 1023; if (at(x, z, 3) < 100) continue; const y = w.cellHeight(x, z); if (y < WATER_Y + .3) continue;
      const fo = at(x, z, 0) / 255, s = .8 + (h >>> 26) / 63 * .7, rot = (h & 63) / 10, X = x - HALF, Z = z - HALF; const p = fo > .3 ? [['fern', .36], ['bush', .43], ['bush2', .49], ['stump', .494], ['weed', .56]] : [['bush', .035], ['bush2', .07], ['weed', .16], ['grass_tall', .24]]; for (const [n, k] of p) if (r < k) { f.add(n, X, y + R.ground.offset(X, Z) - .03, Z, rot, n === 'stump' ? .6 + s * .2 : n === 'grass_tall' || n === 'weed' ? s * 1.5 : s, 1); break; }
    }
    // weeds breaking through kerb lines and wall bases in town
    const C = w.city, P = C.block + C.street; for (let bx = 0; bx < C.n; bx++) for (let bz = 0; bz < C.n; bz++) for (let k = 0; k < 46; k++) { const h = hash32(bx * 100 + bz, k, 31), t = (h & 1023) / 1023 * C.block, sd = h >>> 10 & 3, o = .1 + (h >>> 12 & 15) / 60, x = C.x0 + C.street + bx * P + (sd === 0 ? t : sd === 1 ? C.block - o : sd === 2 ? t : o), z = C.z0 + C.street + bz * P + (sd === 0 ? o : sd === 1 ? t : sd === 2 ? C.block - o : t); f.add(h >>> 20 & 1 ? 'weed' : 'grass_tall', x - HALF, w.cellHeight(x, z) + KERB - .02, z - HALF, (h & 63) / 10, .7 + (h >>> 22 & 31) / 40, 1); }
    for (const n of ['rock', 'rock2', 'rock3']) if (R.assets?.hasProp?.(n)) for (const l of R.assets.prop(n).lods) for (const m of [].concat(l.material)) m.userData.rock = true;
    for (const r of w.rocks) this._rock(R, r);
  }
  /** a boulder lies in the slope: its base leans with the ground, up to about 32 degrees, and is sunk until no side of it hangs free */
  _rock(R, r) {
    const w = R.world, names = ['rock2', 'rock3', 'rock'], n = names[hash32(r.x * 8 | 0, r.z * 8 | 0) % 3], name = R.outdoor.has(n) ? n : 'rock2', m = R.outdoor._model(name); if (!m) return; const s = r.s * .85, g = m.lods[0].geo; if (!g.boundingBox) g.computeBoundingBox(); const b = g.boundingBox, c = Math.cos(r.rot), k = Math.sin(r.rot);
    const at = (u, v) => { const x = u * c + v * k, z = -u * k + v * c; return [x, w.heightAt(r.x + x, r.z + z) - w.heightAt(r.x, r.z), z]; }, X = at(b.max.x * s, 0), X0 = at(b.min.x * s, 0), Z = at(0, b.max.z * s), Z0 = at(0, b.min.z * s);
    const ax = new THREE.Vector3(X[0] - X0[0], X[1] - X0[1], X[2] - X0[2]), up = new THREE.Vector3(Z[0] - Z0[0], Z[1] - Z0[1], Z[2] - Z0[2]).cross(ax).normalize(), steep = Math.hypot(up.x, up.z), lim = Math.min(steep, .53); if (steep > lim) { const k = lim / steep; up.set(up.x * k, Math.sqrt(1 - lim * lim), up.z * k); } ax.set(c, 0, -k).addScaledVector(up, -(c * up.x - k * up.z)).normalize(); const fz = ax.clone().cross(up).normalize();
    let gap = 0; for (const u of [b.min.x, 0, b.max.x]) for (const v of [b.min.z, 0, b.max.z]) { const p = at(u * s * .8, v * s * .8), flat = -(up.x * p[0] + up.z * p[2]) / up.y; gap = Math.max(gap, flat - p[1]); }
    const M = new THREE.Matrix4().makeBasis(ax, up, fz).scale(new THREE.Vector3(s, s, s)), drop = (b.min.y * s) + (.16 + .2 * steep) * (b.max.y - b.min.y) * s + gap; M.setPosition(r.x - up.x * drop, w.heightAt(r.x, r.z) - up.y * drop, r.z - up.z * drop); R.outdoor.add(name, 0, 0, 0, 0, s, 1, null, M.elements);
  }
  _grass(R) {
    const n = GRASS; const S = this.gs = 52, w = R.world, r = new RNG(77);
    // tuft: 8 curved blades, 5 triangles each
    const p = [], nr = [], ix = [], k = []; for (let b = 0; b < 11; b++) { const a = r.range(0, 6.283), d = r.range(0, .24), bx = Math.cos(a) * d, bz = Math.sin(a) * d, f = r.range(0, 6.283), h = r.range(.45, 1), l = r.range(.12, .5) * h, wd = r.range(.009, .017), cx = Math.cos(f), cz = Math.sin(f), i0 = p.length / 3; for (let s = 0; s <= 2; s++) { const t = s / 2.6, W2 = wd * (1 - t * .75), ox = cx * l * t * t, oz = cz * l * t * t, y = h * t * (1 - .18 * t * l / h); for (const e of [-1, 1]) { p.push(bx + ox - cz * W2 * e, y, bz + oz + cx * W2 * e); nr.push(cx * .35 - cz * e * .5, .9, cz * .35 + cx * e * .5); k.push(t); } } p.push(bx + cx * l, h * .86, bz + cz * l); nr.push(cx * .3, .95, cz * .3); k.push(1); for (const q of [[0, 1, 2], [1, 3, 2], [2, 3, 4], [3, 5, 4], [4, 5, 6]]) ix.push(...q.map(v => v + i0)); }
    const g = new THREE.InstancedBufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(p, 3)); g.setAttribute('normal', new THREE.Float32BufferAttribute(nr, 3)); g.setAttribute('aK', new THREE.Float32BufferAttribute(k, 1)); g.setIndex(ix); const o = new Float32Array(n * 4); for (let i = 0; i < n; i++) { o[i * 4] = r.next() * S; o[i * 4 + 1] = r.next() * S; o[i * 4 + 2] = r.next() * 6.283; o[i * 4 + 3] = r.next(); } g.setAttribute('iO', new THREE.InstancedBufferAttribute(o, 4)); g.instanceCount = Math.floor(n * R.q.grass);
    const ht = new THREE.DataTexture(w.H, TN, TN, THREE.RedFormat, THREE.FloatType); ht.minFilter = ht.magFilter = THREE.NearestFilter; ht.needsUpdate = true; const C = w.city;
    const m = new THREE.MeshStandardMaterial({ roughness: .82, metalness: 0, side: THREE.DoubleSide }); this.uCam = { value: new THREE.Vector3() };
    patch(m, { key: 'grass', uniforms: { uHt: { value: ht }, uC1: { value: R.ground.ctl1 }, uC2: { value: R.ground.ctl2 }, uGC: this.uCam, uCity: { value: new THREE.Vector4(C.x0, C.z0, C.block + C.street, C.size) } },
      vertexPars: `attribute float aK; attribute vec4 iO; uniform highp sampler2D uHt; uniform sampler2D uC1, uC2; uniform vec3 uGC; uniform vec4 uCity; varying vec3 vG; varying float vK; vec3 gP; float gS; mat2 gR;
        float hAt(vec2 c){ vec2 g = clamp(c / ${TGRID}.0, 0.0, ${TN - 1}.0 - 0.001); ivec2 i = ivec2(g); vec2 f = g - vec2(i); float a = texelFetch(uHt, i, 0).r, b = texelFetch(uHt, i+ivec2(1,0), 0).r, c2 = texelFetch(uHt, i+ivec2(0,1), 0).r, d = texelFetch(uHt, i+ivec2(1,1), 0).r; return mix(mix(a,b,f.x), mix(c2,d,f.x), f.y); }`,
      vertexSetup: `{ vec2 c = mod(iO.xy - uGC.xz, ${S}.0) + uGC.xz - ${S / 2}.0; vec2 cp = c + 768.0; vec4 c2 = textureLod(uC2, cp/1536.0, 0.0), c1 = textureLod(uC1, cp/1536.0, 0.0); if (length(c1.ba) < 0.9) c1.r = 40.0; vec3 n1 = textureLod(uNoise, cp*0.021, 0.0).rgb, n2 = textureLod(uNoise, cp*0.0043, 0.0).rgb; float d = distance(c, uGC.xz);
        float forest = smoothstep(0.12, 0.6, c2.r + (n1.g-0.5)*0.5), road = min(abs(c1.r) - 5.6, abs(c1.g) - 3.0); float dens = c2.a * (1.0 - 0.70*forest) * smoothstep(0.0, 1.6, road + (n1.r-0.5)*1.5) * (0.62 + 0.6*smoothstep(0.3,0.62,n1.g)) * (1.0 - 0.8*c2.b);
        float y = hAt(cp), sl = abs(hAt(cp+vec2(1.5,0.0)) - y) + abs(hAt(cp+vec2(0.0,1.5)) - y); dens *= smoothstep(0.75, 0.4, sl) * smoothstep(0.4, 1.4, y); vec2 q = cp - uCity.xy, mm = mod(q, uCity.z); float blk = step(0.0,q.x)*step(0.0,q.y)*step(q.x,uCity.w)*step(q.y,uCity.w)*step(12.0,mm.x)*step(12.0,mm.y);
        float dry = smoothstep(0.4,0.62,n2.g*0.6+n1.g*0.4); gS = iO.w < dens ? (0.20 + 0.34*fract(iO.w*37.0) + 0.22*dry) * smoothstep(${S / 2}.0, ${S / 2 - 9}.0, d) : 0.0; gP = vec3(c.x, y + blk*0.12 - 0.02, c.y); float s = sin(iO.z), co = cos(iO.z); gR = mat2(co,-s,s,co); vK = aK;
        vG = mix(vec3(0.115,0.135,0.052), vec3(0.290,0.245,0.130), clamp(dry*0.85 + (fract(iO.w*91.0)-0.5)*0.5, 0.0, 1.0)) * (0.7 + 0.6*fract(iO.w*53.0)); }`,
      vertexNormal: 'objectNormal.xz = gR * objectNormal.xz;',
      vertexPos: `{ vec3 v = position; v.xz = gR * v.xz; float gu = textureLod(uNoise, gP.xz*0.013 - uTime*0.035*uWind.xy, 0.0).g; v.xz += uWind.xy * uWind.z * aK*aK * (gu*0.55 + 0.05*sin(uTime*4.0 + gP.x*3.0)); transformed = gP + v*vec3(gS*1.25, gS, gS*1.25); }`,
      fragPars: 'varying vec3 vG; varying float vK;', fragColor: 'diffuseColor.rgb = vG * mix(0.42, 1.25, vK);', fragNormal: 'normal = normalize(mix(normal, normalize(mat3(viewMatrix)*vec3(0.0,1.0,0.0)), 0.55));', fragLight: 'reflectedLight.indirectDiffuse *= mix(0.45, 1.0, vK); reflectedLight.indirectSpecular *= vK * 0.6;' });
    const mesh = this.grass = new THREE.Mesh(g, m); mesh.frustumCulled = false; mesh.receiveShadow = true; mesh.renderOrder = 1; R.scene.add(mesh);
  }
  /** a blow lands: the trunk shivers and chips fly */
  hit(id) { const t = this.R.world.trees[id], it = this.items[id]; if (!t || !it) return; const h = this.hits.get(id); this.hits.set(id, { it, base: h ? h.base : it.mt.slice(), t: 0, a: (hash32(id, this.hn = (this.hn || 0) + 1) & 255) / 40 }); this.R.fx.chop(t.x, it.y + 1.05, t.z, .2 * t.s); }
  fell(id, dir) {
    const t = this.R.world.trees[id], it = this.items[id]; if (!t || !it) return; const sh = this.hits.get(id); if (sh) { it.mt.set(sh.base); this.hits.delete(id); } this.items[id] = null; const d = Array.isArray(dir) ? dir : typeof dir === 'number' ? [Math.sin(dir), Math.cos(dir)] : dir ? [dir.x ?? dir.dx ?? 1, dir.z ?? dir.dz ?? 0] : [1, 0]; const l = Math.hypot(d[0], d[1]) || 1;
    this.under.add('stump', t.x, it.y - .05, t.z, t.rot, .42 * t.s, 1); this.falling.push({ it, t: 0, a: 0, v: .12, base: it.mt.slice(), dx: d[0] / l, dz: d[1] / l, y: it.y }); it.r *= 1.6;
  }
  update(dt, cam, frustum, tan) {
    const p = cam.position; if (this.uCam) this.uCam.value.copy(p); this.grassOn = true;
    for (let i = this.falling.length - 1; i >= 0; i--) { const f = this.falling[i]; f.t += dt; if (f.a < 1.52) { f.v += dt * (.25 + Math.sin(f.a) * 2.6); f.a = Math.min(1.52, f.a + f.v * dt); if (f.a >= 1.52) this.R.fx.impactDust?.(f.it.x + f.dx * 6, f.y, f.it.z + f.dz * 6, 3); }
      const M = this._m ||= new THREE.Matrix4(), B = this._b ||= new THREE.Matrix4(), ax = this._a ||= new THREE.Vector3(); const sink = clamp((f.t - 30) / 6, 0, 1); if (sink >= 1) { this.trees.remove(f.it); this.falling.splice(i, 1); continue; } ax.set(f.dz, 0, -f.dx); B.fromArray(f.base); B.elements[12] = B.elements[13] = B.elements[14] = 0; M.makeRotationAxis(ax, f.a).multiply(B); f.it.mt.set(M.elements); f.it.mt[12] = f.it.x; f.it.mt[13] = f.y + .25 * Math.min(1, f.a) - sink * 1.5; f.it.mt[14] = f.it.z; }
    for (const [id, h] of this.hits) { h.t += dt; const k = h.t / .7; if (k >= 1) { h.it.mt.set(h.base); this.hits.delete(id); continue; } const a = Math.sin(h.t * 34) * .010 * (1 - k) * (1 - k), M = this._m ||= new THREE.Matrix4(), B = this._b ||= new THREE.Matrix4(), ax = this._a ||= new THREE.Vector3(); B.fromArray(h.base); B.elements[12] = B.elements[13] = B.elements[14] = 0; M.makeRotationAxis(ax.set(Math.cos(h.a), 0, Math.sin(h.a)), a).multiply(B); h.it.mt.set(M.elements); for (let i = 12; i < 15; i++) h.it.mt[i] = h.base[i]; }
    this.trees.cull(p, frustum, tan); this.under.cull(p, frustum, tan);
  }
}
