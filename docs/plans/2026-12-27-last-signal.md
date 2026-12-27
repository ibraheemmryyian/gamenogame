# Last Signal: the story

Somebody is flying the supply drops. Haven wants to talk to them, and has to hold long enough to be picked up.
One story per server (one Haven, one radio), shared by every player, saved with the world, never lost on death.
It runs beside the road of ranks and is not gated by it, so the finale never waits on "live a week".

| # | Chapter | Who | What | Then |
|---|---|---|---|---|
| 1 | Static | Oren Tak | 4 electronics, 6 scrap | Kestrel answers, and sends a drop |
| 2 | Walls first | Edda Kvist | 16 planks, 40 nails | Haven repaired, two more guards |
| 3 | Clean bill | Amara Lind | 8 bandages, 2 antibiotics, 6 water | helpers get a medkit and antibiotics |
| 4 | The long climb | (Oren Tak) | call from the top floor of the tallest tower, 10 s, loud | |
| 5 | Hold Haven | Marta Voss | light the beacon, hold 5 minutes | the helicopter lands; drops come twice as often after |

The siege brings about 145 dead in four waves (moved in from far away, never created, never beside a player). Nobody
inside Haven for 30 s, and it is lost; the beacon can be lit again after 90 s. If a chapter's person is dead, somebody
else in Haven takes their place.

Rules and words: `server/game/story.js`. The Unreal client only draws the `story`, `storyBeat` and `storyCall`
messages (Book module, HUD). The web client gets the dialog choices but not the screen or the tower call.
