// Keyboard, mouse and pointer lock. Keys are KeyboardEvent.code so layouts do not move WASD around.
export const KEYS = {
  forward: ['KeyW', 'Move forward'], back: ['KeyS', 'Move back'], left: ['KeyA', 'Move left'], right: ['KeyD', 'Move right'],
  sprint: ['ShiftLeft', 'Sprint (hold)'], crouch: ['KeyC', 'Crouch and sneak'], jump: ['Space', 'Jump, or climb through a broken window'],
  interact: ['KeyE', 'Use, open, pick up, build (hold)'], reload: ['KeyR', 'Reload, or rotate a blueprint'], light: ['KeyF', 'Flashlight'],
  mode: ['KeyV', 'Fire mode'], ammo: ['KeyZ', 'Change ammunition'], hands: ['KeyX', 'Empty hands'], shoulder: ['KeyQ', 'Swap shoulder'], view: ['KeyT', 'First person or over the shoulder'],
  pack: ['Tab', 'Pack and crafting'], build: ['KeyB', 'Building plans'], map: ['KeyM', 'Map'], journal: ['KeyJ', 'Journal'], road: ['KeyK', 'Your road: rank, skills and what you know'],
  drop: ['KeyG', 'Put down what is on your shoulder, hold to throw it'],
  chat: ['Enter', 'Talk to other players'], demolish: ['Delete', 'Tear down what you are looking at'],
};
export const MOUSE_HELP = [['Left mouse', 'Fire, strike, eat, throw, hammer, place'], ['Right mouse', 'Aim, or cancel a blueprint'], ['Mouse wheel, 1 to 6', 'Choose from your belt'], ['Escape', 'Pause']];
const BY_CODE = Object.fromEntries(Object.entries(KEYS).map(([a, [c]]) => [c, a]));
BY_CODE.ShiftRight = 'sprint';

export class Input {
  constructor(canvas, { onAction, onLock, settings }) {
    Object.assign(this, { canvas, onAction, onLock, settings });
    this.down = new Set(); this.fire = false; this.aim = false; this.dx = 0; this.dy = 0;
    this.locked = false; this.enabled = false; this.free = false; // free = drive without a lock (automated tests)
    addEventListener('keydown', e => this._key(e, true)); addEventListener('keyup', e => this._key(e, false));
    addEventListener('blur', () => this.clear());
    document.addEventListener('visibilitychange', () => { if (document.hidden) this.clear(); });
    document.addEventListener('pointerlockchange', () => { this.locked = document.pointerLockElement === canvas; if (!this.locked) this.clear(); onLock(this.locked); });
    document.addEventListener('pointerlockerror', () => { console.warn('[input] pointer lock refused'); onLock(false, true); });
    addEventListener('mousemove', e => { if (this.active) { this.dx += e.movementX; this.dy += e.movementY; } });
    addEventListener('mousedown', e => { if (!this.active) return; if (e.button === 0) { this.fire = true; onAction('fire'); } if (e.button === 2) { this.aim = true; onAction('aim'); } });
    addEventListener('mouseup', e => { if (e.button === 0) this.fire = false; if (e.button === 2) this.aim = false; });
    addEventListener('wheel', e => { if (this.active) onAction('wheel', Math.sign(e.deltaY)); }, { passive: true });
    canvas.addEventListener('contextmenu', e => e.preventDefault());
  }
  get active() { return this.enabled && (this.locked || this.free); }
  clear() { this.down.clear(); this.fire = this.aim = false; this.dx = this.dy = 0; }
  _key(e, on) {
    const typing = /^(INPUT|TEXTAREA|SELECT)$/.test(e.target?.tagName || '') && e.target.type !== 'range' && e.target.type !== 'checkbox';
    const a = BY_CODE[e.code];
    if (!on) { if (a) this.down.delete(a); return; }
    if (typing || e.ctrlKey || e.metaKey || e.altKey) return;
    if (!e.repeat) {
      const digit = /^Digit([1-9])$/.exec(e.code), name = digit ? 'digit' : e.code === 'Escape' ? 'escape' : a;
      if (name && this.onAction(name, digit ? +digit[1] : undefined, e) === true) { e.preventDefault(); return; }
    }
    if (this.active && a) { this.down.add(a); e.preventDefault(); }
  }
  async lock() {
    if (this.free || this.locked) return;
    // The browser refuses a new lock for about a second after Escape; the UI then shows "click to resume".
    try { await this.canvas.requestPointerLock({ unadjustedMovement: true }); }
    catch (e) { if (e.name === 'NotSupportedError') { try { await this.canvas.requestPointerLock(); return; } catch (e2) { e = e2; } } console.warn('[input] lock:', e.name); this.onLock(false, true); }
  }
  unlock() { if (document.pointerLockElement) document.exitPointerLock(); }
  takeLook() { const r = [this.dx, this.dy]; this.dx = this.dy = 0; return r; }
  has(a) { return this.active && this.down.has(a); }
}
