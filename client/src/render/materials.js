// One material for nearly all static architecture: texture arrays indexed per vertex.
import * as THREE from 'three';
import { N, HALF } from '../../../shared/constants.js';
import { patch, fsMat, fsPass, U } from './core.js';

// layer name -> [texture names to try, metres per tile, fallback colour, fallback roughness, metalness]
export const LAYERS = [
  ['asphalt', ['asphalt'], 4, 0x3c3d3e, .9], ['asphalt_cracked', ['asphalt_cracked', 'asphalt'], 4.5, 0x424140, .92], ['pavement', ['pavement', 'concrete_floor'], 3, 0x8f8d87, .85],
  ['forest', ['forest', 'forest_floor'], 3, 0x4a3b28, .95], ['forest_floor', ['forest_floor', 'forest'], 3.4, 0x3d3423, .95], ['grass', ['grass'], 2.6, 0x515a34, .95], ['grass_dry', ['grass_dry', 'grass'], 3.2, 0x766c4a, .95],
  ['mud', ['mud'], 3, 0x4b3f33, .75], ['gravel', ['gravel'], 3, 0x66605a, .9], ['rock', ['rock'], 5, 0x5c5b58, .85],
  ['brick', ['brick'], 2, 0x96604f, .88], ['brick_old', ['brick_old', 'brick'], 2.4, 0x8a6756, .9], ['brick_painted', ['brick_painted', 'brick'], 2.2, 0xb5afa3, .8],
  ['concrete', ['concrete', 'concrete_dirty'], 3, 0xb3b1aa, .85], ['concrete_dirty', ['concrete_dirty', 'concrete'], 3.2, 0x9d9a92, .9], ['plaster', ['plaster_old', 'plaster_grey', 'plaster'], 3, 0xc6c2b7, .85],
  ['plaster_old', ['plaster_grey', 'plaster_old', 'plaster'], 2.8, 0xb9b0a0, .9], ['plaster_grey', ['plaster_grey', 'plaster'], 2.6, 0xb0afaa, .88], ['siding', ['siding', 'planks'], 2.2, 0xbdb9ae, .8],
  ['wood_floor', ['wood_floor', 'planks'], 2.4, 0x6a4c32, .65], ['tiles', ['tiles'], 2, 0xb4b6b0, .45], ['concrete_floor', ['concrete_floor', 'concrete'], 3, 0x92908a, .8],
  ['roof_tiles', ['roof_tiles'], 2.2, 0x5d5e60, .85], ['corrugated', ['corrugated'], 2.4, 0x969490, .55, .6], ['rust', ['rust'], 1.8, 0x6b4028, .8, .4], ['metal', [], 1.6, 0x8b8d8e, .52, .55],
  ['bark', ['bark'], 1.4, 0x6b5a49, .95], ['bark_pine', ['bark_pine', 'bark'], 1.4, 0x7a6a59, .95], ['planks', ['planks'], 2, 0x978b7a, .85], ['carpet', ['carpet'], 2, 0x55504a, .98], ['fabric', ['fabric'], .8, 0x6c675e, .95],
  ['plain', [], 1, 0xb8b8b8, .6], ['plain_metal', [], 1, 0x9a9a9a, .42, .85],
];
export const L = Object.fromEntries(LAYERS.map((l, i) => [l[0], i]));
const NL = LAYERS.length;
const DESAT = { siding: .75, tiles: .85, mud: .6, grass: .3, grass_dry: .2, metal: .8, concrete: .4, concrete_dirty: .4, forest: .15, brick: .15, brick_old: .2, brick_painted: .3, gravel: .5, corrugated: .3 };

/** albedo.rgb + roughness, normal.xy + ao + metal. Copied on the GPU so any source format works. */
export function buildArrays(renderer, assets, size) {
  const mk = srgb => {
    const rt = new THREE.WebGLArrayRenderTarget(size, size, NL, { depthBuffer: false, generateMipmaps: true, minFilter: THREE.LinearMipmapLinearFilter, magFilter: THREE.LinearFilter });
    rt.texture.wrapS = rt.texture.wrapT = THREE.RepeatWrapping; rt.texture.anisotropy = 8; rt.texture.colorSpace = srgb ? THREE.SRGBColorSpace : THREE.NoColorSpace; rt.texture.generateMipmaps = false; return rt;
  };
  const alb = mk(true), nrm = mk(false);
  const un = { a: { value: null }, n: { value: null }, r: { value: null }, has: { value: new THREE.Vector3() }, col: { value: new THREE.Color() }, rm: { value: new THREE.Vector2() }, ds: { value: 0 }, uNoise: U.uNoise };
  const pars = 'varying vec2 vUv; uniform sampler2D a, n, r, uNoise; uniform vec3 has; uniform vec3 col; uniform vec2 rm; uniform float ds;';
  const ma = fsMat(`${pars} void main(){ vec3 K = vec3(0.3,0.6,0.1), mean = textureLod(a, vec2(0.5), 12.0).rgb, tx = texture2D(a,vUv).rgb; mean = mix(mean, vec3(dot(mean,K)), ds); tx = mix(tx, vec3(dot(tx,K)), ds); vec3 c = has.x>0.5 ? min(tx * mix(vec3(1.0), clamp(col / max(mean, vec3(0.004)), 0.2, 6.0), 0.9), vec3(0.92)) : col*(0.8+0.4*texture2D(uNoise,vUv*2.0).r); float ro = has.z>0.5 ? texture2D(r,vUv).g : rm.x*(0.9+0.2*texture2D(uNoise,vUv).g); gl_FragColor = vec4(c, ro); }`, un);
  const mn = fsMat(`${pars} void main(){ vec3 q = has.y>0.5 ? texture2D(n,vUv).rgb : vec3(0.5,0.5,1.0); vec3 o = has.z>0.5 ? texture2D(r,vUv).rgb : vec3(1.0,0.0,rm.y); gl_FragColor = vec4(q.xy, o.r, o.b); }`, un);
  const missing = [];
  LAYERS.forEach(([name, tries, , col, rough, metal = 0], i) => {
    let t = null; for (const q of tries) { try { t = assets?.tex?.(q); } catch (e) { t = null; } if (t && t.map && (t.normalMap || t.arm)) break; t = null; }
    if (!t?.map && tries.length) missing.push(name);
    un.a.value = t?.map || null; un.n.value = t?.normalMap || null; un.r.value = t?.arm || null;
    un.has.value.set(t?.map ? 1 : 0, t?.normalMap ? 1 : 0, t?.arm ? 1 : 0); un.col.value.set(col); un.rm.value.set(rough, metal); un.ds.value = DESAT[name] || 0;
    if (i === NL - 1) alb.texture.generateMipmaps = nrm.texture.generateMipmaps = true; // mips once, after the last layer
    fsPass(renderer, ma, alb, i); fsPass(renderer, mn, nrm, i);
  });
  if (missing.length) console.warn('[render] textures missing, using flat fallback: ' + missing.join(', '));
  ma.dispose(); mn.dispose();
  return { alb: alb.texture, nrm: nrm.texture, dispose() { alb.dispose(); nrm.dispose(); } };
}

export const ARRAY_GLSL = /* glsl */`
uniform highp sampler2DArray uAlb; uniform highp sampler2DArray uNrm; uniform float uScale[${NL}];
mat3 hushTBN(vec3 N, vec2 uv){
  vec3 dp1 = dFdx(-vViewPosition), dp2 = dFdy(-vViewPosition); vec2 d1 = dFdx(uv), d2 = dFdy(uv);
  vec3 a = cross(dp2, N), b = cross(N, dp1); vec3 T = a*d1.x + b*d2.x, B = a*d1.y + b*d2.y;
  float m = inversesqrt(max(max(dot(T,T), dot(B,B)), 1e-20)); return mat3(T*m, B*m, N);
}
`;
export const GRID_GLSL = /* glsl */`
uniform mediump sampler2DArray uSkyGrid;
float hushSkyAt(vec3 p, float fl){ return texture(uSkyGrid, vec3((p.xz + ${HALF}.0) / ${N}.0, fl)).r; }
`;

/** one shared set of uniform objects per array pair, so swapping the textures reaches every material */
export function arrayUniforms(arr) { return arr.un ||= { uAlb: { value: arr.alb }, uNrm: { value: arr.nrm }, uScale: { value: LAYERS.map(l => 1 / l[2]) } }; }

/** Vertex layout (see geo.js): position, normal, uv (metres), color (tint.rgb, ao), aL (layer, storey|255, grime, -) */
export function surfaceMaterial(arr, { instanced = false, side = THREE.FrontSide, key = '', sky = 'grid' } = {}) {
  const m = new THREE.MeshStandardMaterial({ side, color: 0xffffff, roughness: 1, metalness: 1 });
  m.shadowSide = THREE.DoubleSide;
  patch(m, {
    sky, key: 'surf' + key, uniforms: arrayUniforms(arr),
    vertexPars: 'attribute vec2 auv; attribute vec4 aCol; attribute vec4 aL; varying vec2 vA; varying vec4 vC; flat varying vec4 vL;' + (instanced ? 'attribute vec4 aTint; varying vec4 vTint;' : ''),
    vertexSetup: 'vA = auv; vC = aCol; vL = aL;' + (instanced ? 'vTint = aTint;' : ''),
    fragPars: ARRAY_GLSL + GRID_GLSL + `varying vec2 vA; varying vec4 vC; flat varying vec4 vL; vec4 hN; ${instanced ? 'varying vec4 vTint;' : ''}
float hushGridSky(vec3 n){ if (vL.y > 200.0) return 1.0; vec3 wn = transpose(mat3(viewMatrix))*n; return hushSkyAt(vWP + wn*0.45, vL.y); }`,
    fragColor: /* glsl */`
float ly = vL.x; vec2 suv = vec2(vA.x, -vA.y) * uScale[int(ly+0.5)];
vec4 hA = texture(uAlb, vec3(suv, ly)); hN = texture(uNrm, vec3(suv, ly));
if (vL.y > 200.0 && (ly == ${L.plaster}.0 || ly == ${L.plaster_old}.0 || ly == ${L.brick_painted}.0) && vL.z > 95.0) { // render that has come away shows the brick underneath
  float sp = texture2D(uNoise, vA * 0.043 + 0.17).g * 0.6 + texture2D(uNoise, vA * 0.19).g * 0.3 + texture2D(uNoise, vA * 0.7).r * 0.1 + (1.0 - vC.a) * 0.10, k = smoothstep(0.735, 0.75, sp), rim = smoothstep(0.700, 0.735, sp) * (1.0 - k);
  if (rim + k > 0.0) { vec2 bu = vec2(vA.x, -vA.y) * uScale[${L.brick_old}]; hA.rgb *= 1.0 - 0.35 * rim; if (k > 0.0) { vec4 bA = textureGrad(uAlb, vec3(bu, ${L.brick_old}.0), dFdx(bu), dFdy(bu)), bN = textureGrad(uNrm, vec3(bu, ${L.brick_old}.0), dFdx(bu), dFdy(bu)); hA = mix(hA, vec4(bA.rgb * 0.72, bA.a), k); hN = mix(hN, bN, k); hN.b *= mix(1.0, 0.72, k); } } }
if (ly == ${L.brick}.0 || ly == ${L.brick_old}.0) hA.rgb = mix(vec3(dot(hA.rgb, vec3(0.3, 0.6, 0.1))) * vec3(1.12, 0.97, 0.88), hA.rgb, 0.52);
vec3 mac = texture2D(uNoise, vA * 0.037).rgb; float grime = vL.z / 255.0 * (vL.y > 200.0 ? 0.75 : 0.4);
diffuseColor.rgb *= hA.rgb * vC.rgb;
diffuseColor.rgb *= mix(1.0, 0.72 + 0.5 * mac.g, 0.7);
{ // run-off marks on outside walls only, wandering and broken up so they never read as stretched texels; blotches elsewhere; dirt pools where the vertex ao is low
  float up = abs(dot(normalize(vNormal), (viewMatrix * vec4(0.0,1.0,0.0,0.0)).xyz)), wallK = vL.y > 200.0 ? smoothstep(0.5, 0.2, up) : 0.0; vec3 blo = texture2D(uNoise, vA * vec2(0.19, 0.17) + mac.b).rgb;
  float wx = vA.x + (blo.g - 0.5) * 0.10, sa = texture2D(uNoise, vec2(wx * 0.137, vA.y * 0.031 + 0.4)).g, sb = texture2D(uNoise, vec2(wx * 0.41 + 0.3, vA.y * 0.083)).r, st = mix(blo.r * 0.6 + blo.g * 0.4, (sa * 0.6 + sb * 0.4) * (0.55 + 0.9 * blo.b), wallK * 0.6);
  float d = clamp(grime * (0.35 + 1.1 * smoothstep(0.35, 0.8, st * 0.6 + mac.r * 0.5)) + (1.0 - vC.a) * mix(0.55, 0.35 + 1.5 * smoothstep(0.30, 0.72, sa * 0.45 + sb * 0.55), wallK), 0.0, 1.0);
  diffuseColor.rgb = mix(diffuseColor.rgb, diffuseColor.rgb * vec3(0.36, 0.33, 0.29), d * 0.85);
}
${instanced ? 'diffuseColor.rgb *= vTint.rgb;' : ''}`,
    fragRough: 'roughnessFactor = clamp(hA.a, 0.05, 1.0); metalnessFactor = hN.a;',
    fragNormal: /* glsl */`{ vec2 q = (hN.xy * 2.0 - 1.0) * vec2(1.0, -1.0) * (gl_FrontFacing ? 1.0 : -1.0); normal = normalize(hushTBN(normal, vA) * vec3(q, sqrt(max(0.05, 1.0 - dot(q, q))))); }
if (vL.y > 200.0) { vec3 wn = transpose(mat3(viewMatrix)) * normal; float w = uWet * smoothstep(0.1, 0.9, wn.y); diffuseColor.rgb *= 1.0 - 0.35*w; roughnessFactor = mix(roughnessFactor, 0.22, w*0.75); }`,
    fragLight: `{ float o = hN.b * vC.a; if (vL.y < 200.0) { vec3 wn = transpose(mat3(viewMatrix)) * nonPerturbedNormal; reflectedLight.indirectDiffuse *= 1.0 + 2.4 * max(0.0, -wn.y) - 0.25 * max(0.0, wn.y); } reflectedLight.indirectDiffuse *= o; reflectedLight.indirectSpecular *= o; }`,
  });
  return m;
}
