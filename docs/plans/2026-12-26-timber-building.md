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
Stand: in the ground, palisade beside a post, on top of a beam or post (next storey, gable post).
The client sends the resulting piece, not the click; the server runs `check(piece)`: length, reach, overlap, support, ground, people in the way.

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
