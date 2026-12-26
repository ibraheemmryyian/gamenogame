// Loads everything tools/build-*.mjs wrote to /assets. See docs/plans/2026-12-25-contracts.md for the shape.
// UVs are v-down (textures use flipY = false) and normal maps are baked to match, so geometry and textures go together.
import * as THREE from 'three';
import { HDRLoader } from 'three/addons/loaders/HDRLoader.js';

const ROOT = (import.meta.env?.BASE_URL ?? '/') + 'assets/';
const warned = new Set();
const warn = m => { if (!warned.has(m)) { warned.add(m); console.warn('[assets] ' + m); } };

// at most n fetches at once, in the order asked
function limiter(n) {
  let live = 0; const q = [];
  const next = () => { while (live < n && q.length) { live++; const [fn, ok, no] = q.shift(); fn().then(ok, no).finally(() => { live--; next(); }); } };
  return fn => new Promise((ok, no) => { q.push([fn, ok, no]); next(); });
}
async function get(url, as) {
  const r = await fetch(ROOT + url); if (!r.ok) throw new Error(`${r.status} ${url}`);
  // a dev server may answer a missing file with index.html
  if ((r.headers.get('content-type') || '').includes('text/html')) throw new Error('missing ' + url);
  return r[as]();
}

function readGeo(buf, g) {
  const geo = new THREE.BufferGeometry(), n16 = new Int16Array(buf, g.nrm, g.nv * 3), nrm = new Float32Array(g.nv * 3);
  for (let i = 0; i < nrm.length; i++) nrm[i] = n16[i] / 32767;
  geo.setAttribute('position', new THREE.BufferAttribute(new Float32Array(buf, g.pos, g.nv * 3), 3));
  geo.setAttribute('normal', new THREE.BufferAttribute(nrm, 3));
  geo.setAttribute('uv', new THREE.BufferAttribute(new Float32Array(buf, g.uv, g.nv * 2), 2));
  if (g.si !== undefined) {
    geo.setAttribute('skinIndex', new THREE.BufferAttribute(new Uint8Array(buf, g.si, g.nv * 4), 4));
    geo.setAttribute('skinWeight', new THREE.BufferAttribute(new Uint8Array(buf, g.sw, g.nv * 4), 4, true));
  }
  if (g.col !== undefined) geo.setAttribute('color', new THREE.BufferAttribute(new Uint8Array(buf, g.col, g.nv * 3), 3, true)); // baked occlusion
  geo.setIndex(new THREE.BufferAttribute(g.i32 ? new Uint32Array(buf, g.idx, g.ni) : new Uint16Array(buf, g.idx, g.ni), 1));
  for (const [start, count, mat] of g.groups || []) geo.addGroup(start, count, mat);
  geo.computeBoundingBox(); geo.computeBoundingSphere();
  return geo;
}

function makeFallback() {
  const c = new Uint8Array(4 * 4 * 4); for (let i = 0; i < 16; i++) c.set((i + (i >> 2)) & 1 ? [255, 0, 200, 255] : [20, 20, 20, 255], i * 4);
  const t = new THREE.DataTexture(c, 4, 4); t.colorSpace = THREE.SRGBColorSpace; t.wrapS = t.wrapT = THREE.RepeatWrapping; t.needsUpdate = true;
  const geometry = new THREE.BoxGeometry(.4, .4, .4); geometry.translate(0, .2, 0);
  return { tex: t, prop: { lods: [{ geometry, material: new THREE.MeshStandardMaterial({ map: t }), dist: 0 }], size: [.4, .4, .4], missing: true } };
}

export async function loadAssets(renderer, onProgress = () => {}) {
  const net = limiter(12), aniso = Math.min(8, renderer?.capabilities?.getMaxAnisotropy?.() ?? 1), fb = makeFallback();
  let done = 0, total = 0, label = 'manifest';
  const job = (name, p) => { total++; return p.finally(() => { done++; label = name; onProgress(done / total, label); }); };
  const manifest = async f => { try { return await get(f, 'json'); } catch (e) { warn(`${f}: ${e.message}. Run: npm run assets`); return {}; } };
  const [H, P] = await Promise.all([manifest('humans.json'), manifest('props.json')]);

  const texCache = new Map();
  const texture = (url, { srgb = false, repeat = false } = {}) => {
    const key = url + srgb + repeat; if (texCache.has(key)) return texCache.get(key);
    const t = new THREE.Texture(); t.flipY = false; t.name = url; t.anisotropy = aniso;
    if (srgb) t.colorSpace = THREE.SRGBColorSpace;
    if (repeat) t.wrapS = t.wrapT = THREE.RepeatWrapping;
    t.ready = job(url, net(async () => {
      const bmp = await createImageBitmap(await get(url, 'blob'), { premultiplyAlpha: 'none', colorSpaceConversion: 'none' });
      t.image = bmp; t.needsUpdate = true; renderer?.initTexture?.(t);
    })).catch(e => { warn(`texture ${url}: ${e.message}`); t.image = fb.tex.image; t.isDataTexture = true; t.needsUpdate = true; });
    texCache.set(key, t); return t;
  };
  const material = m => {
    const o = { name: m.name || '', roughness: m.rough ?? 1, metalness: m.metal ?? (m.arm ? 1 : 0), color: new THREE.Color(...(m.color || [1, 1, 1])), side: m.double ? THREE.DoubleSide : THREE.FrontSide };
    if (m.map) o.map = texture(m.map, { srgb: true, repeat: !!m.repeat });
    if (m.normal) o.normalMap = texture(m.normal, { repeat: !!m.repeat });
    if (m.arm) o.aoMap = o.roughnessMap = o.metalnessMap = texture(m.arm, { repeat: !!m.repeat });
    if (m.alphaTest) o.alphaTest = m.alphaTest;
    if (m.opacity) { o.transparent = true; o.opacity = m.opacity; o.depthWrite = false; }
    if (m.emissive) { o.emissive = new THREE.Color(...m.emissive); o.emissiveIntensity = m.emissiveIntensity ?? 1; }
    // leaves have no useful specular; the default 4 % turns them grey under an overcast sky
    const mat = m.foliage ? new THREE.MeshPhysicalMaterial({ ...o, specularIntensity: .15 }) : new THREE.MeshStandardMaterial(o); mat.envMapIntensity = m.env ?? 1;
    // hints for the renderer: foliage (wind, translucency), glass, tintable car paint
    mat.userData = { foliage: !!m.foliage, glass: !!m.glass, paint: !!m.paint, impostor: !!m.impostor };
    return mat;
  };

  // ---- props
  const mats = (P.materials || []).map(material), props = new Map();
  const loadProps = Object.entries(P.props || {}).map(([name, p]) => job(name, net(() => get(p.bin, 'arrayBuffer'))).then(buf => {
    const pick = l => l.mats.length === 1 ? mats[l.mats[0]] : l.mats.map(i => mats[i]);
    for (const l of p.lods) if (l.geo.col !== undefined) for (const i of l.mats) mats[i].vertexColors = true;
    props.set(name, { lods: p.lods.map(l => ({ geometry: readGeo(buf, l.geo), material: pick(l), dist: l.dist })), size: p.size, name, ...(p.extra || {}) });
  }).catch(e => warn(`prop ${name}: ${e.message}`)));

  // ---- tiling textures
  const tiles = new Map(), alias = P.texAlias || {};
  for (const [name, t] of Object.entries(P.tex || {})) tiles.set(name, { map: texture(t.map, { srgb: true, repeat: true }), normalMap: texture(t.normal, { repeat: true }), arm: texture(t.arm, { repeat: true }), metres: t.metres || 2 });

  // ---- sky
  const hdri = {};
  const loadHdri = Object.entries(P.hdri || {}).map(([name, url]) => job(name, net(() => get(url, 'arrayBuffer'))).then(buf => {
    const d = new HDRLoader().setDataType(THREE.HalfFloatType).parse(buf), t = new THREE.DataTexture(d.data, d.width, d.height, THREE.RGBAFormat, d.type);
    t.mapping = THREE.EquirectangularReflectionMapping; t.colorSpace = THREE.LinearSRGBColorSpace; t.minFilter = t.magFilter = THREE.LinearFilter; t.generateMipmaps = false; t.flipY = true; t.needsUpdate = true; hdri[name] = t;
  }).catch(e => warn(`hdri ${name}: ${e.message}`)));

  // ---- humans
  const humans = { variants: [], skeleton: H.skeleton || { bones: [] }, boneTex: null, bonesPerFrame: H.skeleton?.bones.length || 0, clips: H.clips || {}, hand: H.hand || null, head: H.head || null, handBone: H.hand?.bone ?? -1, headBone: H.head?.bone ?? -1 };
  const loadHumans = (H.variants || []).map((v, i) => job(v.id, net(() => get(v.bin, 'arrayBuffer'))).then(buf => {
    const m = material({ name: v.id, map: v.map, normal: v.normal, arm: v.arm, alphaTest: .42, double: true });
    humans.variants[i] = { id: v.id, sex: v.sex, kind: v.kind, tags: v.tags, height: v.height, scale: v.height / (H.skeleton.height || 1.75), material: m, lods: v.lods.map((l, k) => ({ geometry: readGeo(buf, l), material: m, dist: [0, 14, 40, 95][k] ?? 95 })) };
  }).catch(e => warn(`human ${v.id}: ${e.message}`)));
  if (H.boneTex) loadHumans.push(job('animation', net(() => get(H.boneTex.file, 'arrayBuffer'))).then(buf => {
    const t = new THREE.DataTexture(new Float32Array(buf), H.boneTex.w, H.boneTex.h, THREE.RGBAFormat, THREE.FloatType); t.minFilter = t.magFilter = THREE.NearestFilter; t.generateMipmaps = false; t.flipY = false; t.needsUpdate = true; humans.boneTex = t;
  }).catch(e => warn(`animation: ${e.message}`)));

  await Promise.all([...loadProps, ...loadHdri, ...loadHumans]);
  await Promise.all([...texCache.values()].map(t => t.ready)); // materials above may have added more
  humans.variants = humans.variants.filter(Boolean);
  // a clip that is missing plays the nearest thing that exists instead of crashing
  humans.clips = new Proxy(humans.clips, { get(o, k) { if (typeof k !== 'string' || k in o) return o[k]; if (!/^[zs]_/.test(k)) return undefined; warn('no clip ' + k); return o[k[0] + '_idle'] || Object.values(o)[0]; } });
  onProgress(1, 'ready');
  return {
    prop(name) { const p = props.get(name); if (p) return p; warn('no prop ' + name); return fb.prop; },
    hasProp: name => props.has(name), propNames: () => [...props.keys()],
    tex(name) { const t = tiles.get(name) || tiles.get(alias[name]); if (t) return t; warn('no texture ' + name); return { map: fb.tex, normalMap: null, arm: null, metres: 2 }; },
    hdri, humans,
  };
}
