# Player, combat and weapons (Unreal)

**The Unreal classes here have not been compiled.** The plain C++ in `Rules/` is built and tested:
`sh unreal/Tests/run.sh` compares it with the web client's own code (`player_test.cpp`): a scripted session
(every frame and every message sent), and walking, jumping, window climbs, both cameras and aim on the real map.

| Part | Files | Tested |
|---|---|---|
| Movement, jump, vault, cameras, aim | `Rules/Z1Motor`, `Z1Aim`, `Z1RulesWorld` | yes |
| Guns, melee, throw, reload, use, jam, messages, first-person hand poses | `Rules/Z1Hands`, `Z1Play`, `Z1ViewPose` | yes |
| Pawn (input, server messages, camera, placeholder body and hands) | `Z1PlayerPawn` | no |
| Other players and NPCs, targets for shots and blows | `Z1PlayerActors` | no |
| Held-item placeholders and hit marker | `Weapons/` | no |

After changing `shared/items.js`: `node unreal/Source/Z1/Player/Tools/gen-items.mjs`.

## Meeting the other folders
- E goes to `Game.Interact`; a blow or hammer first goes to `Game.Melee(item)`, and "melee" is only sent if nobody takes it.
- Own sounds go out on `Game.OnLocalSound` with synth.js names; notices on `Game.OnToast`.
- The HUD draws the crosshair; the hit marker is drawn here (`Weapons/Z1HitMarker`), so the HUD should not add its own.
  The HUD's crosshair does not open with weapon spread yet: Core has no way to pass the spread across.
- Zombie positions are read from `Net.OnZombies` only to aim at them. Drawing them is the zombies folder's.

## Not done
- Slower walking and hidden hands while carrying logs: `Play::handsBusy` and `extraSlow` exist, but Core has no
  way yet for the building folder to set them (a hook on the pawn base or the subsystem would do).
- Standing on player-built tower decks (`IWorld::DeckAt`): needs the structures from the building folder.
- A player light (F toggles and tells the server; nothing is drawn yet), real models, muzzle effects,
  body animation, names over heads, the death screen.
- Looking at things and the E prompts: each folder answers `GetPrompt`.

## First things to try after a build
Walk, sprint, crouch, jump, climb a broken window, T for first person, Q for the other shoulder. With the server
running: pick up a gun, fire, reload, V, melee, throw.
