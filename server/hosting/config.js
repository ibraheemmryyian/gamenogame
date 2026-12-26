// Server settings for hosting: hush.config.json in the game folder, then environment variables, then defaults.
// Every field is optional. See docs/hosting.md for what each one does.
import fs from 'node:fs'; import path from 'node:path';

export const DEFAULTS = Object.freeze({ name: 'HUSH server', motd: '', port: 3000, maxPlayers: 16, password: '', public: false, registry: '', saveDir: '', seed: null });
const ENV = { name: 'HUSH_NAME', motd: 'HUSH_MOTD', port: 'PORT', maxPlayers: 'HUSH_MAX_PLAYERS', password: 'HUSH_PASSWORD', public: 'HUSH_PUBLIC', registry: 'HUSH_REGISTRY', saveDir: 'SAVE_DIR', seed: 'SEED' };
const clean = (s, n) => String(s).replace(/[\u0000-\u001f\u007f<>]/g, '').trim().slice(0, n);

/** turns raw values (from JSON or the environment) into checked settings; throws a sentence a host can act on */
export function normalize(raw, where = 'settings') {
  const c = { ...DEFAULTS }, bad = (k, why) => { throw new Error(`${where}: "${k}" ${why}`); };
  for (const [k, v] of Object.entries(raw)) {
    if (v === undefined || v === null || v === '') continue;
    switch (k) {
      case 'name': c.name = clean(v, 40) || DEFAULTS.name; break;
      case 'motd': c.motd = clean(v, 200); break;
      case 'password': if (String(v).length > 64) bad(k, 'must be 64 characters or fewer'); c.password = String(v); break;
      case 'port': case 'maxPlayers': case 'seed': {
        const n = Number(v); if (!Number.isInteger(n)) bad(k, 'must be a whole number');
        if (k === 'port' && (n < 1 || n > 65535)) bad(k, 'must be between 1 and 65535');
        if (k === 'maxPlayers' && (n < 1 || n > 200)) bad(k, 'must be between 1 and 200');
        c[k] = n; break; }
      case 'public': { const s = String(v).toLowerCase(); if (v === true || ['true', '1', 'yes'].includes(s)) c.public = true; else if (v === false || ['false', '0', 'no'].includes(s)) c.public = false; else bad(k, 'must be true or false'); break; }
      case 'registry': { let u; try { u = new URL(String(v)); } catch { bad(k, 'must be a web address like https://list.example.com'); } if (u.protocol !== 'http:' && u.protocol !== 'https:') bad(k, 'must start with http:// or https://'); if (u.username || u.password) bad(k, 'must not contain a user name or password'); c.registry = u.origin; break; }
      case 'saveDir': c.saveDir = String(v); break;
      default: if (!k.startsWith('_')) bad(k, 'is not a setting this server knows (check the spelling)');
    }
  }
  if (c.public && !c.registry) throw new Error(`${where}: "public" is true but no "registry" address is set, so there is nowhere to list the server`);
  return c;
}

/** file values, overridden by environment variables. file: path to hush.config.json (missing is fine) */
export function loadConfig({ file, env = process.env } = {}) {
  let fromFile = {};
  if (file && fs.existsSync(file)) {
    let text = fs.readFileSync(file, 'utf8'); if (text.charCodeAt(0) === 0xfeff) text = text.slice(1); // Notepad adds a byte-order mark
    try { fromFile = JSON.parse(text); } catch (e) { throw new Error(`${path.basename(file)} is not valid JSON (${e.message}). Check for a missing comma or quote.`); }
    if (!fromFile || typeof fromFile !== 'object' || Array.isArray(fromFile)) throw new Error(`${path.basename(file)} must hold one { ... } object`);
  }
  const fromEnv = {}; for (const [k, e] of Object.entries(ENV)) if (env[e] !== undefined && env[e] !== '') fromEnv[k] = env[e];
  return normalize({ ...fromFile, ...fromEnv }, file && fs.existsSync(file) ? path.basename(file) : 'settings');
}
