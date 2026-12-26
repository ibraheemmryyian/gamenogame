# People: survivors and zombies

Real skinned bodies and motion-capture animation for everyone in the Godot client, in the web build's own format, so
both clients share one skeleton and one set of clips.

| File | What |
|---|---|
| `humans.gd` | Loads the people library: skeleton, clips (a float texture, one row per frame, three texels per bone), bodies (four levels of detail each) |
| `skin.gdshader` | GPU skinning from that texture, with crossfades between clips; per-zombie tint and blood |
| `human_body.gd` | One person (the local player, other players, NPCs): locomotion clip below, action clip above the waist, legs towards travel, aim pitch in the spine, head look, recoil, flinch, legs tucked in the air, the held item in the right hand |
| `zombie_horde.gd` | Every zombie from the server's snapshots, port of `client/src/render/horde.js`: interpolation, clip choice from state, type and speed, corpses, MultiMesh batches per look and level of detail, `set_mass()` for hordes simulated as a mass |
| `demo/people_demo.tscn` | A yard with survivors in every pose and a horde (F6). `-- view=survivors|horde|close|side|feet|zclose horde=N shot=out.png` |

`CharacterRig` (player module) builds a `HumanBody` automatically when the library exists and hides its capsules, so
`PlayerController` and `RemoteActors` need no change. `player.tscn` has a `Zombies` node that listens to `Net.zombies`
and the `zdead` message.

## Where the bodies come from

`Humans.shared()` takes the first of:

1. `humans=<dir>` on the command line, or `res://player/assets_web/`, or the web build's `client/public/assets/`:
   the web build's dressed people (`npm run assets`), if they exist there;
2. `res://player/assets/` (committed): stand-ins built by `node tools/build-godot-humans.mjs`.

The stand-ins use only sources a cloud workspace can reach (`node tools/fetch-assets.mjs mh cmu`):

- **MakeHuman** base mesh, default rig and weights, morph targets and low-poly eyes, from
  github.com/makehumancommunity/makehuman. CC0 (MakeHuman's exception for exported models).
- **CMU Graphics Lab Motion Capture Database** takes (via github.com/una-dinosauria/cmu-mocap), free for any use;
  retargeted and authored into 30 clips by the web build's own `tools/lib/clipset.mjs`.

The MakeHuman clothing packs come from files.makehumancommunity.org, which cloud workspaces can't reach, so the stand-ins
paint their clothing on: each garment covers a region of the body (by bone weights and height), pushes the surface out by
its thickness and is painted with its own fabric, seams, pockets, dirt, blood and tears (`tools/godot-humans-variants.mjs`
lists the five survivors and ten zombies). Feet in shoes are reshaped to a shoe.

## Costs

Bodies: about 14k, 3k, 900 and 260 triangles. A zombie look at one level of detail is one draw call however many
zombies wear it; shadows come only from the nearest (lowest detail mesh). The clip texture is 2.5 MB.
