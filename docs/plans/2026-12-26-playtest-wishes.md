# Playtest wishes: quieter everyday actions

From a playtest of the web build on 2026-12-26. Not implemented yet.

## Wanted

| Action | Now (heard at) | Wanted |
|---|---|---|
| Opening a normal door while crouched | 9 m, same as standing | Silent |
| Hitting with the knife | 2 m for a stealth kill, 14 m otherwise | Silent |
| Light jogging (read here as normal, non-sprint movement) | 7 m, a bit less off-road | Silent |

The game has no separate jog: "light jogging" is taken to mean the default pace (3 m/s).

Why: the player ended up sneaking everywhere.

## Seen while playing (not change requests)

- Survival felt close to impossible at first, but still fun.
- Guns were hard to find. The police station seemed to hold no loot, although the server showed guns still lying in it. Cause not checked.
- Got trapped upstairs by about 40 zombies.

## Where to look

- `shared/noise.js`: the noise radii (`door`, `melee`, `walk`).
- `server/game/loot.js`: door noise.
- `server/game/combat.js`: knife and melee noise.
- `server/game/players.js`: footstep noise.
