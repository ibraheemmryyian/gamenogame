# Living world

Things that go on whether or not you are there, and that tell you something if you watch. The server decides all of it
(`wildlife.js`, `happenings.js`, `placelife.js`, `weather.js`, `stories.js` and `ties.js` in `server/game`; names, words
and numbers in `shared/wildlife.js`, `placelife.js`, `weather.js`, `trails.js`). Places come from the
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

Any of them can be shot or cut down. A carcass gives raw meat and cloth if you carry a blade; it takes
four seconds and makes noise. The dead smell wounded animals and eat what is left lying.

## Birds

Starlings, crows and pigeons on roofs, in trees and on open ground; ducks on water. They go up when somebody runs past,
when the dead walk under them, or at a shot. **A flock going up is heard for 52 m, and the dead turn towards it**, so
crouch near roosting birds, or use them. Crows circle bodies: look up to find one. Survivors on patrol check too.

## Happenings

- **Travellers:** two to four survivors cross the map, and fight what they meet.
- **A meal:** a fresh body where the dead already stand, with a crowd kept around it. What they carried is there to take.
- **A night camp:** one or two people stop off the road and light a fire you can see from far away. They leave at dawn.
- **A hurt stranger:** cannot get up. A bandage helps them, and they tell you what they have seen. One in four is
  pretending: those have left no blood on the ground.
- **Rush:** deer come past you flat out, with the dead behind them.
- **Car alarm:** one of the dead walks into a parked car.
- **Quarrel:** two people settle something with guns in earshot. The one left standing can tell you why.
- **Ambush:** the dead near a travelling party go for it: gunfire you can walk towards, or away from.
- **What people left:** 66 places on today's map: camps, last stands, graves, spilled luggage, hunters' stands, aid
  points. Each has a note and some have loot, once.
- **Blood:** wounded animals and people leave a trail. So do you.

None of these is announced. Change how often in `PACE` (`server/game/happenings.js`).

## The eight outer places

Eight people live in five of them, beside the ones the story keeps behind doors (`server/game/sides.js`). They work by day, light a fire at dusk (so a fire means people), sleep at night and go in
when it rains. Ask what they have seen and it is true: the nearest unsearched scene, deer, a crowd, the weather to come.
Each place has its own animals, a scene and one sound of its own (a hoist chain, a wind chime, a rope on a flagpole).
If everybody in a place dies, somebody new may move in after three days.

## Weather

The server works out the same weather as the client's sky, from the seed and the clock. Rain and wind cover sound (a shot
in a storm carries a little over half as far), fog and rain shorten everyone's sight, open fires go out and cannot be lit
without a roof, blood and prints wash away, and animals notice you later.

## Tracks and meat

Deer, boar, dogs, foxes, travellers and players leave prints in soft ground, for 15 minutes when it is wet and 4 when it
is dry. A trail leads to a herd you have not seen yet. Raw meat used by a lit fire is cooked (38 food against 10), and the
smell brings dogs, foxes and sometimes one of the dead.

## People remember

- Residents hold things for and against each other (`TIES`). Kill one and the other knows: a gift, a cold word, or a shot.
- How you treat strangers is how the next stranger starts out with you.
- Kill somebody off the road and two people come looking for you, 12 to 25 minutes later. Help one and they may bring a gift.
- Scenes you searched are visited by others: different words next time, sometimes something left.
- The dead of a place get graves with their names. If nobody is left to dig, that shows too.
- Three stories run across the map in four parts each. Every part says truly which way the next one lies, and the last
  has something worth the walk.

## The air (client only, changes nothing in play)

Songbirds at dawn, woodpeckers by day, cicadas at noon, crickets and owls at night, frogs by water, creaking trees and
banging shutters in wind, drips after rain; fireflies, butterflies, flies on a carcass. **Crickets and birds stop when
something walks near them or a gun goes off**, so silence means something.

## Left out for now

- Scenes have no collision: you can walk through a tent.
- Travellers use the ordinary survivor bodies.
