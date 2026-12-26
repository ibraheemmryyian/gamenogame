import { RECIPES, render, impulse, rngOf } from './synth.js';
onmessage = ({ data: { names } }) => {
  for (const name of names) {
    if (name === 'ir') { const r = rngOf(5); for (const [n, a] of [['room', [.5, 4200, 10]], ['hall', [1.5, 3000, 16]], ['valley', [3.6, 1500, 9]]]) { const ch = impulse(r, ...a); postMessage({ name: `ir:${n}`, variant: 0, ch }, ch.map(c => c.buffer)); } continue; }
    RECIPES[name].forEach((_, v) => { const b = render(name, v); postMessage({ name, variant: v, ch: [b] }, [b.buffer]); });
  }
  postMessage({ done: true });
};
