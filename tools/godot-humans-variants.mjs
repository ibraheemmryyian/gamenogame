// The Godot client's stand-in people (tools/build-godot-humans.mjs): body shape from MakeHuman sliders, clothing
// painted on. Colours are linear RGB. Garment kinds: tshirt shirt sweater jacket coat scrubs gown trousers jeans cargo
// shorts boots shoes vest hivis cap helmet beanie hair. Later garments lie over earlier ones.
const cau = { caucasian: .9, african: .05, asian: .05 }, afr = { african: .9, caucasian: .1 }, asi = { asian: .9, caucasian: .1 };
const gaunt = k => ({ 'cheek/l-cheek-volume-decr': k, 'cheek/r-cheek-volume-decr': k, 'cheek/l-cheek-inner-decr': k * .6, 'cheek/r-cheek-inner-decr': k * .6, 'eyes/l-eye-push2-in': k * .5, 'eyes/r-eye-push2-in': k * .5, 'eyes/l-eye-bag-incr': k * .7, 'eyes/r-eye-bag-incr': k * .7, 'head/head-fat-decr': k * .5, 'forehead/forehead-temple-decr': k * .6, 'neck/neck-scale-horiz-decr': k * .3, 'mouth/mouth-lowerlip-volume-decr': k * .5, 'mouth/mouth-upperlip-volume-decr': k * .5 });
const T = { pale: [.5, .34, .26], fair: [.44, .29, .21], tan: [.34, .21, .13], brown: [.19, .11, .065], dark: [.1, .058, .036], olive: [.37, .25, .16] };
const Z = o => ({ kind: 'zombie', gore: .5, ...o }), S = o => ({ kind: 'survivor', grime: .35, ...o });
const WOOD = [[.16, .17, .1], [.08, .09, .05], [.24, .2, .13], [.13, .12, .08]];
export const LITE = [
  S({ id: 's_m1', sex: 'm', seed: 104, tone: T.fair, stubble: .6, height: 1.8, shape: { race: cau, old: .4, muscle: .6, weight: .48, details: { 'nose/nose-hump-incr': .4, 'head/head-square': .4 } },
    clothes: [{ k: 'jeans', c: [.05, .07, .12] }, { k: 'jacket', c: [.2, .14, .08] }, { k: 'boots', c: [.12, .08, .05] }, { k: 'hair', c: [.09, .06, .04] }, { k: 'beanie', c: [.14, .17, .12] }] }),
  S({ id: 's_m2', sex: 'm', seed: 111, tone: T.brown, height: 1.83, shape: { race: afr, old: .35, muscle: .7, weight: .5, details: { 'head/head-oval': .3 } },
    clothes: [{ k: 'cargo', c: [.15, .13, .09] }, { k: 'sweater', c: [.16, .18, .12] }, { k: 'boots', c: [.06, .05, .04] }, { k: 'hair', c: [.02, .015, .01], th: .006 }] }),
  S({ id: 's_m3', sex: 'm', seed: 125, tone: T.fair, stubble: .8, grime: .6, height: 1.84, shape: { race: cau, old: .3, muscle: .8, weight: .55, details: { 'nose/nose-width1-incr': .4, 'head/head-rectangular': .5 } },
    clothes: [{ k: 'cargo', c: [.14, .14, .08], camo: WOOD }, { k: 'shirt', c: [.18, .16, .1] }, { k: 'vest', c: [.2, .19, .1] }, { k: 'boots', c: [.06, .05, .04] }, { k: 'hair', c: [.05, .035, .02], th: .005 }, { k: 'cap', c: [.12, .13, .07] }] }),
  S({ id: 's_f1', sex: 'f', seed: 132, tone: T.pale, height: 1.68, eye: [.25, .35, .4], shape: { race: cau, old: .15, muscle: .55, weight: .42, details: {} },
    clothes: [{ k: 'jeans', c: [.07, .09, .16] }, { k: 'sweater', c: [.3, .12, .1] }, { k: 'boots', c: [.14, .09, .05] }, { k: 'hair', c: [.25, .14, .06], long: true, th: .011 }] }),
  S({ id: 's_f2', sex: 'f', seed: 146, tone: T.olive, height: 1.64, shape: { race: asi, old: .4, muscle: .5, weight: .48, details: {} },
    clothes: [{ k: 'trousers', c: [.1, .1, .11] }, { k: 'jacket', c: [.11, .16, .2] }, { k: 'shoes', c: [.06, .05, .045] }, { k: 'hair', c: [.02, .015, .012], long: true, th: .014 }] }),
  Z({ id: 'z_civ_m1', sex: 'm', seed: 5, tone: T.fair, height: 1.78, gore: .45, shape: { race: cau, old: .5, muscle: .45, weight: .4, details: gaunt(.8) },
    clothes: [{ k: 'jeans', c: [.08, .09, .12] }, { k: 'tshirt', c: [.35, .33, .3] }, { k: 'shoes', c: [.12, .12, .12] }, { k: 'hair', c: [.1, .08, .06], th: .006 }] }),
  Z({ id: 'z_civ_f1', sex: 'f', seed: 12, tone: T.pale, height: 1.66, gore: .6, dead: [.60, .61, .54], shape: { race: cau, old: .1, muscle: .4, weight: .38, details: gaunt(.7) },
    clothes: [{ k: 'jeans', c: [.12, .1, .09] }, { k: 'sweater', c: [.22, .2, .17] }, { k: 'shoes', c: [.1, .08, .07] }, { k: 'hair', c: [.25, .16, .09], long: true, th: .01 }] }),
  Z({ id: 'z_civ_m2', sex: 'm', seed: 23, tone: T.pale, height: 1.74, gore: .35, dead: [.58, .57, .50], shape: { race: cau, old: .85, muscle: .35, weight: .78, details: gaunt(.35) },
    clothes: [{ k: 'trousers', c: [.13, .12, .1] }, { k: 'shirt', c: [.3, .3, .34] }, { k: 'shoes', c: [.09, .06, .04] }, { k: 'hair', c: [.38, .36, .33], th: .005, bald: .55 }] }),
  Z({ id: 'z_civ_f2', sex: 'f', seed: 31, tone: T.brown, height: 1.65, gore: .55, dead: [.40, .39, .35], shape: { race: afr, old: .4, muscle: .45, weight: .6, details: gaunt(.5) },
    clothes: [{ k: 'jeans', c: [.04, .05, .09] }, { k: 'sweater', c: [.45, .37, .24] }, { k: 'shoes', c: [.25, .22, .2] }, { k: 'hair', c: [.02, .015, .01], th: .012 }] }),
  Z({ id: 'z_office_m', sex: 'm', seed: 44, tone: T.olive, height: 1.73, gore: .55, dead: [.60, .60, .48], shape: { race: asi, old: .35, muscle: .4, weight: .45, details: gaunt(.7) },
    clothes: [{ k: 'trousers', c: [.04, .045, .06], belt: .6 }, { k: 'shirt', c: [.55, .56, .58] }, { k: 'coat', c: [.05, .055, .07], hem: -.2 }, { k: 'shoes', c: [.03, .025, .02] }, { k: 'hair', c: [.02, .02, .018], th: .006 }] }),
  Z({ id: 'z_patient_m', sex: 'm', seed: 52, tone: T.pale, height: 1.76, gore: .3, dead: [.68, .68, .62], shape: { race: cau, old: .7, muscle: .25, weight: .15, details: gaunt(1) },
    clothes: [{ k: 'trousers', c: [.36, .48, .5], belt: 0 }, { k: 'gown', c: [.38, .5, .52] }, { k: 'hair', c: [.3, .28, .26], th: .004, bald: .45 }] }),
  Z({ id: 'z_nurse_f', sex: 'f', seed: 61, tone: T.olive, height: 1.63, gore: .7, dead: [.63, .63, .55], shape: { race: asi, old: .2, muscle: .4, weight: .42, details: gaunt(.7) },
    clothes: [{ k: 'trousers', c: [.04, .16, .18], belt: 0 }, { k: 'scrubs', c: [.04, .17, .19] }, { k: 'shoes', c: [.5, .5, .5] }, { k: 'hair', c: [.03, .02, .018], long: true, th: .009 }] }),
  Z({ id: 'z_worker_m', sex: 'm', seed: 73, tone: T.dark, height: 1.82, gore: .4, dead: [.40, .39, .34], shape: { race: afr, old: .4, muscle: .75, weight: .55, details: gaunt(.5) },
    clothes: [{ k: 'cargo', c: [.2, .18, .13] }, { k: 'tshirt', c: [.1, .1, .1] }, { k: 'hivis', c: [.55, .6, .02] }, { k: 'boots', c: [.15, .1, .05] }, { k: 'helmet', c: [.6, .45, .02] }] }),
  Z({ id: 'z_police_m', sex: 'm', seed: 88, tone: T.fair, height: 1.83, gore: .5, shape: { race: cau, old: .3, muscle: .65, weight: .5, details: gaunt(.6) },
    clothes: [{ k: 'trousers', c: [.04, .045, .07] }, { k: 'shirt', c: [.08, .11, .2] }, { k: 'vest', c: [.03, .03, .035] }, { k: 'boots', c: [.02, .02, .02] }, { k: 'hair', c: [.12, .08, .05], th: .005 }] }),
  Z({ id: 'z_soldier_m', sex: 'm', seed: 97, tone: T.tan, height: 1.81, gore: .4, shape: { race: cau, old: .2, muscle: .75, weight: .48, details: gaunt(.6) },
    clothes: [{ k: 'cargo', c: [.14, .14, .08], camo: WOOD }, { k: 'shirt', c: [.14, .14, .08], camo: WOOD }, { k: 'vest', c: [.16, .15, .08] }, { k: 'boots', c: [.05, .04, .03] }, { k: 'helmet', c: [.12, .13, .07], net: true }] }),
];
