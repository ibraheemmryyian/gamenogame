// Asset viewer. window.show(opts) renders one frame. Driven by tools/viewer/shot.mjs or by hand.
import * as THREE from 'three';
import { loadAssets } from '/client/src/assets.js';
const renderer = new THREE.WebGLRenderer({ antialias: true, preserveDrawingBuffer: true }); document.body.append(renderer.domElement);
renderer.toneMapping = THREE.ACESFilmicToneMapping; renderer.toneMappingExposure = .95; renderer.shadowMap.enabled = true; renderer.shadowMap.type = THREE.PCFShadowMap;
const t0 = performance.now(), A = await loadAssets(renderer, () => {}); window.loadMs = performance.now() - t0; window.A = A; window.THREE = THREE;
const scene = new THREE.Scene(), cam = new THREE.PerspectiveCamera(40, 1, .02, 400), pm = new THREE.PMREMGenerator(renderer), sun = new THREE.DirectionalLight(0xfff1dd, 2.4);
const H = A.humans, env = {}; for (const k in A.hdri) env[k] = pm.fromEquirectangular(A.hdri[k]).texture;
sun.castShadow = true; sun.shadow.mapSize.set(2048, 2048); sun.shadow.bias = -.0004; sun.shadow.normalBias = .02; Object.assign(sun.shadow.camera, { left: -8, right: 8, top: 8, bottom: -8, far: 60 }); scene.add(sun, sun.target);
const ground = new THREE.Mesh(new THREE.PlaneGeometry(400, 400).rotateX(-Math.PI / 2), new THREE.MeshStandardMaterial({ color: 0x77756f, roughness: .95 })); ground.receiveShadow = true; scene.add(ground);
{ const t = A.tex('asphalt'); if (t.normalMap) { const uv = ground.geometry.attributes.uv; for (let i = 0; i < uv.count; i++) uv.setXY(i, uv.getX(i) * 130, uv.getY(i) * 130); Object.assign(ground.material, { map: t.map, normalMap: t.normalMap, roughnessMap: t.arm, color: new THREE.Color(1, 1, 1) }); } }
const group = new THREE.Group(); scene.add(group);
const GL = `attribute vec4 skinIndex; attribute vec4 skinWeight; uniform highp sampler2D boneT; uniform float row;
mat4 bM(float b){int x=int(b)*3,y=int(row+.5);vec4 a=texelFetch(boneT,ivec2(x,y),0),c=texelFetch(boneT,ivec2(x+1,y),0),d=texelFetch(boneT,ivec2(x+2,y),0);return transpose(mat4(a,c,d,vec4(0.,0.,0.,1.)));}
mat4 sk(){return bM(skinIndex.x)*skinWeight.x+bM(skinIndex.y)*skinWeight.y+bM(skinIndex.z)*skinWeight.z+bM(skinIndex.w)*skinWeight.w;}\n`;
const skin = (m, row) => { const hook = s => { s.uniforms.boneT = { value: H.boneTex }; s.uniforms.row = { value: row }; s.vertexShader = GL + s.vertexShader.replace('#include <beginnormal_vertex>', 'mat4 SK=sk(); vec3 objectNormal=mat3(SK)*normal;').replace('#include <begin_vertex>', '#ifndef USE_SKX\nmat4 SKp=sk();\n#endif\nvec3 transformed=(SKp*vec4(position,1.)).xyz;'); }; const c = m.clone(); c.onBeforeCompile = hook; c.customProgramCacheKey = () => 'sk'; const d = new THREE.MeshDepthMaterial({ depthPacking: THREE.RGBADepthPacking, map: m.map, alphaTest: .42 }); d.onBeforeCompile = hook; return [c, d]; };
export const boneAt = (row, b) => { const d = H.boneTex.image.data, w = H.boneTex.image.width * 4, o = row * w + b * 12; return new THREE.Matrix4().set(...d.slice(o, o + 12), 0, 0, 0, 1); };
window.show = o => {
  group.clear(); ground.visible = o.ground !== false; renderer.setSize(o.w || 1280, o.h || 720); renderer.setPixelRatio(1);
  cam.fov = o.fov || 40; cam.aspect = (o.w || 1280) / (o.h || 720); cam.position.set(...o.cam); cam.lookAt(...o.look); cam.updateProjectionMatrix();
  const sky = o.sky || 'day'; if (env[sky]) { scene.environment = env[sky]; scene.background = o.bg ? new THREE.Color(o.bg) : A.hdri[sky]; scene.environmentIntensity = o.env ?? .9; } else { scene.background = new THREE.Color(0x8c9196); if (!scene.getObjectByName('hemi')) { const h = new THREE.HemisphereLight(0xdfe8f2, 0x55504a, 2.2); h.name = 'hemi'; scene.add(h); } }
  sun.intensity = o.sun ?? 1.6; const L = o.look; sun.target.position.set(...L); sun.position.set(L[0] + 6, L[1] + 14, L[2] + 9);
  for (const it of o.items) {
    if (it.human !== undefined) {
      const v = typeof it.human === 'string' ? H.variants.find(v => v.id === it.human) : H.variants[it.human % H.variants.length], l = v.lods[it.lod || 0], g = new THREE.Group(); let row = 0;
      if (it.clip && H.boneTex) { const c = H.clips[it.clip]; row = c.row + Math.floor((it.t || 0) * (c.frames - 1)); const [m, d] = skin(v.material, row), M = new THREE.Mesh(l.geometry, m); M.customDepthMaterial = d; M.frustumCulled = false; g.add(M); if (it.held) { const p = A.prop(it.held), h = new THREE.Mesh(p.lods[0].geometry, p.lods[0].material); h.matrixAutoUpdate = false; h.matrix.copy(boneAt(row, H.hand.bone)).multiply(new THREE.Matrix4().fromArray(H.hand.grip)); h.castShadow = true; g.add(h); } } else g.add(new THREE.Mesh(l.geometry, v.material));
      g.position.set(...(it.at || [0, 0, 0])); g.rotation.y = it.rot || 0; g.scale.setScalar(it.scale || v.scale || 1); g.children.forEach(m => { m.castShadow = m.receiveShadow = true; if (o.wire) m.material.wireframe = true; }); group.add(g);
    } else {
      const p = A.prop(it.prop), l = p.lods[Math.min(it.lod || 0, p.lods.length - 1)], m = new THREE.Mesh(l.geometry, l.material); m.castShadow = m.receiveShadow = true; m.position.set(...(it.at || [0, 0, 0])); m.rotation.set(it.rx || 0, it.rot || 0, 0); m.scale.setScalar(it.scale || 1); group.add(m);
    }
  }
  renderer.render(scene, cam); return { calls: renderer.info.render.calls, tris: renderer.info.render.triangles, tex: renderer.info.memory.textures };
};
window.ready = true;
