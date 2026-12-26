// One-step hosting: gets the game ready on this PC (packages, models, client build, settings file), then starts the server.
//   Windows: double-click host-server.bat     Anywhere: npm run host
import { spawnSync, spawn } from 'node:child_process'; import fs from 'node:fs'; import path from 'node:path'; import { fileURLToPath, pathToFileURL } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
const newest = dir => { let t = 0; if (!fs.existsSync(dir)) return 0; for (const e of fs.readdirSync(dir, { withFileTypes: true })) { const p = path.join(dir, e.name); t = Math.max(t, e.isDirectory() ? newest(p) : fs.statSync(p).mtimeMs); } return t; };

/** what this folder has, as plain facts */
export function look(root = ROOT) {
  const dist = path.join(root, 'dist', 'index.html');
  return { modules: fs.existsSync(path.join(root, 'node_modules', 'ws')), assets: fs.existsSync(path.join(root, 'client', 'public', 'assets')), built: fs.existsSync(dist) ? fs.statSync(dist).mtimeMs : 0, source: Math.max(newest(path.join(root, 'client', 'src')), newest(path.join(root, 'shared')), fs.existsSync(path.join(root, 'client', 'index.html')) ? fs.statSync(path.join(root, 'client', 'index.html')).mtimeMs : 0), config: fs.existsSync(path.join(root, 'hush.config.json')) };
}
/** the steps still needed, in order */
export function plan(s) {
  const steps = [];
  if (!s.modules) steps.push({ say: 'Installing the packages the game needs (once, a minute or two)', npm: ['ci', '--no-audit', '--no-fund'] });
  if (!s.assets) steps.push({ say: 'Downloading and preparing models and textures (once, can take several minutes)', npm: ['run', 'assets'] });
  if (!s.built || s.source > s.built) steps.push({ say: s.built ? 'The game changed since the last build: building the browser client again' : 'Building the browser client', npm: ['run', 'build'] });
  if (!s.config) steps.push({ say: 'Creating hush.config.json with the default settings. Open it in Notepad to set a name or password.', copy: ['hush.config.example.json', 'hush.config.json'] });
  return steps;
}
export function checkNode(v = process.versions.node) { const major = +v.split('.')[0]; return major >= 22 ? null : `This needs Node.js 22 or newer, and this PC has ${v}. Get the LTS installer from https://nodejs.org and run this again.`; }

if (process.argv[1] && import.meta.url === pathToFileURL(path.resolve(process.argv[1])).href) {
  const fail = t => { console.error(`\n[host] ${t}\n`); process.exit(1); }, old = checkNode(); if (old) fail(old);
  for (const st of plan(look())) {
    console.log(`\n[host] ${st.say}`);
    if (st.copy) { fs.copyFileSync(path.join(ROOT, st.copy[0]), path.join(ROOT, st.copy[1])); continue; }
    const r = spawnSync(process.platform === 'win32' ? 'npm.cmd' : 'npm', st.npm, { cwd: ROOT, stdio: 'inherit', shell: process.platform === 'win32' });
    if (r.status !== 0) fail(`"npm ${st.npm.join(' ')}" did not finish (${r.error ? r.error.message : `exit code ${r.status}`}). Read the lines above for the reason, fix it, and run this again.`);
  }
  console.log('\n[host] Starting the server. Leave this window open while people play. Press Ctrl+C to save and stop.\n');
  const child = spawn(process.execPath, [path.join(ROOT, 'server', 'index.js'), ...process.argv.slice(2)], { cwd: ROOT, stdio: 'inherit' });
  for (const s of ['SIGINT', 'SIGTERM', 'SIGBREAK']) process.on(s, () => {}); // the server hears Ctrl+C itself and saves before it exits
  child.on('exit', code => process.exit(code ?? 0));
}
