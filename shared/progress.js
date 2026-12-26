// What a survivor keeps between lives. Knowledge (recipes learned from schematics) is kept whole. Skills grow with use and
// lose half on death. None of it touches damage, health, speed or noise, so a veteran and a fresh arrival meet as equals in a fight:
// the veteran is only better at finding, making and mending things.
export const SKILLS = {
  scav: { name: 'Scavenging', does: 'Now and then you find a little extra when you search', per: 'search' },
  craft: { name: 'Crafting', does: 'You make and mend things faster, and repairs go further', per: 'make' },
  med: { name: 'Field medicine', does: 'Treatment works better and takes less time', per: 'treat' },
};
/** experience needed for each level; level 5 is the top */
export const LEVELS = [0, 40, 120, 260, 480, 800];
export const MAX_LEVEL = LEVELS.length - 1;
export const levelOf = xp => { let l = 0; while (l < MAX_LEVEL && xp >= LEVELS[l + 1]) l++; return l; };
/** 0..1 towards the next level (1 at the top) */
export const toNext = xp => { const l = levelOf(xp); return l >= MAX_LEVEL ? 1 : (xp - LEVELS[l]) / (LEVELS[l + 1] - LEVELS[l]); };
/** share of skill experience kept when you die */
export const KEEP_ON_DEATH = .5;
// what each level does
export const scavExtra = l => l * .05;                 // chance of a bonus common find per search
export const craftTime = l => 1 - l * .06;             // craft and repair time factor
export const repairBonus = l => l * 5;                 // extra condition per repair kit
export const medHeal = l => 1 + l * .08;               // healing factor
export const medTime = l => 1 - l * .05;               // treatment time factor

// ---- the road: a survivor's progress, never lost. Each stage is a step further from the coast road towards downtown.
// A milestone tests the survivor's record; finishing every milestone of a stage raises the rank. Ranks only add plain survival kit
// to a fresh start (never a weapon), and a name others see.
const M = (id, text, test, goal) => ({ id, text, test, goal });
export const STAGES = [
  { rank: 'Drifter', about: 'Fresh off the coast road with a knife and a torch.', kit: [], milestones: [] },
  { rank: 'Scavenger', about: 'Living off the suburbs and the roadside.', kit: [['bandage', 1], ['beans', 1]], milestones: [
    M('search10', 'Search 10 places', r => r.searched >= 10, 10), M('make1', 'Make something', r => r.made >= 1, 1), M('day1', 'Live through a whole day', r => r.bestDays >= 1, 1)] },
  { rank: 'Settler', about: 'A bed, a bench and walls of your own.', kit: [['hammer', 1], ['nails', 20]], milestones: [
    M('bed', 'Build a bed or a shelter', r => r.built.includes('spawn'), 1), M('bench', 'Build a workbench', r => r.built.includes('bench'), 1), M('wall', 'Raise a wall', r => r.built.includes('wall'), 1), M('make15', 'Make 15 things', r => r.made >= 15, 15)] },
  { rank: 'Outfitter', about: 'Mending your own gear and learning from what others left.', kit: [['cloth', 4], ['painkillers', 1]], milestones: [
    M('learn1', 'Learn a schematic', r => r.learned >= 1, 1), M('mend', 'Mend a weapon', r => r.mended >= 1, 1), M('rare', 'Find something rare', r => r.rare >= 1, 1), M('day3', 'Live through three days in one life', r => r.bestDays >= 3, 3)] },
  { rank: 'Downtown runner', about: 'In and out of the towers, where the good things and the most dead are.', kit: [['noisemaker', 1], ['water', 1]], milestones: [
    M('dt10', 'Search 10 places downtown', r => r.downtown >= 10, 10), M('floor10', 'Climb to the 10th storey of a tower', r => r.floor >= 10, 10), M('rare5', 'Find 5 rare things', r => r.rare >= 5, 5)] },
  { rank: 'Veteran', about: 'Known on every road. Nothing left to prove but staying alive.', kit: [['duct_tape', 1], ['jerky', 2]], milestones: [
    M('checkpoint', 'Search the Checkpoint', r => r.military >= 1, 1), M('floor25', 'Climb to the 25th storey', r => r.floor >= 25, 25), M('learnall', 'Learn every schematic', (r, known, all) => known >= all, 4), M('day7', 'Live through a week in one life', r => r.bestDays >= 7, 7)] },
];
/** the number a milestone counts, for a progress bar */
export const COUNTS = { search10: 'searched', make1: 'made', day1: 'bestDays', make15: 'made', learn1: 'learned', mend: 'mended', rare: 'rare', day3: 'bestDays', dt10: 'downtown', floor10: 'floor', rare5: 'rare', checkpoint: 'military', floor25: 'floor', learnall: 'learned', day7: 'bestDays' };
/** rank index: stages whose milestones are all in `done`, counted from the start without gaps */
export function rankOf(done) { let k = 0; while (k + 1 < STAGES.length && STAGES[k + 1].milestones.every(m => done.includes(m.id))) k++; return k; }
/** the kit a fresh start gets at this rank: everything earned on the way */
export const kitFor = rank => STAGES.slice(1, rank + 1).flatMap(s => s.kit);
export const freshRecord = () => ({ deaths: 0, bestDays: 0, totalDays: 0, searched: 0, made: 0, mended: 0, learned: 0, rare: 0, downtown: 0, military: 0, floor: 0, built: [], done: [] });
export const freshProgress = () => ({ known: [], skills: { scav: 0, craft: 0, med: 0 }, record: freshRecord() });
