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
| Feel: weighted movement, camera lean, sprint width, shot and hit shoves, the pause when a blade lands | `Rules/Z1Feel`, `Z1Motor` | yes (not against the web) |
| Feel: a click a moment early is kept, firing from a sprint raises the gun first, the next swing can be queued | `Rules/Z1Play` | yes (not against the web) |
| Thrown things in flight, shots passing close, blast shake | `Rules/Z1CombatRules` | yes |
| Thrown things, your flash and tracer, camera jolts (the rest of a fight is `World/Z1Effects`) | `Weapons/Z1CombatFx` | no |
| Settings (view, mouse, crouch, aim, head bob), flashlights | `Z1PlayerPawn`, `Z1PlayerActors` | no |

After changing `shared/items.js`: `node unreal/Source/Z1/Player/Tools/gen-items.mjs`.

## Meeting the other folders
- E goes to `Game.Interact`; a blow or hammer first goes to `Game.Melee(item)`, and "melee" is only sent if nobody takes it.
- Own sounds go out on `Game.OnLocalSound` with synth.js names; notices on `Game.OnToast`.
- The HUD draws the crosshair and opens it by `GetSpread()`; the hit marker is drawn here (`Weapons/Z1HitMarker`).
- Movement has weight here and only here (`Play::weighted`); the web walks as before. The head-bob setting also
  scales the camera lean and shoves (0 keeps the picture still).
- Settings are read from `[Z1.Settings]` in GameUserSettings.ini, where the settings screen saves them.
- Fight sounds are the audio folder's, and names over heads are the HUD's.
- Zombie positions are read from `Net.OnZombies` only to aim at them. Drawing them is the zombies folder's.

## Not done
- Real models, effects and body animation (the effects are plain shapes and lights).
- Looking at things and the E prompts: each folder answers `GetPrompt`.

## First things to try after a build
Walk, sprint, crouch, jump, climb a broken window, T for first person, Q for the other shoulder. With the server
running: pick up a gun, fire, reload, V, melee, throw. Then F for the flashlight, a grenade and a molotov, and the camera and
mouse choices in the settings screen.
