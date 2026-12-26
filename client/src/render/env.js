// Sky, image based light, sun/moon, fog colours, time of day, weather, exposure targets.
import * as THREE from 'three';
import { SunLight } from 'three/addons/lights/SunLight.js';
import { U, FOG_GLSL, fsMat, fsPass, lerp, sstep, clamp } from './core.js';

// hour keys: weights of [day,dusk,night], ambient level, sun colour, sun strength, fog colour, fog glow, exposure
const K = [
  { h: 0,    w: [0, 0, 1], amb: .055, sun: [.42, .55, .85], si: .10, fog: [.012, .016, .024], glow: [.004, .006, .010], ex: 1.9 },
  { h: 4.8,  w: [0, 0, 1], amb: .06, sun: [.42, .55, .85], si: .09, fog: [.014, .019, .028], glow: [.004, .006, .010], ex: 1.9 },
  { h: 6.2,  w: [0, 1, 0], amb: .34, sun: [1, .62, .40], si: .5, fog: [.20, .205, .225], glow: [.24, .13, .06], ex: 1.35 },
  { h: 8,    w: [.8, .2, 0], amb: .75, sun: [1, .88, .74], si: 1.0, fog: [.45, .475, .50], glow: [.17, .13, .09], ex: 1.2 },
  { h: 12,   w: [1, 0, 0], amb: .95, sun: [1, .95, .87], si: 1.25, fog: [.56, .59, .62], glow: [.10, .09, .07], ex: 1.12 },
  { h: 16.5, w: [1, 0, 0], amb: .85, sun: [1, .90, .76], si: 1.15, fog: [.50, .52, .54], glow: [.16, .12, .08], ex: 1.18 },
  { h: 18.8, w: [.1, .9, 0], amb: .40, sun: [1, .60, .36], si: .6, fog: [.23, .215, .22], glow: [.26, .13, .05], ex: 1.3 },
  { h: 20.5, w: [0, .25, .75], amb: .10, sun: [.45, .56, .85], si: .10, fog: [.028, .034, .048], glow: [.01, .01, .015], ex: 1.75 },
  { h: 24,   w: [0, 0, 1], amb: .055, sun: [.42, .55, .85], si: .10, fog: [.012, .016, .024], glow: [.004, .006, .010], ex: 1.9 },
];
const mix3 = (a, b, t) => a.map((x, i) => lerp(x, b[i], t));
export const BAKE_GAP = 4; // seconds between light probe bakes while the sky drifts slowly
/** what the baked light probe depends on, coarse enough that a slow sky change re-bakes rarely */
export const bakeKey = (w, r, over) => [...w.map(v => (Math.round(v * 20) / 20).toFixed(2)), r.toFixed(1), (Math.round(over * 10) / 10).toFixed(1)].join();
/** a jump in the sky mix (time set by hand, first frame) re-bakes at once */
export const bakeFar = (a, b) => !a || a.some((v, i) => Math.abs(v - b[i]) > .15);

export class Env {
  constructor(renderer, scene, assets, q) {
    this.r = renderer; this.scene = scene; this.hour = 9; this.weather = 0.35; this.key = '';
    const h = assets?.hdri || {}; const list = [h.day, h.dusk, h.night]; this.means = list.map(t => t ? this._mean(t) : 1); const one = this._flat();
    this.tex = list.map(t => { if (!t) return one; t.mapping = THREE.EquirectangularReflectionMapping; t.wrapS = THREE.RepeatWrapping; t.minFilter = t.magFilter = THREE.LinearFilter; t.generateMipmaps = false; t.needsUpdate = true; return t; });
    const un = { t0: { value: this.tex[0] }, t1: { value: this.tex[1] }, t2: { value: this.tex[2] }, w: { value: new THREE.Vector3(1, 0, 0) }, level: { value: 1 }, over: { value: .3 } }; this.un = un;
    const mixG = /* glsl */`uniform sampler2D t0,t1,t2; uniform vec3 w; uniform float level; uniform float over;
      vec3 skyAt(vec2 uv){ vec3 c = vec3(0.0); if (w.x>0.001) c += min(textureLod(t0,uv,0.0).rgb, vec3(6.0))*w.x; if (w.y>0.001) c += min(textureLod(t1,uv,0.0).rgb, vec3(6.0))*w.y; if (w.z>0.001) c += min(textureLod(t2,uv,0.0).rgb, vec3(6.0))*w.z;
        float l = dot(c, vec3(0.2126,0.7152,0.0722)); c = mix(c, vec3(l)*vec3(0.95,1.0,1.06), 0.45 + 0.4*over); return mix(c, vec3(1.0)*vec3(0.93,1.0,1.07)*(w.x+w.y*0.5+w.z*0.4), over*0.5) * level; }`;
    this.eqRT = new THREE.WebGLRenderTarget(512, 256, { type: THREE.HalfFloatType, depthBuffer: false }); this.eqRT.texture.mapping = THREE.EquirectangularReflectionMapping;
    // ground half is dark so that surfaces facing down are not lit by "sky"
    this.eqMat = fsMat(`varying vec2 vUv; ${mixG} void main(){ vec3 c = skyAt(vec2(vUv.x, max(vUv.y, 0.503))); float g = smoothstep(0.50, 0.44, vUv.y); gl_FragColor = vec4(c * mix(1.0, 0.20, g), 1.0); }`, un);
    this.pmrem = new THREE.PMREMGenerator(renderer); this.pm = null;
    const sky = this.sky = new THREE.Mesh(new THREE.SphereGeometry(1, 48, 32), new THREE.ShaderMaterial({ side: THREE.BackSide, depthWrite: false, depthTest: true, toneMapped: false, uniforms: { ...un, ...U },
      vertexShader: 'varying vec3 vD; void main(){ vD = position; vec4 p = projectionMatrix * mat4(mat3(viewMatrix)) * vec4(position * 100.0, 1.0); gl_Position = p.xyww; }',
      fragmentShader: `varying vec3 vD; ${mixG} ${FOG_GLSL}
        void main(){ vec3 d = normalize(vD); vec2 uv = vec2(atan(d.z, d.x) * 0.15915494 + 0.5, asin(clamp(d.y,-1.0,1.0)) * 0.31830989 + 0.5);
        vec3 c = skyAt(vec2(uv.x, max(uv.y, 0.503))); float f = exp(-max(d.y, 0.0) * 5.5) * 0.995; gl_FragColor = vec4(mix(c, hushFogColor(d), clamp(f, 0.0, 1.0)), 1.0); }` }));
    sky.frustumCulled = false; sky.renderOrder = 3; scene.add(sky);
    const sun = this.sun = new SunLight(0xffffff, 1); sun.castShadow = true; sun.shadow.mapSize.set(q.shadow, q.shadow); sun.shadow.camera.near = 1; sun.shadow.camera.far = q.shadowFar; sun.shadow.bias = -0.0004; sun.shadow.normalBias = 0.035; sun.shadow.radius = 2.2; scene.add(sun);
    this.exposure = 1; this.apply(true);
  }
  _flat() { const d = new Float32Array(8 * 4 * 4); for (let j = 0; j < 4; j++) for (let i = 0; i < 8; i++) { const v = j < 2 ? .35 : .9 + .15 * j; d.set([v * .95, v, v * 1.05, 1], (j * 8 + i) * 4); } const t = new THREE.DataTexture(d, 8, 4, THREE.RGBAFormat, THREE.FloatType); t.magFilter = t.minFilter = THREE.LinearFilter; t.mapping = THREE.EquirectangularReflectionMapping; t.needsUpdate = true; return t; }
  _mean(t) { // mean luminance of the upper hemisphere, so every HDRI lands on the same scale
    const im = t.image; if (!im?.data) return 1; const { data, width: w, height: h } = im, half = t.type === THREE.HalfFloatType, ch = data.length / (w * h), f = v => half ? THREE.DataUtils.fromHalfFloat(v) : v; let s = 0, n = 0;
    for (let y = 0; y < h; y += Math.max(1, h >> 6)) { const v = t.flipY ? 1 - y / h : y / h; if (v < .5) continue; const k = Math.cos((v - .5) * Math.PI); for (let x = 0; x < w; x += Math.max(1, w >> 6)) { const i = (y * w + x) * ch; s += Math.min(6, .2126 * f(data[i]) + .7152 * f(data[i + 1]) + .0722 * f(data[i + 2])) * k; n += k; } }
    return Math.max(1e-4, s / n);
  }
  setTime(h) { this.hour = ((h % 24) + 24) % 24; this.apply(false); }
  setWeather(x) { this.weather = clamp(+x || 0, 0, 1); this.apply(false); }
  apply(force) {
    const h = this.hour, r = this.weather; let i = 0; while (i < K.length - 2 && K[i + 1].h <= h) i++; const a = K[i], b = K[i + 1], t = sstep(a.h, b.h, h);
    const w = mix3(a.w, b.w, t), amb = lerp(a.amb, b.amb, t) * lerp(1, .72, r), night = clamp(w[2], 0, 1);
    const sun = mix3(a.sun, b.sun, t), si = lerp(a.si, b.si, t) * lerp(1.15, .25, r), fog = mix3(a.fog, b.fog, t), glow = mix3(a.glow, b.glow, t).map(v => v * (1 - .8 * r));
    this.envBase = lerp(1.45, 1.1, night); this.scene.environmentIntensity = this.envBase * amb; this.targetExposure = lerp(a.ex, b.ex, t); this.night = night; this.amb = amb;
    U.uFogCol.value.setRGB(...fog.map(v => v * lerp(1, .8, r))); U.uFogSun.value.setRGB(...glow);
    // clear air: from a hill the whole map shows, with only a faint blue for depth (about a fifth at the far side of the map);
    // heavy rain still greys things out past a few hundred metres
    U.uFog.value.set(lerp(.00008, .0012, r * r) * lerp(1, 1.25, night), .038, 14, lerp(.00005, .0006, r * r)); U.uWet.value = lerp(.22, 1, sstep(.2, .75, r)); U.uRain.value = sstep(.55, .9, r);
    U.uWind.value.z = lerp(.4, 1.3, r);
    this.un.w.value.set(w[0] / this.means[0], w[1] / this.means[1], w[2] / this.means[2]); this.un.level.value = amb; this.un.over.value = lerp(.25, .9, r) * (1 - night * .6);
    // sun by day, moon by night, never lower than ~12 degrees so shadows stay finite
    const day = h > 5.6 && h < 19.6, p = day ? (h - 5.6) / 14 : ((h < 12 ? h + 24 : h) - 19.6) / 10, el = Math.max(.2, Math.sin(p * Math.PI) * (day ? .95 : .8)), az = lerp(-1.9, 1.9, p) + .5;
    U.uSunDir.value.set(Math.sin(az) * Math.cos(el), Math.sin(el), Math.cos(az) * Math.cos(el)).normalize();
    this.sun.position.copy(U.uSunDir.value); this.sun.color.setRGB(...sun); this.sun.intensity = si * sstep(0, .06, Math.min(p, 1 - p)) * 1.6;
    // the light probe is baked at unit brightness: ambient level rides on environmentIntensity, so only a change of sky (day/dusk/night mix
    // or cloud) re-bakes, and never more often than every few seconds, which used to hitch the frame every 3 s at dawn and dusk
    const key = bakeKey(w, r, this.un.over.value), now = (typeof performance !== 'undefined' ? performance.now() : Date.now()) / 1000;
    if (force || (key !== this.key && (now - (this.bakedAt ?? -1e9) > BAKE_GAP || bakeFar(this.bakedW, w)))) { this.key = key; this.bakedAt = now; this.bakedW = w.slice(); this._bake(); }
  }
  dispose() { this.eqRT.dispose(); this.pm?.dispose(); this.pmrem.dispose(); this.eqMat.dispose(); }
  _bake() { const lv = this.un.level.value; this.un.level.value = 1; fsPass(this.r, this.eqMat, this.eqRT); this.un.level.value = lv; const n = this.pmrem.fromEquirectangular(this.eqRT.texture, this.pm || undefined); this.pm = n; this.scene.environment = n.texture; }
}
