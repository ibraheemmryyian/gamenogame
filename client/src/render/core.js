// Shared uniforms and the shader patch every world material goes through:
// height fog with sun in-scatter, interior sky visibility, wetness.
import * as THREE from 'three';

/** Layers. 0 is ordinary: drawn, and casts for sun and flashlight. CASTER is never drawn, only casts. SUN_ONLY are simple
 *  building shells for the sun (solid windows, no interiors). DETAIL is drawn and casts for the flashlight but not the sun. */
export const CASTER = 1, SUN_ONLY = 2, DETAIL = 3;
export const U = {
  uTime: { value: 0 },
  uFog: { value: new THREE.Vector4(0.0024, 0.045, 0, 0.0011) }, // density at base, falloff, base height, uniform haze
  uFogCol: { value: new THREE.Color(0.5, 0.55, 0.6) },
  uFogSun: { value: new THREE.Color(0.2, 0.18, 0.15) },
  uSunDir: { value: new THREE.Vector3(0.3, 0.8, 0.2) },
  uWet: { value: 0.35 },
  uRain: { value: 0 },
  uNoise: { value: null },
  uSkyGrid: { value: null },    // R8 array, one layer per storey: how much sky an indoor cell sees
  uPlayer: { value: new THREE.Vector4(0, 0, 0, 0) }, // chest of the local player, w = 1 while a camera follows them
  uMsaa: { value: 1 }, // 0 when the picture has no samples for alpha to coverage to use
  uWind: { value: new THREE.Vector4(0.8, 0.6, 0.5, 0) },
};

export const FOG_GLSL = /* glsl */`
uniform vec4 uFog; uniform vec3 uFogCol; uniform vec3 uFogSun; uniform vec3 uSunDir;
vec3 hushFogColor(vec3 dir){
  float s = max(dot(dir, uSunDir), 0.0);
  return uFogCol * (1.0 + 0.10*clamp(dir.y*2.0,-1.0,1.0)) + uFogSun * (pow(s, 6.0) + 0.35*s*s);
}
float hushFogAmount(vec3 cam, vec3 p){
  vec3 v = p - cam; float d = length(v), k = uFog.y * v.y;
  float h = uFog.x * exp(-uFog.y * max(cam.y - uFog.z, -20.0));
  float f = abs(k) > 1e-3 ? (1.0 - exp(-k)) / k : 1.0;
  return 1.0 - exp(-(h * f + uFog.w) * d);
}
`;

export const HASH_GLSL = /* glsl */`
float hash12(vec2 p){ vec3 p3 = fract(vec3(p.xyx) * .1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
`;

/** foliage gives way to the camera: thins out right in front of the lens and in a cone between lens and player */
export const CLEAR_PARS = 'uniform vec4 uPlayer; uniform float uMsaa;';
export const CLEAR_FRAG = /* glsl */`{ vec3 cv = vWP - cameraPosition; float cd = length(cv), keep = smoothstep(1.1, 2.7, cd);
  if (uPlayer.w > 0.5) { vec3 pv = uPlayer.xyz - cameraPosition; float pl = length(pv), t = dot(cv, pv) / pl, r = length(cv - pv * (t / pl)), cone = 0.30 + 0.62 * clamp(t / pl, 0.0, 1.0); keep = min(keep, max(smoothstep(cone * 0.65, cone * 1.5, r), smoothstep(pl - 0.5, pl + 0.1, t))); }
  if (keep < 0.999) { float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), kk = floor(keep * 4.0 + ign) * 0.25;
#ifdef ALPHA_TO_COVERAGE
    if (uMsaa < 0.5) kk = step(ign, keep - 0.001); if (kk <= 0.0) discard; diffuseColor.a *= kk;
#else
    if (ign >= keep) discard;
#endif
  } }`;

/** two levels of detail share the change-over: each keeps the pixels the other one drops. vFd = share of the nearer level */
export const FADE_VERT = 'attribute float aSky; varying float vFd;', FADE_FRAG = 'varying float vFd;';
export const fadeOut = far => `if (vFd ${far ? '> 0.001' : '< 0.999'}) { float fi = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); if (fi ${far ? '<' : '>='} vFd) discard; }`;

/** Values of `sky`:
 *  'none'  outdoors (1.0)
 *  'attr'  float attribute aSky per instance/vertex
 *  'grid'  attribute aL.y holds storey (255 = outdoors) and the fragment samples uSkyGrid
 *  'uniform' material.userData.uSky */
export function patch(mat, { sky = 'none', key = '', wet = false, vertexPars = '', vertexSetup = '', vertexNormal = '', vertexPos = '', fragPars = '', fragColor = '', fragRough = '', fragNormal = '', fragLight = '', fragEnd = '', uniforms = null, fog = true } = {}) {
  mat.fog = false;
  const prev = mat.onBeforeCompile;
  mat.onBeforeCompile = (s, r) => {
    if (prev) prev.call(mat, s, r);
    Object.assign(s.uniforms, U, uniforms || {});
    if (sky === 'uniform') s.uniforms.uSky = mat.userData.uSky ||= { value: 1 };
    const vSky = sky === 'attr' ? 'attribute float aSky; varying float vSky;\n' : '';
    s.vertexShader = s.vertexShader
      .replace('#include <common>', `#include <common>\nvarying vec3 vWP; uniform float uTime; uniform vec4 uWind; uniform sampler2D uNoise;\n${vSky}${vertexPars}`)
      .replace('void main() {', `void main() {\n${vertexSetup}\n${sky === 'attr' ? 'vSky = aSky;' : ''}`)
      .replace('#include <beginnormal_vertex>', `#include <beginnormal_vertex>\n${vertexNormal}`)
      .replace('#include <begin_vertex>', `#include <begin_vertex>\n${vertexPos}`)
      .replace('#include <project_vertex>', '#include <project_vertex>\nvWP = cameraPosition + mvPosition.xyz * mat3(viewMatrix);');
    const skyCode = sky === 'attr' ? 'float hSky = vSky;' : sky === 'uniform' ? 'float hSky = uSky;' : sky === 'grid' ? 'float hSky = hushGridSky(nonPerturbedNormal);' : 'float hSky = 1.0;';
    s.fragmentShader = s.fragmentShader
      .replace('#include <common>', `#include <common>\nvarying vec3 vWP; uniform float uTime; uniform float uWet; uniform float uRain; uniform sampler2D uNoise;\n${FOG_GLSL}${HASH_GLSL}
${sky === 'attr' ? 'varying float vSky;' : ''}${sky === 'uniform' ? 'uniform float uSky;' : ''}\n${fragPars}`)
      .replace('#include <color_fragment>', `#include <color_fragment>\n${fragColor}`)
      .replace('#include <metalnessmap_fragment>', `#include <metalnessmap_fragment>\n${fragRough}`)
      .replace('#include <normal_fragment_maps>', `#include <normal_fragment_maps>\n${fragNormal}
${wet ? `{ vec3 wn = transpose(mat3(viewMatrix)) * normal; float w = uWet * smoothstep(-0.2, 0.9, wn.y); diffuseColor.rgb *= 1.0 - 0.32 * w; roughnessFactor = mix(roughnessFactor, roughnessFactor * 0.62, w); }` : ''}`)
      .replace('#include <aomap_fragment>', `#include <aomap_fragment>\n${skyCode}
reflectedLight.indirectDiffuse *= hSky; reflectedLight.indirectSpecular *= hSky;\n${fragLight}`)
      .replace('#include <fog_fragment>', `${fragEnd}\n${fog ? '{ vec3 fd = normalize(vWP - cameraPosition); gl_FragColor.rgb = mix(gl_FragColor.rgb, hushFogColor(fd), hushFogAmount(cameraPosition, vWP)); }' : ''}`);
  };
  const k = `hush|${sky}|${wet}|${fog}|${key}`;
  mat.customProgramCacheKey = () => k;
  return mat;
}

/** 256x256 RGBA tiling value noise: R fine, G mid, B coarse, A white */
export function makeNoiseTexture() {
  const S = 256, d = new Uint8Array(S * S * 4);
  let s = 12345; const rnd = () => (s = (Math.imul(s, 1103515245) + 12345) >>> 0, (s >>> 8 & 0xffff) / 65535);
  const lat = c => { const a = new Float32Array(c * c); for (let i = 0; i < a.length; i++) a[i] = rnd(); return a; };
  const layer = freq => {
    const out = new Float32Array(S * S); let amp = 1, tot = 0;
    for (let c = freq; c <= 128; c *= 2) {
      const L = lat(c);
      for (let y = 0; y < S; y++) for (let x = 0; x < S; x++) {
        const fx = x / S * c, fy = y / S * c, i = fx | 0, j = fy | 0; let u = fx - i, v = fy - j; u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
        const i1 = (i + 1) % c, j1 = (j + 1) % c;
        out[y * S + x] += amp * ((L[j * c + i] * (1 - u) + L[j * c + i1] * u) * (1 - v) + (L[j1 * c + i] * (1 - u) + L[j1 * c + i1] * u) * v);
      }
      tot += amp; amp *= 0.55;
    }
    let lo = 1e9, hi = -1e9; for (const q of out) { lo = Math.min(lo, q); hi = Math.max(hi, q); }
    for (let i = 0; i < out.length; i++) out[i] = (out[i] - lo) / (hi - lo);
    return out;
  };
  const a = layer(32), b = layer(8), c = layer(4);
  for (let i = 0; i < S * S; i++) { d[i * 4] = a[i] * 255; d[i * 4 + 1] = b[i] * 255; d[i * 4 + 2] = c[i] * 255; d[i * 4 + 3] = rnd() * 255; }
  const t = new THREE.DataTexture(d, S, S); t.wrapS = t.wrapT = THREE.RepeatWrapping; t.magFilter = THREE.LinearFilter; t.minFilter = THREE.LinearMipmapLinearFilter; t.generateMipmaps = true; t.anisotropy = 4; t.needsUpdate = true;
  return t;
}

export const clamp = (x, a, b) => x < a ? a : x > b ? b : x;
export const lerp = (a, b, t) => a + (b - a) * t;
export const sstep = (a, b, x) => { const t = clamp((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); };
export const angLerp = (a, b, t) => { let d = (b - a) % (Math.PI * 2); if (d > Math.PI) d -= Math.PI * 2; if (d < -Math.PI) d += Math.PI * 2; return a + d * t; };
export const frac = x => x - Math.floor(x);

/** GPU fullscreen pass helper */
const fsGeo = new THREE.BufferGeometry(); fsGeo.setAttribute('position', new THREE.BufferAttribute(new Float32Array([-1, -1, 0, 3, -1, 0, -1, 3, 0]), 3));
const fsCam = new THREE.Camera(), fsScene = new THREE.Scene(), fsMesh = new THREE.Mesh(fsGeo); fsMesh.frustumCulled = false; fsScene.add(fsMesh); fsScene.matrixWorldAutoUpdate = false;
export const FS_VERT = 'varying vec2 vUv; void main(){ vUv = position.xy*0.5+0.5; gl_Position = vec4(position.xy, 0.0, 1.0); }';
export function fsMat(frag, uniforms, extra = {}) { return new THREE.ShaderMaterial({ vertexShader: FS_VERT, fragmentShader: frag, uniforms, depthTest: false, depthWrite: false, toneMapped: false, ...extra }); }
export function fsPass(r, mat, target, layer = 0) {
  fsMesh.material = mat; const sm = r.shadowMap.enabled, prev = r.getRenderTarget(), ac = r.autoClear; r.shadowMap.enabled = false; r.autoClear = false;
  r.setRenderTarget(target, layer); r.render(fsScene, fsCam); r.setRenderTarget(prev); r.shadowMap.enabled = sm; r.autoClear = ac;
}
