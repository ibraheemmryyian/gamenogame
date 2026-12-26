// Item pictures. Rendered once from the real 3D models when they load; until then (or if one is missing) the name stands in.
import { ITEMS } from '../../../shared/items.js';
import { h } from './dom.js';
const urls = new Map(), waiting = new Set();
export function icon(id) {
  const box = h('span', { class: 'icon-wrap', style: { display: 'contents' } }); const put = () => box.replaceChildren(urls.has(id) ? h('img.icon', { src: urls.get(id), alt: '', draggable: 'false' }) : h('span.icon-text', { lang: 'en' }, ITEMS[id]?.name || id)); put();
  if (!urls.has(id)) { const w = new WeakRef(box); waiting.add(() => { const b = w.deref(); if (b) b.replaceChildren(h('img.icon', { src: urls.get(id), alt: '', draggable: 'false' })); }); waiting.size > 600 && waiting.clear(); } return box;
}
/** draw every item with three.js on its own small context; returns how many worked */
export async function renderIcons(THREE, assets, light = false) {
  const S = 144, cv = document.createElement('canvas'), R = new THREE.WebGLRenderer({ canvas: cv, alpha: true, antialias: true, preserveDrawingBuffer: true }); R.setSize(S, S, false); R.setClearColor(0, 0); R.toneMapping = THREE.ACESFilmicToneMapping; R.toneMappingExposure = 1.25;
  const scene = new THREE.Scene(), cam = new THREE.OrthographicCamera(-1, 1, 1, -1, .01, 50); scene.add(new THREE.HemisphereLight(0xeef2e6, 0x6b6a58, 2.6)); const sun = new THREE.DirectionalLight(0xfff4e0, 3.4); sun.position.set(-2, 4, 3); scene.add(sun); const rim = new THREE.DirectionalLight(0xdfe8ff, 1.6); rim.position.set(3, 1, -2); scene.add(rim);
  let ok = 0; const failed = [];
  for (const it of Object.values(ITEMS)) {
    try {
      if (assets.hasProp && !assets.hasProp(it.model)) throw new Error('no model'); const p = assets.prop(it.model), l = p?.lods?.[0]; if (!l) throw new Error('no model');
      const m = new THREE.Mesh(l.geometry, l.material), box = new THREE.Box3().setFromObject(m), c = box.getCenter(new THREE.Vector3()), s = box.getSize(new THREE.Vector3()); m.position.sub(c); const g = new THREE.Group(); g.add(m);
      // lay the longest side across the square, seen slightly from above
      if (s.y >= s.x && s.y >= s.z) g.rotation.set(.12, .5, s.y > 2.2 * Math.max(s.x, s.z) ? -Math.PI / 4 : -.12); else { g.rotation.order = 'ZXY'; g.rotation.set(.42, s.z > s.x ? Math.PI / 2 - .22 : -.22, .5 * (Math.max(s.x, s.z) > 2.2 * s.y ? 1.35 : .1)); }
      scene.add(g); g.updateMatrixWorld(true); const b = new THREE.Box3().setFromObject(g, true), e = Math.max(b.max.x - b.min.x, b.max.y - b.min.y) * .53, mx = (b.max.x + b.min.x) / 2, my = (b.max.y + b.min.y) / 2; Object.assign(cam, { left: mx - e, right: mx + e, top: my + e, bottom: my - e }); cam.position.z = b.max.z + 1; cam.far = b.max.z - b.min.z + 3; cam.updateProjectionMatrix();
      R.render(scene, cam); scene.remove(g); urls.set(it.id, cv.toDataURL('image/png')); ok++;
    } catch (e) { failed.push(`${it.id} (${e.message})`); }
    if (ok % 6 === 5) await new Promise(r => setTimeout(r));
  }
  R.dispose(); R.forceContextLoss(); if (failed.length) console.warn('[icons] no picture for', failed.join(', ')); for (const f of waiting) f(); waiting.clear(); return ok;
}
