// HDR MSAA scene -> half-res AO -> bloom -> filmic grade.
import * as THREE from 'three';
import { fsMat, fsPass, HASH_GLSL } from './core.js';

export class Post {
  constructor(r, q) {
    this.r = r; this.q = q; const H = THREE.HalfFloatType;
    this.scene = new THREE.WebGLRenderTarget(4, 4, { type: H, samples: q.msaa, depthTexture: new THREE.DepthTexture(4, 4, THREE.UnsignedIntType) });
    const mk = (type = H, extra = {}) => new THREE.WebGLRenderTarget(4, 4, { type, depthBuffer: false, ...extra });
    this.ao = mk(THREE.UnsignedByteType); this.aoB = mk(THREE.UnsignedByteType); this.mips = [0, 1, 2, 3, 4, 5].map(() => mk()); this.ups = [0, 1, 2, 3, 4].map(() => mk()); this.ldr = mk(THREE.UnsignedByteType);
    const D = 'uniform mat4 iP; uniform sampler2D tD; vec3 vpos(vec2 uv){ float d = texture2D(tD, uv).r; vec4 p = iP * vec4(uv*2.0-1.0, d*2.0-1.0, 1.0); return p.xyz / p.w; }';
    this.uAO = { tD: { value: this.scene.depthTexture }, iP: { value: new THREE.Matrix4() }, px: { value: new THREE.Vector2() }, pj: { value: 1 } };
    this.mAO = fsMat(`varying vec2 vUv; uniform vec2 px; uniform float pj; ${D}
      void main(){ vec3 p = vpos(vUv); if (p.z < -180.0) { gl_FragColor = vec4(1.0); return; }
        vec3 r = vpos(vUv+vec2(px.x,0.0))-p, l = p-vpos(vUv-vec2(px.x,0.0)), t = vpos(vUv+vec2(0.0,px.y))-p, b = p-vpos(vUv-vec2(0.0,px.y));
        vec3 dx = abs(r.z)<abs(l.z)?r:l, dy = abs(t.z)<abs(b.z)?t:b; vec3 n = normalize(cross(dx, dy));
        float ph = fract(52.9829189*fract(dot(gl_FragCoord.xy, vec2(0.06711056,0.00583715))))*6.2831853, occ = 0.0;
        for (int s = 0; s < 2; s++) { float R = s == 0 ? 0.45 : 1.8; float rad = min(R * pj / -p.z, 0.25);
          for (int i = 0; i < ${q.ao}; i++) { float k = (float(i)+0.5)/float(${q.ao}), a = ph + float(i)*2.3999632 + float(s)*1.3; vec2 o = vec2(cos(a), sin(a)) * rad * sqrt(k); o.x *= px.x/px.y; vec3 v = vpos(vUv + o) - p; float d2 = dot(v,v); 
            occ += max(dot(v,n) - 0.012 - 0.0012*-p.z, 0.0) / (sqrt(d2)+0.03) * smoothstep(R*R*1.6, 0.0, d2) * (s==0?0.9:1.15); } }
        occ /= float(${q.ao}); gl_FragColor = vec4(vec3(pow(clamp(1.0 - occ*1.25, 0.0, 1.0), 1.3)), 1.0); }`, this.uAO);
    this.uBl = { tA: { value: null }, tD: { value: this.scene.depthTexture }, iP: this.uAO.iP, dir: { value: new THREE.Vector2() } };
    this.mBl = fsMat(`varying vec2 vUv; uniform sampler2D tA; uniform vec2 dir; ${D} void main(){ float z = vpos(vUv).z, s = 0.0, w = 0.0; for (int i=-3;i<=3;i++){ vec2 u = vUv+dir*float(i); float k = exp(-float(i*i)*0.14) * exp(-abs(vpos(u).z - z) * 6.0 / max(1.0, -z*0.12)); s += texture2D(tA,u).r*k; w += k; } gl_FragColor = vec4(vec3(s/w),1.0); }`, this.uBl);
    this.uDn = { t: { value: null }, px: { value: new THREE.Vector2() }, first: { value: 0 } };
    this.mDn = fsMat(`varying vec2 vUv; uniform sampler2D t; uniform vec2 px; uniform float first; vec3 s(vec2 o){ vec3 c = min(texture2D(t, vUv+o*px).rgb, vec3(24.0)); if (first > 0.5) { if (!(c.r >= 0.0)) c = vec3(0.0); float l = max(c.r,max(c.g,c.b)); c *= 1.0/(1.0+l*0.25); } return c; }
      void main(){ vec3 c = s(vec2(0.0))*0.25 + (s(vec2(-1,-1))+s(vec2(1,-1))+s(vec2(-1,1))+s(vec2(1,1)))*0.125 + (s(vec2(-2,0))+s(vec2(2,0))+s(vec2(0,-2))+s(vec2(0,2)))*0.0625; gl_FragColor = vec4(c,1.0); }`, this.uDn);
    this.uUp = { t: { value: null }, b: { value: null }, px: { value: new THREE.Vector2() } };
    this.mUp = fsMat(`varying vec2 vUv; uniform sampler2D t, b; uniform vec2 px; void main(){ vec3 c = texture2D(t,vUv).rgb*0.25; c += (texture2D(t,vUv+px*vec2(1,0)).rgb+texture2D(t,vUv-px*vec2(1,0)).rgb+texture2D(t,vUv+px*vec2(0,1)).rgb+texture2D(t,vUv-px*vec2(0,1)).rgb)*0.125; c += (texture2D(t,vUv+px).rgb+texture2D(t,vUv-px).rgb+texture2D(t,vUv+px*vec2(1,-1)).rgb+texture2D(t,vUv+px*vec2(-1,1)).rgb)*0.0625; gl_FragColor = vec4(mix(texture2D(b,vUv).rgb, c, 0.62), 1.0); }`, this.uUp);
    this.uF = { t: { value: this.scene.texture }, tB: { value: null }, tA: { value: this.aoB.texture }, tD: { value: this.scene.depthTexture }, iP: this.uAO.iP, ex: { value: 1 }, time: { value: 0 }, night: { value: 0 }, hurt: { value: 0 }, px: { value: new THREE.Vector2() } };
    this.mF = fsMat(`varying vec2 vUv; uniform sampler2D t, tB, tA; uniform float ex, time, night, hurt; uniform vec2 px; ${D}${HASH_GLSL}
      vec3 agx(vec3 v){ const mat3 A = mat3(0.842479062253094,0.0423282422610123,0.0423756549057051,0.0784335999999992,0.878468636469772,0.0784336,0.0792237451477643,0.0791661274605434,0.879142973793104);
        v = clamp((log2(max(A*v, vec3(1e-10))) + 12.47393) / (4.026069+12.47393), 0.0, 1.0); vec3 x2=v*v, x4=x2*x2; return 15.5*x4*x2 - 40.14*x4*v + 31.96*x4 - 6.868*x2*v + 0.4298*x2 + 0.1191*v - 0.00232; }
      vec3 agxInv(vec3 v){ const mat3 A = mat3(1.19687900512017,-0.0528968517574562,-0.0529716355144438,-0.0980208811401368,1.15190312990417,-0.0980434501171241,-0.0990297440797205,-0.0989611768448433,1.15107367264116); return A*v; }
      void main(){ vec3 c = texture2D(t, vUv).rgb; if (!(c.r + c.g + c.b >= 0.0)) c = vec3(0.0); float z = -vpos(vUv).z;
        float ao = mix(texture2D(tA, vUv).r, 1.0, smoothstep(60.0, 170.0, z)); float lum = dot(c, vec3(0.2126,0.7152,0.0722)) * ex; c *= mix(ao, 1.0, smoothstep(0.7, 2.5, lum) * 0.8);
        vec3 b = texture2D(tB, vUv).rgb; c = mix(c, b, 0.055) + max(b - 0.9 / ex, 0.0) * 0.10;
        vec2 q = vUv - 0.5; c *= ex * (1.0 - dot(q,q) * 0.85);
        c = agx(c); float l = dot(c, vec3(0.2126,0.7152,0.0722));
        c = max(c, 0.0); c = mix(c * c * (3.0 - 2.0 * c), pow(c, vec3(1.5)) * 1.26, 0.45); c = max(c - 0.012, 0.0) * 1.02; l = dot(c, vec3(0.2126,0.7152,0.0722)); c = l + (c - l) * mix(1.06, 0.80, night);
        c = max(agxInv(c), 0.0); // display-referred, already sRGB-encoded by the AgX curve
        c *= mix(vec3(0.955,0.995,1.02), vec3(1.025,1.0,0.955), smoothstep(0.12, 0.75, l)); // cool shadows, faintly warm lights
        c = mix(c, vec3(l*0.8,l*0.12,l*0.08), hurt * smoothstep(0.1, 0.6, dot(q,q)*1.6));
        float g = hash12(gl_FragCoord.xy + fract(time)*vec2(913.0, 517.0)) - 0.5; c += g * mix(0.034, 0.05, night) * (1.0 - 0.6*l);
        gl_FragColor = vec4(c, dot(c, vec3(0.299,0.587,0.114))); }`, this.uF);
    // light contrast-adaptive sharpen + FXAA-like edge smoothing for what MSAA cannot reach (specular, alpha test)
    this.uS = { t: { value: this.ldr.texture }, px: { value: new THREE.Vector2() } };
    this.mS = fsMat(`varying vec2 vUv; uniform sampler2D t; uniform vec2 px; void main(){ vec4 m = texture2D(t,vUv); float n = texture2D(t,vUv+vec2(0,px.y)).a, s = texture2D(t,vUv-vec2(0,px.y)).a, e = texture2D(t,vUv+vec2(px.x,0)).a, w = texture2D(t,vUv-vec2(px.x,0)).a;
      float mx = max(m.a,max(max(n,s),max(e,w))), mn = min(m.a,min(min(n,s),min(e,w))), r = mx-mn; vec3 c = m.rgb;
      if (r > max(0.07, mx*0.16)) { float nw = texture2D(t,vUv+vec2(-px.x,px.y)).a, ne = texture2D(t,vUv+px).a, sw = texture2D(t,vUv-px).a, se = texture2D(t,vUv+vec2(px.x,-px.y)).a; vec2 d = vec2(-((nw+ne)-(sw+se)), ((nw+sw)-(ne+se))); float rm = 1.0/(min(abs(d.x),abs(d.y))+max((nw+ne+sw+se)*0.03,0.008)); d = clamp(d*rm, -6.0, 6.0)*px;
        vec3 a = 0.5*(texture2D(t,vUv+d*(1.0/3.0-0.5)).rgb+texture2D(t,vUv+d*(2.0/3.0-0.5)).rgb); vec3 b = a*0.5+0.25*(texture2D(t,vUv-d*0.5).rgb+texture2D(t,vUv+d*0.5).rgb); float lb = dot(b,vec3(0.299,0.587,0.114)); c = (lb<mn||lb>mx)?a:b; }
      else { vec3 bl = 0.25*(texture2D(t,vUv+vec2(0,px.y)).rgb+texture2D(t,vUv-vec2(0,px.y)).rgb+texture2D(t,vUv+vec2(px.x,0)).rgb+texture2D(t,vUv-vec2(px.x,0)).rgb); c += (c-bl)*0.22; }
      gl_FragColor = vec4(c, 1.0); }`, this.uS);
  }
  dispose() { for (const t of [this.scene, this.ao, this.aoB, this.aoC, this.ldr, ...this.mips, ...this.ups]) t?.dispose(); this.scene.depthTexture.dispose(); for (const m of [this.mAO, this.mBl, this.mDn, this.mUp, this.mF, this.mS]) m.dispose(); }
  resize(w, h) {
    this.w = w; this.h = h; this.scene.setSize(w, h); this.ldr.setSize(w, h); const a = this.q.aoScale; this.ao.setSize(Math.ceil(w * a), Math.ceil(h * a)); this.aoB.setSize(Math.ceil(w * a), Math.ceil(h * a));
    let x = w, y = h; this.mips.forEach((m, i) => { x = Math.max(2, x >> 1); y = Math.max(2, y >> 1); m.setSize(x, y); if (this.ups[i]) this.ups[i].setSize(x, y); }); this.uF.px.value.set(1 / w, 1 / h); this.uS.px.value.set(1 / w, 1 / h);
  }
  render(cam, { exposure, time, night, hurt = 0 }) {
    const r = this.r; this.uAO.iP.value.copy(cam.projectionMatrixInverse); this.uAO.px.value.set(1 / this.ao.width, 1 / this.ao.height); this.uAO.pj.value = cam.projectionMatrix.elements[5] * .5;
    fsPass(r, this.mAO, this.ao); this.uBl.tA.value = this.ao.texture; this.uBl.dir.value.set(1 / this.ao.width, 0);
    this.aoC ||= this.ao.clone(); if (this.aoC.width !== this.ao.width || this.aoC.height !== this.ao.height) this.aoC.setSize(this.ao.width, this.ao.height);
    fsPass(r, this.mBl, this.aoC); this.uBl.tA.value = this.aoC.texture; this.uBl.dir.value.set(0, 1 / this.ao.height); fsPass(r, this.mBl, this.aoB);
    let src = this.scene; this.mips.forEach((m, i) => { this.uDn.t.value = src.texture; this.uDn.px.value.set(1 / src.width, 1 / src.height); this.uDn.first.value = i ? 0 : 1; fsPass(r, this.mDn, m); src = m; });
    let up = this.mips[5]; for (let i = 4; i >= 0; i--) { this.uUp.t.value = up.texture; this.uUp.b.value = this.mips[i].texture; this.uUp.px.value.set(1 / up.width, 1 / up.height); fsPass(r, this.mUp, this.ups[i]); up = this.ups[i]; }
    this.uF.tB.value = this.ups[0].texture; this.uF.ex.value = exposure; this.uF.time.value = time; this.uF.night.value = night; this.uF.hurt.value = hurt; fsPass(r, this.mF, this.ldr); fsPass(r, this.mS, null);
  }
}
