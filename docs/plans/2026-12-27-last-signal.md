# Last Signal: the story

Somebody is flying the supply drops. Haven wants to talk to them, and has to hold long enough to be picked up.
One story per server (one Haven, one radio), shared by every player, saved with the world, never lost on death.
It runs beside the road of ranks and is not gated by it, so the finale never waits on "live a week".

| # | Chapter | Who | What | Then |
|---|---|---|---|---|
| 1 | Static | Oren Tak | 4 electronics, 6 scrap | Kestrel answers, and sends a drop |
| 2 | Walls first | Edda Kvist | 16 planks, 40 nails | Haven repaired, two more guards |
| 3 | Clean bill | Amara Lind | 8 bandages, 2 antibiotics, 6 water | helpers get a medkit and antibiotics |
| 4 | A longer ear | (Oren Tak) | strip the aerial at Harlow Ironworks, 8 s, loud | |
| 5 | The long climb | (Oren Tak) | call from the top floor of the tallest tower, 10 s, loud | |
| 6 | Landing lights | (Marta Voss) | take the lights from Kestrel Station, 8 s, loud | |
| 7 | Hold Haven | Marta Voss | light the beacon, hold 5 minutes | the helicopter lands; drops come twice as often after |

Each player is told what to do now (`next`) with a compass mark that goes with it.

## The eight places (`server/game/sides.js`)

Walking up to a place finds it. Something there can be read, then somebody needs a decision, made once for the whole
server. Choices change who lives at Haven, what you are given and the last night: Ferrante's charges remove a wave,
Kestrel's fuel takes a minute off, the open hangar and the ferryman's secret add dead. Room twelve has two in-game days.
How everyone ended up is told after the pickup and kept in the field book.

## Haven and callings

Chapters turned and people helped are deeds; at 3, 8 and 14 Haven opens its store (daily rations from Marta), gains a
watcher, then becomes a town. Each new rank on the road also gives one calling out of two (`server/game/callings.js`),
chosen by talking to Marta. Callings only touch finding, making, mending and treating. The radio says something most mornings.

The siege brings about 145 dead in four waves (moved in from far away, never created, never beside a player). Nobody
inside Haven for 30 s, and it is lost; the beacon can be lit again after 90 s. If a chapter's person is dead, somebody
else in Haven takes their place.

Rules and words: `server/game/story.js`, `sides.js`, `callings.js`. The Unreal client draws the `story`, `storyBeat`
and `storyCall` messages (Book module, HUD) and sends `interact {kind:'story', id}`; decisions reuse the talk screen
(`dialog` with a negative npc). The web client gets the dialog choices but none of the screen or the points.
