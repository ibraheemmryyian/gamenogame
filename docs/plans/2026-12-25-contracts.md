# HUSH - design and contracts

Open-world co-op/PvP zombie survival in the browser. **Noise is the enemy.** Pillars: DayZ (open world, hostile
players), WWZ (swarms that pour and pile), The Forest 2 (blueprint + material base building), Kingdom Come
(witnessed crimes, reputation, retaliation), The Walking Dead (communities).

Realistic look, never blocky/low-poly/cartoon. Desaturated, overcast, cold, tense.

## Architecture
- `node server/index.js` (port 3000, env PORT) serves `dist/` (or Vite middleware with `--dev`) and a WebSocket at `/ws`.
  One authoritative 20 Hz sim. Plain ESM JavaScript everywhere, no TypeScript, no framework. Three.js r188, WebGL2.
- `shared/` is imported by both sides. It is the contract: read it first. **Only the lead edits shared/.** Need a change? Ask in your report, or work round it.
- World is deterministic from a seed: the server sends only the seed and deltas (doors, windows, structures, felled trees, loot).
- Coordinates: metres, +y up, world centred on 0. Yaw: forward = (sin yaw, 0, cos yaw), so yaw 0 faces +z. Models face +z, origin at feet.

## Ground rules
- **Buildings**: `world.edges` is the only truth for walls/doors/windows. Render from it, collide with it, path through it.
- **Zombies are never spawned during play.** Every one is placed at world creation (`server/sim/horde.js`), persists, and only leaves by dying.
- **Noise**: everything goes through `sim.noise(x,y,z,kind,opts)`; radii only from `shared/noise.js`.
- ASCII-only console output. No hardcoded layout offsets. No silent catch. Windows paths.
- Slow commands: split independent parts and run them in parallel; keep checks to about a minute; never skip a check to save time; do not overload the machine (other agents share it).
- Only touch files you own. Do not commit, the lead commits. Put scratch files in the session scratchpad, not the repo. Stop only processes you started.

## Server composition (server/index.js is owned by GAME)
```js
// server/sim/horde.js (HORDE)
class Horde {
  constructor(world, { seed, rng, on })      // on(evt, data) callback for events listed below
  count, alive                               // totals. Conservation: alive + dead === count always
  // typed arrays, index = zombie id: x y z yaw vx vz vy hp state type node speed flags target
  noise(x, y, z, radius, { kind, node, srcActor })  // schedules hearing; attenuation via shared/noise.js
  tick(dt, time, actors)                     // actors: [{id,x,y,z,node,hp,crouch,speed,alive,visible,light}]
  damage(id, amount, { from, head, knock, dirX, dirZ, fire }) -> { killed }
  hitscan(ox,oy,oz, dx,dy,dz, maxDist) -> { id, dist, head } | null      // nearest zombie, capsule+head test
  queryRadius(x, z, r, cb)                   // cb(id)
  igniteArea(x,y,z,r,seconds), explode(x,y,z,r,dmg)
  structAt(edgeKeyOrCell) hook: setStructProvider({ hitEdge(node,dir,dmg,id), hitCell(node,dmg,id), hazardAt(node) -> dmgPerSec|0 })
  invalidateNav(x, z)                        // world edges/flags changed near here
  serialize() / static restore(world, data, opts)
  stats() -> { alive, dead, awake, chasing, fields, tickMs }
}
events via on(): 'attack' {zombie,actorId,dmg} | 'glass' {node,dir} | 'door' {node,dir,hp} | 'agitation' {b,level 0..1,count} | 'moan' {x,y,z,n} | 'pour' {b,x,y,z}
| 'pile' {x,y,z,h} | 'death' {id,x,y,z}
```
Horde mutates `world` edges itself when breaking glass/doors (via world.setEdge) then emits the event.

## Messages (JSON unless marked). Positions are world metres.
Client -> server
- `join {name, token|null, password?}` token = persisted identity (localStorage). A refused join closes the socket: 4003 password, 4004 full, 4005 too many wrong passwords (docs/hosting.md). `GET /info` describes the server for server lists.
- `state {x,y,z,yaw,pitch,mv:0 idle|1 sneak|2 walk|3 run, crouch, aim, light, seq}` 20 Hz. Server validates speed and walls; answers `pos` when it disagrees.
- `fire {o:[x,y,z], d:[x,y,z], seed}` | `melee {yaw,pitch}` | `reload` | `equip {slot}` (hotbar index, -1 = hands) | `throw {d:[x,y,z]}`
- `use {i}` inventory index (also reads a schematic, or spends a repair kit on the held weapon) | `move {from,to,n}` | `drop {i,n}` | `craft {id}` (a `learn` recipe needs its schematic read first) | `attach {i, s?}` (fit the attachment in pack slot i to the held gun: suppressor, choke, reflex sight, scope, foregrip, extended magazine; what was in that slot comes back; `i:-1` with `s` = 'muz'|'opt'|'mag'|'grip' takes that one off, no `s` = the muzzle; `i:-2` = the magazine) | `ammo {}` (load the next kind of round of the held gun's calibre: the loaded rounds go back into the pack)
- `interact {kind:'loot'|'door'|'npc'|'struct'|'car'|'corpse'|'tree'|'event', id}`; `event` pries the crate or lockbox of a world event; `door` id = [node,dir]; `struct` = install next material / open store / toggle by context
- `store {id, dir:'in'|'out', i, n}`
- `build {id, x, z, node, rot}` place blueprint (cell coords) | `hammer {id}` install one unit or repair | `demolish {id}`
- `dialog {npc, choice}` | `trade {npc, give:[[i,n]], take:[[i,n]]}` | `order {npc, job}` for recruits | `respawn {at:'coast'|structId}` | `chat {text}`

Server -> client
- `welcome {id, token, seed, time, hour, you, doors:[[node,dir,kind]], felled:[treeId], structs:[S], loot:[L], corpses, actors:[A], factions, horde:{alive,count}}`
- binary ZOMBIES (10 Hz) and ACTORS (15 Hz), see shared/protocol.js. ACTORS held = 1 + index in Object.keys(ITEMS), 0 = none
- ZOMBIES flags: 1 attacking a structure, 2 burning, 4 recently hit, 8 lunging (the last metres at someone it sees: play a snarl, lean into a lunge)
- binary SWARM (1 Hz): the far horde as a crowd. 8 m cells of outdoor zombies whose centre is beyond INTEREST_R from you, at most 1500, awake masses first; complete every time. Draw them only beyond INTEREST_R (nearer ones come one by one in ZOMBIES). See encodeSwarm/decodeSwarm in shared/protocol.js and docs/plans/2026-12-26-swarm.md
- `actor {A}` / `actorGone {id}`; A = {id, name, npc:bool, faction, look:{body:'m'|'f', outfit:int, seed:int}, role, rank?} (rank: players only, index into STAGES)
- `you {hp, stamina, food, water, infection, bleed, inv:[[itemId,n,meta]|null x 24], slot, ammo, reserve, weight, loudness}` on change, max 5 Hz. inv 0..5 = hotbar. meta = {mag, sup, ext, cond} (`cond` 100..0, absent = 100; a gun at 0 will not fire, a blade at 0 hits at half) or {r: recipeId} on a schematic. Rounds a gun holds: `magOf(id, meta)` in shared/items.js. `welcome.you` and `spawned.you` also carry `prog`
- `pos {x,y,z}` forced correction | `hurt {dmg, dx, dz, by}` | `hitmark {head, kill, melee}` your shot or blow landed | `dead {by, days, kills, prog}` | `spawned {you}`
- `prog {known:[recipeId], skills:{scav,craft,med}, record:{deaths, bestDays, totalDays, searched, made, mended, learned, rare, downtown, military, floor, built:[], done:[milestoneId]}}` whenever progress changes; levels, stages and milestones from shared/progress.js | `rank {rank, name, kit}` you reached a new rank
- `edge {node,dir,kind,why:'glass'|'door'|'open'|'close'}` | `felled {id, dir}` | `treehit {id}`
- `struct {S}` / `structGone {id}`; S = {id, def, x, z, node, rot, y, done:int, need:int, hp, on:bool, owner, open, store?}
- `loot {L}` / `lootGone {id}`; L = {id, item, n, x, y, z, meta?}
- `sound {k, x, y, z, r, by}` k = key of NOISE; for playback and the noise ring UI. by = actor id or 0
- `shot {id, o, d, hit:[x,y,z], what:'zombie'|'wall'|'actor'|'none', item, sup}` | `swing {id}` | `blood {x,y,z,dx,dz,head}` | `boom {x,y,z,r}` | `fire {x,y,z,r,s}` | `throw {id,item,o,v,fuse}`
- `agit {b, level, count}` building shaking | `pour {b,x,y,z}` zombie leaving a window | `zdead {id,x,y,z,yaw}`
- `event {E}` / `eventGone {id}` world events, and `events:[E]` in welcome; `pry {id, s}` you started prying for s seconds. E and its fields: docs/plans/2026-12-26-world-events.md
- `dialog {npc, name, text, choices:[{id,text,locked?}], trade?:{stock, rep}}` | `rep {faction, value, why}` | `crime {text, witnesses}` | `toast {text, tone}` | `chat {from,text}` | `time {hour, day}`

## Client composition (client/src/main.js owned by UI)
```js
// client/src/assets.js (ASSETS)
export async function loadAssets(renderer, onProgress) -> assets {
  prop(name) -> { lods:[{geometry, material, dist}], size:[x,y,z] }   // merged, ready for InstancedMesh; materials array allowed
  tex(name) -> { map, normalMap, arm }                                // tiling PBR, arm = AO/rough/metal in RGB
  hdri: { day, dusk, night }                                          // equirect DataTextures
  humans: { variants:[{ id, sex, kind:'zombie'|'survivor', lods:[{geometry, material}] }],
            skeleton:{ bones:[{name,parent,rest}] },
            boneTex: DataTexture (RGBA32F, 3 texels per bone, one row per frame), bonesPerFrame,
            clips:{ name:{ row, frames, fps, speed, loop } } }
}
// clip names: z_idle z_idle2 z_walk1 z_walk2 z_limp z_jog z_run z_crawl z_attack1 z_attack2 z_fall z_getup z_stagger z_climb z_die1 z_die2
//   s_idle s_walk s_run s_sneak s_crouch_idle s_aim_idle s_melee s_reload s_use s_sit s_work s_die s_downed
// client/src/render/index.js (RENDER)
export class GameRenderer {
  constructor(canvas, world, assets, { quality })
  camera; setTime(hour); setWeather(x)
  applyZombies(buf, now); applyActors(list, time)                     // interpolation inside; render 120 ms behind
  setLocalPlayer({x,y,z,yaw,pitch,speed,anim,held,crouch,firstPerson}) // predicted
  setView({item,t,yaw,pitch,aim,run,bob,bobPh,shotAt,swingAt,swingDur,reload,use,block} | null) // first-person hands, every frame
  swing() // our own body swings again; viewHit(k) // a confirmed hit jolts the hands; flinch({x,y,z,dx,dz,head}) // the person struck there recoils
  edgeChanged(node,dir); treeFelled(id,dir); setStruct(S)/removeStruct(id); setLoot(L)/removeLoot(id); setActor(A)/removeActor(id)
  ghost(defId|null, {x,z,node,rot,ok}); shot(msg) blood(msg) boom(msg) fire(msg) throwItem(msg) noiseRing(x,y,z,r)
  agitation(b, level); pour(msg); zombieDead(msg); setFlashlight(on)
  pickZombieNames... (none) ; muzzleWorld() -> Vector3
  render(dt); resize(w,h); stats() -> {fps, calls, tris, zombies}
}
```
