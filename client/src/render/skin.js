// GPU skinning from a bone-matrix texture, shared by horde and actors.
import * as THREE from 'three';
import { patch, CASTER } from './core.js';

const ATTR = ['iA', 'iB', 'iC'];
const glsl = q => /* glsl */`
attribute vec4 skinIndex; attribute vec4 skinWeight; attribute vec4 iA; attribute vec4 iB; attribute vec4 iC; uniform highp sampler2D uBones;
void addB(inout vec4 a, inout vec4 b, inout vec4 c, float bone, int row, float w){ int x = int(bone + 0.5) * 3; a += texelFetch(uBones, ivec2(x, row), 0) * w; b += texelFetch(uBones, ivec2(x+1, row), 0) * w; c += texelFetch(uBones, ivec2(x+2, row), 0) * w; }
void addRow(inout vec4 a, inout vec4 b, inout vec4 c, float row, float w){ if (w < 0.004) return; int r = int(row + 0.5);
${q >= 1 ? `vec4 sw = skinWeight * w; addB(a,b,c,skinIndex.x,r,sw.x); if (sw.y>0.0) addB(a,b,c,skinIndex.y,r,sw.y); if (sw.z>0.0) addB(a,b,c,skinIndex.z,r,sw.z); if (sw.w>0.0) addB(a,b,c,skinIndex.w,r,sw.w);`
    : `vec2 sw = skinWeight.xy / max(0.001, skinWeight.x + skinWeight.y) * w; addB(a,b,c,skinIndex.x,r,sw.x); addB(a,b,c,skinIndex.y,r,sw.y);`} }
vec4 hR0, hR1, hR2;
void hSkin(){ hR0 = vec4(0.0); hR1 = vec4(0.0); hR2 = vec4(0.0); 
${q >= 2 ? 'float p = iC.x; addRow(hR0,hR1,hR2,iB.x,(1.0-iB.z)*(1.0-p)); addRow(hR0,hR1,hR2,iB.y,iB.z*(1.0-p)); addRow(hR0,hR1,hR2,iB.w,p);' : q === 1 ? 'float p = iC.x; addRow(hR0,hR1,hR2,iB.z < 0.5 ? iB.x : iB.y,1.0-p); addRow(hR0,hR1,hR2,iB.w,p);' : 'addRow(hR0,hR1,hR2,iB.z < 0.5 ? iB.x : iB.y,1.0);'} }
vec3 hRot(vec3 v){ float s = sin(iA.w), c = cos(iA.w); return vec3(v.x*c + v.z*s, v.y, -v.x*s + v.z*c); }
vec3 hPos(vec3 p){ vec4 q = vec4(p, 1.0); return hRot(vec3(dot(hR0,q), dot(hR1,q), dot(hR2,q)) * iC.w) + iA.xyz; }
vec3 hNor(vec3 n){ return hRot(vec3(dot(hR0.xyz,n), dot(hR1.xyz,n), dot(hR2.xyz,n))); }
`;
/** q: 2 = frame interpolation + clip blend, 1 = clip blend, 0 = nearest frame, two weights */
export function skinMaterial(base, boneU, q, { zombie = true, key = '' } = {}) {
  const m = base.clone(); m.alphaToCoverage = m.alphaTest > 0; m.shadowSide = THREE.DoubleSide;
  patch(m, {
    key: `skin${q}${zombie ? 'z' : 's'}${key}`, wet: false, uniforms: { uBones: boneU },
    vertexPars: glsl(q) + 'varying float vSk; varying vec3 vRest; varying float vSeed;', vertexSetup: 'hSkin(); vSk = iC.y; vRest = position; vSeed = iC.z;',
    vertexNormal: 'objectNormal = hNor(objectNormal);', vertexPos: 'transformed = hPos(position);',
    fragPars: 'varying float vSk; varying vec3 vRest; varying float vSeed; float hBl;',
    fragColor: zombie ? /* glsl */`
{ float s1 = fract(vSeed * 7.31), s2 = fract(vSeed * 13.7), s3 = fract(vSeed * 29.1);
  float cl = dot(diffuseColor.rgb, vec3(0.3,0.6,0.1)); vec3 tn = mix(vec3(1.12,1.0,0.9), vec3(0.86,0.97,1.12), s1); diffuseColor.rgb = mix(vec3(cl), diffuseColor.rgb, 0.62 + 0.3*s2) * tn * (0.95 + 0.75 * s3);
  vec2 bp = vec2(vRest.x * 1.3 + vSeed * 17.0, vRest.y * 0.9 + vRest.z * 0.4 + s1); float bn = texture2D(uNoise, bp).g * 0.6 + texture2D(uNoise, bp * 3.1).r * 0.4;
  float zone = max(smoothstep(0.34, 0.0, length(vec3(vRest.x, (vRest.y - 1.38) * 0.75, vRest.z - 0.14))) * 0.9, smoothstep(0.55, 0.9, abs(vRest.x) * 2.0) * 0.35);
  float d2 = smoothstep(0.74 - 0.30 * zone * s2, 0.80 - 0.28 * zone * s2, bn); hBl = d2 * 0.8; diffuseColor.rgb = mix(diffuseColor.rgb, vec3(0.055, 0.010, 0.007) * (0.6 + bn), hBl);
  float dirtN = texture2D(uNoise, bp * 1.7 + 0.3).b; diffuseColor.rgb *= mix(vec3(1.0), vec3(0.55,0.5,0.43), smoothstep(0.9, 0.05, vRest.y) * 0.7 * (0.5 + dirtN)); }` : 'hBl = 0.0;',
    fragRough: 'roughnessFactor = mix(roughnessFactor, 0.32, hBl * 0.8); roughnessFactor = mix(roughnessFactor, roughnessFactor * 0.72, uWet * 0.6);',
    fragLight: 'reflectedLight.indirectDiffuse *= vSk; reflectedLight.indirectSpecular *= vSk;',
  });
  return m;
}
export function skinDepth(boneU) {
  const d = new THREE.MeshDepthMaterial(); d.onBeforeCompile = s => { s.uniforms.uBones = boneU; s.vertexShader = s.vertexShader.replace('#include <common>', '#include <common>\n' + glsl(0)).replace('#include <begin_vertex>', 'hSkin(); vec3 transformed = hPos(position);'); }; d.customProgramCacheKey = () => 'skdepth'; return d;
}
export class SkinBatch { // one geometry x material drawn n times
  constructor(geo, mat, parent, { cap = 32, shadowOnly = false, depth = null, order = -6 } = {}) { this.order = order; this.src = geo; this.mat = mat; this.parent = parent; this.cap = 0; this.n = 0; this.shadowOnly = shadowOnly; this.depth = depth; this._alloc(cap); }
  _alloc(cap) {
    const old = this.mesh, g = new THREE.InstancedBufferGeometry(); for (const k in this.src.attributes) g.setAttribute(k, this.src.attributes[k]); g.setIndex(this.src.index);
    const prev = this.a; this.a = ATTR.map((k, i) => { const arr = new Float32Array(cap * 4); if (prev) arr.set(prev[i]); const at = new THREE.InstancedBufferAttribute(arr, 4).setUsage(THREE.DynamicDrawUsage); g.setAttribute(k, at); return arr; }); this.at = ATTR.map(k => g.attributes[k]); this.cap = cap;
    const m = this.mesh = new THREE.Mesh(g, this.mat); m.frustumCulled = false; m.matrixAutoUpdate = false; m.renderOrder = this.order; m.receiveShadow = !this.shadowOnly; m.castShadow = this.shadowOnly; if (this.depth) m.customDepthMaterial = this.depth; if (this.shadowOnly) m.layers.set(CASTER); if (old) { this.parent.remove(old); old.geometry.dispose(); } this.parent.add(m);
  }
  push(x, y, z, yaw, r0, r1, t, rp, bl, sky, seed, sc) { if (this.n >= this.cap) this._alloc(this.cap * 2); const i = this.n++ * 4, [A, B, C] = this.a; A[i] = x; A[i + 1] = y; A[i + 2] = z; A[i + 3] = yaw; B[i] = r0; B[i + 1] = r1; B[i + 2] = t; B[i + 3] = rp; C[i] = bl; C[i + 1] = sky; C[i + 2] = seed; C[i + 3] = sc; }
  flush() { const n = this.n; this.mesh.visible = n > 0; this.mesh.geometry.instanceCount = n; if (n) for (const a of this.at) { a.clearUpdateRanges(); a.addUpdateRange(0, n * 4); a.needsUpdate = true; } this.n = 0; return n; }
}
