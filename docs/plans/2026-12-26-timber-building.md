# Freeform timber building

Real logs, placed one at a time where you look, held up by what is under them, taken apart by an axe or by the dead.
The B-menu blueprints stay as the guide book. `shared/timber.js` is the single truth: ghost, server check, collision and nav all call it.

## Pieces
`{id, k, a:[x,y,z], b:[x,y,z], q, sp, hp, own}`. `a`/`b` are the ends of the axis, rounded to 1 cm, any angle.
- `log` radius .175 m, `q` quarters long (4 = 3.2 m). `sp` = sharpened top. `plank` .3 x .06 m, `u` = up vector of its flat side. `door` hangs in an opening (`h`, `open`).
- A standing log is sunk .4 m, so its top is 2.8 m up: exactly 8 courses of a stacked wall.
- Mass in sixteenths of a log: log = 4 per quarter, plank = 1 per quarter, door = 4 full planks. Cutting and splitting conserve it exactly. Only the dead, fire, blasts and an axe on somebody else's timber destroy wood: a stranger's axe wears a piece down and leaves splinters, never logs to carry off.

## Where wood can be
placed (`pieces`), lying (`loose`), carried (`player.carry`, 2 logs or 8 planks, saved with the player, dropped on death). Every change moves a piece between these in one call.
Blueprints that need logs or planks take them from the shoulder or from a pile within reach.

## Snap solver
`propose(held, mode, ray, yaw, turn)` lists candidates near the view ray, scores each by the distance from ray to piece, drops those that overlap or that nothing holds, returns the best with a label.
Lay: on ground, stacked on a log, carried on in line, notched corner (half a course up), beam over two posts, across two beams (floor, side by side), rafter from ridge to plate, brace, leaning climbing log.
Steps: two logs leaned side by side from the ground (a low wall or a platform to rest on) take level boards or short logs across them, one every .3 m, notched in; turning the piece a quarter lays it along the slope instead.
Stand: in the ground, palisade beside a post, on top of a beam or post (next storey, gable post).
The client sends the resulting piece, not the click; the server runs `check(piece)`: length, reach, overlap, support, ground, people in the way.

## Plans: marked out, filled later
With the right wood on your shoulder, Z marks the ghost out (`tplan {p}`) instead of laying it. A plan is judged like a real piece, except that other plans may hold it up, and costs no wood. It holds nothing, stops nobody and the dead ignore it. Anyone holding matching wood who looks at it is offered "Fill the plan" (refused until what is under it is built). Its owner, allies or crew rub it out with Z and empty hands (`tunplan {id}`). A real piece standing where a plan was marked removes the plan. At most 80 a player, 1500 in all; saved with the world. Messages: `timber {plans, pgone}`. Unreal only; the web client ignores them.

## Support
Contacts come from geometry: P rests on S when their surfaces meet and S is lower, or either one is upright and P's end touches (lashed). Grounded = an end in the soil, or lying on it.
From the ground up, a piece stands when its contacts lie on both sides of its middle (or one contact under the middle; one contact at the foot for uprights). What the pass does not reach creaks for a second, then falls, becomes loose logs and hurts what is beneath. A brace is another contact, and its post takes 40 % less damage.

## The dead, nav and collision
- Pieces project to 2D segments; close uprights are joined. A nav edge is cut when the line between the two cell centres crosses a segment, so any angle gives a watertight wall.
- At each crossing the vertical gaps decide: a gap of 1.35 m from the floor is open; a .65 m gap below 1.25 m is a climbable window (`WINDOW_BROKEN`); otherwise `STRUCT`, height = wall top, so piles still climb low walls.
- Living bodies collide with the real pieces, not with cell edges. The dead keep to their cells and are pushed off the real surface.
- `hitEdge` damages the weaker log of the weakest neighbouring pair at body height: two broken logs make a hole they climb through.
- Someone out of reach on timber is presented to the horde at the foot of a support. Its bites land on that support, scaled by crowd size like the watchtower.

## Noise
Laying and standing logs: `place`. Pegging planks, doors and braces: `hammer`. Every axe blow: `chop`. A piece falling: `door_bash`. The prompt always shows the distance.

## Messages
Client: `tpick {id}` `tplace {p}` `tdrop {n, v}` `tcut {id, m, at}` `ttake {id}` `tdoor {id}`.
Server: `timber {full, pieces, loose, carry}` (deltas: `gone`, `lgone`, `why`), `tcutfx`, `tcreak`, `tfall`.

## Building anywhere (the map's own buildings)
`shared/timber-world.js` gives timber the map's buildings as solid shapes. Like `shared/timber.js` it is pure and shared, so the ghost, the server's check, support and nav agree.
- **Solid**: a building is solid where its walls (`WALL_T` thick on cell borders), floor slabs (`SLAB` .2 m under every storey above the ground floor, unless the storey has a hole there), foundation, flat roof slab and gable roof (`ROOF_PITCH`, as the facades draw it) are. Doors and windows are holes at their real heights: `bands(kind)` gives the solid height bands of an edge kind from the storey's floor (door: above `DOOR_H`; window: below `SILL_H` and above `WIN_TOP`; rail: up to 1.05 m). `solid(w, x, y, z, r)` asks whether a ball cuts into any of it.
- **Placement**: `check` samples every piece every .14 m (log ends inset by their radius) against `solid`: "A wall is in the way". "Not inside a building" is gone: you can build on any storey's floor, on flat roofs, along any outside wall, from a suburb house to a downtown tower. Haven's ground stays clear, as before.
- **Support**: `floorBelow(w, x, y, z)` is the surface a piece rests on: soil outdoors, the storey floor indoors (holes fall through to the floor below), a flat roof (`kind: 'roof'`); a gable roof (`'slope'`) holds nothing. A post stands sunk in soil or standing on a floor. A flat piece whose both ends touch the map's walls is spiked or nailed there (`p.peg`, placed with `hammer` noise): bars across a doorway, a shelf. An upright board is nailed over an opening when its top touches the wall above and its foot touches the sill or stands on the ground or floor. A slanted piece with its foot down and its top touching a wall leans there.
- **Snaps** (in `propose`, near a building face, found by `faceAt`, or through an opening with `openingThrough`, since rays see through doors and windows):
  - work along a wall: the ground lay and posts move off the face by `T2 + radius` and run along it; the usual course-on-course stacking builds a log wall up against a house or a skyscraper.
  - "Bar the doorway" / "Bar the window" / "Board up ...": a horizontal log or plank across an opening (`openingsOn`) when it is long enough to overlap both jambs by .1 m, lowest free slot first.
  - "Board up the window" / "Board up the doorway" with planks: upright boards side by side over the gap, nearest free slot to where you look, any width (picture windows, double doors, warehouse doors).
  - "Stand it on the floor" indoors.
- **Nav**: `raster` may now close a ground-floor edge of a building when it was a door, doorway or window (or open floor in a big room), not only open ground. The owned entry keeps `orig`, the map's kind underneath; removing the timber puts `orig` back. The building's own bands count as wall when deciding what the gap is, so a board over the top of a window does not turn the sill into a climbable gap. Timber may only make an edge more shut than `orig` (`RANK`): one log at the foot of a shut door leaves it a door. `baseKind(w, n, d)` is what the map has under the timber; `world._open`, `world._seeEdge` and the building renderer use it, so a barred door is still drawn, still shut to bodies, and its lintel still stops bullets. Upper storeys' edges are not rastered yet: boards there stop people and bullets, not the dead's paths.
- Loose wood dropped indoors lies on that storey's floor instead of being moved outside.

## Weight, stakes
- `load(carry)`: one full log slows you 22 % and makes each footstep carry 35 % further; two logs 36 % and 70 %; eight planks weigh what two logs do. The server caps speed at `load().max` and multiplies footstep noise by `load().step`; the client walks at `1 - load().slow`.
- Sharpen a loose log with the axe (right mouse on a loose log switches cut and sharpen, `tcut {m: 'spike'}` on a loose id). A sharpened log of half length or less, laid at the ground, offers "Drive it in as a stake": foot .38 m in the soil, leaning ~39° away from you. A non-flat log with its foot .25 m in soil is planted. Sharpened timber hurts the dead that bite it.

## Crews (community bases)
Chat: `/crew`, `/crew new NAME`, `/crew invite NAME`, `/crew join CREW` (only once invited), `/crew leave`, `/crew kick NAME` (founder). Members are allies (`players.allied`), so they share doors, crates, beds and blueprints. Timber a member places carries `cr` (the crew id). Crew wood belongs to the crew: any member may take, cut, open and mend it; a member who leaves or is kicked loses it, including what they built; when the last member leaves the crew ends and the wood falls back to its builder and their allies. A stranger's axe still only wears any timber down (PR #1). Server message `crew {crew: {id, name, boss, members: [{id, name}]} | null}`; `you` (full) carries `crew` too. Saved in `crews`.

## For the Godot client
`godot/building/timber_rules.gd` is a line-for-line port of `shared/timber.js` (branch `claude/z1-godot-vehicles-building`). To catch up with this change:
1. Port `shared/timber-world.js` (about 100 lines, pure: `bands`, `baseKind`, `roofY`, `solid`, `floorBelow`, `faceAt`, `openingsOn`, `openingThrough`) and the changed parts of `shared/timber.js`: `_earth` (floors, walls, stakes, `peg`), `check` (solid sampling, `floorBelow`, stake exemption), `raster` and `_edge` (`orig`, `RANK`, building bands), `propose` (face, openings, `sinkY`, stakes), `clear` (restore `orig`), `load`, `view` (`cr`).
2. World: `_open` and `_seeEdge` read `baseKind` for timber-owned edges; the building view draws `baseKind`, not the raw edge.
3. Messages: `tcut {m: 'spike'}` now also takes a loose log's id; pass `held.sp` to `propose`; handle `crew`.
4. Check the port against `shared/timber-spec.json` (`npm run timber-spec` regenerates it; `test/timber-spec.test.js` fails when it is stale): the numbers, the edge bands, 15 looks with the exact piece, label and reason each must give, and solid/floor probes in a tower.
