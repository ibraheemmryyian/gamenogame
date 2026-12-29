// Callings: at each new rank on the road a survivor picks one of two things to be better at, for good. Like the rest
// of progression they only touch finding, making, mending and treating, so veterans and newcomers still fight as equals.
export const CALLINGS = [
  [{ id: 'eye', name: 'Sharp eye', does: 'You find a little extra more often' }, { id: 'hands', name: 'Quick hands', does: 'You make and mend a fifth faster' }],
  [{ id: 'mender', name: 'Mender', does: 'Repair kits go much further' }, { id: 'medic', name: 'Field medic', does: 'Your treatment heals more' }],
  [{ id: 'thrift', name: 'Thrifty', does: 'Sometimes a craft gives one of its materials back' }, { id: 'steady', name: 'Steady hands', does: 'You treat wounds much faster' }],
  [{ id: 'double', name: 'Double up', does: 'Sometimes you make one more than you meant to' }, { id: 'scrounger', name: 'Scrounger', does: 'Cars and shelves give up even more' }],
  [{ id: 'teacher', name: 'Teacher', does: 'You learn twice as fast from everything you do' }, { id: 'quartermaster', name: 'Quartermaster', does: 'Haven gives you double rations' }],
];
export const has = (p, id) => !!p.record?.calls?.includes(id);
/** how many picks a survivor of this rank still has to make, and the pair for the next one */
export const pending = (p, rank) => { const taken = p.record?.calls?.length || 0; return taken < Math.min(rank, CALLINGS.length) ? CALLINGS[taken] : null; };
