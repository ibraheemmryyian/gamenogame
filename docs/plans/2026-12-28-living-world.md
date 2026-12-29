# Living world

Things that go on whether or not you are there, and that tell you something if you watch. The server decides all of it
(`server/game/wildlife.js`, `server/game/happenings.js`; names and numbers in `shared/wildlife.js`). Places come from the
map's own data, a home for each 128 m of suitable ground, so a bigger map gets more by itself.

## Animals

| | Where | What it does |
|---|---|---|
| Deer | woods, meadows | graze in herds; bolt from people at 30 m and from the dead at 13 m, with a bark others hear |
| Boar | woods | stand their ground: a warning, then a charge |
| Rabbit | meadows | run in short dashes |
| Fox | woods, edges | out at night |
| Dogs | town and its edge | a wild pack: follows you, and goes for you when you are hurt or let it get close. Shots and losses scare it off |
| Rat | streets, near bodies | scatter when you come near |

**For now none of them comes nearer than 9 m** (`SHY`), because the shapes are plain up close: boar warn and leave, dogs
circle and bark but do not bite.

Any of them can be shot or cut down. A carcass gives meat (the game's jerky) and cloth if you carry a blade; it takes
four seconds and makes noise. The dead smell wounded animals and eat what is left lying.

## Birds

Starlings, crows and pigeons on roofs, in trees and on open ground; ducks on water. They go up when somebody runs past,
when the dead walk under them, or at a shot. **A flock going up is heard for 52 m, and the dead turn towards it**, so
crouch near roosting birds, or use them. Crows circle bodies: look up to find one. Survivors on patrol check too.

## Happenings

- **Travellers:** two to four survivors cross the map, and fight what they meet.
- **A meal:** a fresh body where the dead already stand, with a crowd kept around it. What they carried is there to take.
- **Ambush:** the dead near a travelling party go for it: gunfire you can walk towards, or away from.
- **What people left:** 38 places on today's map: camps, last stands, graves, spilled luggage, hunters' stands, aid
  points. Each has a note and some have loot, once.
- **Blood:** wounded animals and people leave a trail. So do you.

## The air (client only, changes nothing in play)

Songbirds at dawn, woodpeckers by day, cicadas at noon, crickets and owls at night, frogs by water, creaking trees and
banging shutters in wind, drips after rain; fireflies, butterflies, flies on a carcass. **Crickets and birds stop when
something walks near them or a gun goes off**, so silence means something.

## Left out for now

- Scenes have no collision: you can walk through a tent.
- One note per place, chosen when the map is made.
- Travellers use the ordinary survivor bodies.
