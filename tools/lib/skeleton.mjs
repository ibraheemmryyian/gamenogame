// The one skeleton every human shares, how MakeHuman bones collapse into it, and the CMU joints that drive it.
const side = (S, L) => [
  ['clavicle' + S, 'chest', `clavicle.${L}`, [`clavicle.${L}`, `shoulder01.${L}`]],
  ['arm' + S, 'clavicle' + S, `upperarm01.${L}`, [`upperarm01.${L}`]],
  ['armTwist' + S, 'arm' + S, `upperarm02.${L}`, [`upperarm02.${L}`]],
  ['forearm' + S, 'arm' + S, `lowerarm01.${L}`, [`lowerarm01.${L}`]],
  ['foreTwist' + S, 'forearm' + S, `lowerarm02.${L}`, [`lowerarm02.${L}`]],
  ['hand' + S, 'forearm' + S, `wrist.${L}`, [`wrist.${L}`, /^metacarpal/]],
  ['fingers' + S, 'hand' + S, `finger3-1.${L}`, [/^finger[2-5]-1/]],
  ['fingertips' + S, 'fingers' + S, `finger3-2.${L}`, [/^finger[2-5]-[23]/]],
  ['thumb' + S, 'hand' + S, `finger1-2.${L}`, [/^finger1-/]],
];
const leg = (S, L) => [
  ['thigh' + S, 'hips', `upperleg01.${L}`, [`upperleg01.${L}`, `upperleg02.${L}`]],
  ['shin' + S, 'thigh' + S, `lowerleg01.${L}`, [`lowerleg01.${L}`, `lowerleg02.${L}`]],
  ['foot' + S, 'shin' + S, `foot.${L}`, [`foot.${L}`]],
  ['toes' + S, 'foot' + S, `toe2-1.${L}`, [/^toe/]],
];
// [name, parent, MakeHuman bone whose head is the pivot, MakeHuman bones merged into it]
export const BONES = [
  ['hips', null, 'spine05', ['root', 'pelvis.L', 'pelvis.R', 'spine05']],
  ['spine', 'hips', 'spine04', ['spine04']],
  ['spine1', 'spine', 'spine03', ['spine03', 'spine02']],
  ['chest', 'spine1', 'spine01', ['spine01', /^breast/]],
  ['neck', 'chest', 'neck01', ['neck01', 'neck02']],
  ['head', 'neck', 'neck03', ['neck03', 'head', /./]],
  ['jaw', 'head', 'jaw', ['jaw', /^tongue/, 'oris04.L', 'oris04.R', 'oris03.L', 'oris03.R', 'oris06', 'oris05', 'oris06.L', 'oris06.R', 'oris07.L', 'oris07.R', 'oris01', 'oris02']],
  ...side('L', 'L'), ...side('R', 'R'), ...leg('L', 'L'), ...leg('R', 'R'),
];
export const NAMES = BONES.map(b => b[0]), IDX = Object.fromEntries(NAMES.map((n, i) => [n, i]));
export const PARENT = BONES.map(b => b[1] === null ? -1 : IDX[b[1]]);
const cache = new Map();
export function mapMhBone(name) {
  if (cache.has(name)) return cache.get(name);
  const S = name.endsWith('.R') ? 'R' : name.endsWith('.L') ? 'L' : '';
  let hit = -1;
  for (let i = 0; i < BONES.length && hit < 0; i++) if (BONES[i][3].includes(name)) hit = i;
  for (let i = 0; i < BONES.length && hit < 0; i++) {
    const n = BONES[i][0], sided = /[LR]$/.test(n) && n !== 'L';
    if (sided && n.at(-1) !== S) continue;
    if (BONES[i][3].some(r => r instanceof RegExp && String(r) !== '/./' && r.test(name))) hit = i;
  }
  if (hit < 0) hit = IDX.head; // every remaining MakeHuman bone is a face bone
  cache.set(name, hit); return hit;
}
