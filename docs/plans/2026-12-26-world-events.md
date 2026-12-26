# World events: reasons to cross the map

Everything here is built on noise, the thing players love and fear most. Events never create a zombie: they only make
sounds, or lure the dead that already walk (`horde.lure`), so how bad it gets depends on where it happens.

Server: `server/game/events.js` (`sim.events`). Shared: `shared/events.js` (names, pry times, `legPos`) and five new radii in
`shared/noise.js`. Web client: `client/src/events.js` (announcements, compass, map, prying, rotor sound) and
`client/src/render/events.js` (helicopter, crate, flare, wreck, lockbox). Tests: `test/world-events.test.js`,
`test/world-events-client.test.js`.

## The events

| kind | what happens | why players go | the danger |
|---|---|---|---|
| `drop` | Radio warning 40 s ahead with an area (110 m circle). A helicopter flies in from the map edge at 42 m/s, emitting `helicopter` (170 m) every 2 s along its path, drops a crate and leaves. A red flare burns for 150 s, `flare` (130 m) every 4 s. One in five crashes: explosion, fire, crate in the wreck. | Military loot: armory rolls, ammo, medkit. First to pry it open (6 s, `crate_pry` 26 m every 1.5 s) gets it. | The dead along the flight path follow it, the flare keeps calling them, and every player heard the radio. |
| `herd` | A front walks 1.05 m/s from 400 to 480 m away, past a player (40 to 80 m off), and on. Every 12 s it lures up to 18 idle outdoor wanderers 35 m ahead of itself (the first call gathers up to 45). Clients hear a `herd` din every 6 s. | Getting out of the way, or using it: a herd walking through an enemy's base. | A slow tide that grows as it walks. |
| `truce` | A five-minute radio ceasefire at a site (Checkpoint Echo, the farm, the lumber yard, the lake camp, the fuel stations). | Inside, no player can hurt another. A relief ration (water, beans, bandage) once each. | The first try to hurt someone inside is announced by name and that player loses the protection. Zombies are not part of the deal, and the way out is not covered. |
| `stash` | A lockbox on a high floor of a downtown tower or high-rise, named by floor and direction from the hospital. | Police armory, pharmacy and military armory rolls. 8 s to pry. | Dark stairs full of dormant dead, and half the boxes are wired: a `siren` (200 m) every 2 s for 24 s. |

Schedule (only while someone is online; one of each kind at a time; the events have their own dice so nothing else shifts):
first drop 4 to 6 min after someone joins, then every 22 to 32 min; herd 8 to 12, then 18 to 26; lockbox 10 to 13, then 25 to 35;
ceasefire 15 to 20, then 35 to 45. Tune in `PLAN` at the top of `server/game/events.js`. `sim.events.start(kind, opts)` starts
one now (tests use it; an admin command could too).

Events are saved with the world (`events` in the save; older saves load with none).

## Wire

- `event {E}` when one starts or changes (a herd also every 5 s with its new position), `eventGone {id}`, welcome `events:[E]`.
- `interact {kind:'event', id}` pries a crate or lockbox. Answers: `pry {id, s}` (started, s seconds) or a `toast` refusal.
  Moving or being hit stops it (the server's `p.busy`).
- PvP inside a ceasefire is refused in `combat.hurt`.

E: `{ id, kind, phase, name, text, x, y, z, r, ends }`, positions in world metres, `r` the uncertainty radius (0 = exact),
`ends` seconds left, `text` the line to announce (it changes when there is news: landed, crashed, opened, broken ceasefire).
- drop: `phase` radio | inbound | down | open; `crash`, `open`, `flare` (seconds of flare left, once down);
  while it flies: `legs:[{x0,z0,x1,z1,dur}]`, `at` (seconds into the first leg, negative before take-off), `alt` (cruise height).
  `legPos(legs, at + secondsSinceReceived)` gives x, z, yaw. Height is the client's: cruise 55 m, down to 28 m over the drop,
  and for a crash a dive over the last 7 s to the ground.
- herd: `phase` moving, `dir` (yaw of travel), `x/z` the front.
- truce: `phase` on, `r` the zone radius.
- stash: `phase` waiting | open, `floor` (1-based), `b` building index, `open`.

## For the Godot client (claude/z1-godot-main)

Same server, same messages, so the native client needs only the client half:
1. Handle `event`, `eventGone`, `pry` and welcome `events` (keep a map by id; announce `text` when it changes).
2. Fly the helicopter from `legs` + `at` exactly like `client/src/render/events.js` `_fly` (port `legPos`, 15 lines).
3. Crate and lockbox meshes at `x,y,z`; lid off when `open`; red flare light and smoke while `flare` > 0; smoke column for a crash.
4. Compass and map marks as in `client/src/events.js` `marks()`: a circle while `r` > 0, a cross once exact.
5. Interaction: within 2.4 m (`PRY_REACH`) of an unopened, landed crate or lockbox, send `interact {kind:'event', id}`;
   show a progress bar for `pry.s` seconds.
6. Sounds: `sound` messages with k `flare`, `siren`, `crate_pry`, `herd`; the rotor is not sent, loop it at the helicopter.

## Overlaps with other work

- Zombie swarms (claude/z1-zombie-swarms, not pushed yet when this was written): the herd uses `horde.lure(x, z, {maxDist, max})`
  and checks it exists. If the fluid swarm replaces `lure`, keep that call or give the herd an equivalent "walk towards" hook.
  Drops and lockboxes only use `horde.noise`, which the contract keeps.
- Loot and crafting: the spoils roll from `LOOT` tables in `shared/items.js` (`SPOILS` in events.js). New rarer items belong there.
- Progress across sessions and servers: a timed extraction (a helicopter that lands and takes you out with your pack) is the natural next
  event once there is something to carry out to.
