# The character skeleton

Every survivor and zombie in `unreal/ArtSource/Characters/` (Microsoft Rocketbox, MIT) has the same bones by name;
proportions differ a little from person to person, so each imports with its own skeleton asset. Unreal may turn
spaces in bone names into underscores: match on the part after `Bip01`. Characters face +Y in Unreal (code turns
them by `z1.ArtYaw`, -90).

```
Armature (root node)
  Bip01 Pelvis
    Bip01 Spine
      Bip01 Spine1 > Bip01 Spine2 > Bip01 Neck
        Bip01 Head           (face bones below it: MJaw, LEye, REye, ...)
        Bip01 L Clavicle > L UpperArm > L Forearm > L Hand > L Finger0..L Finger42
        Bip01 R Clavicle > R UpperArm > R Forearm > R Hand > R Finger0..R Finger42
      Bip01 L Thigh > L Calf > L Foot > L Toe0      (the thighs hang from Spine, not Pelvis)
      Bip01 R Thigh > R Calf > R Foot > R Toe0
```

## Animations in each file

`A_<slot>_<clip>`, 15 frames a second, played in place (the server moves the body).

| Who | Clips |
|---|---|
| Zombies | `idle walk limp run crawl attack attack2 lunge stagger die die2 getup` |
| Survivors | `idle walk run crouch work sit aim melee die dead` |

New motion: add it in `unreal/Tools/art/build_characters.py` (`zombie_clips` / `survivor_clips`) so every body gets
it, or add a clip name in `Source/Z1/Art` and import your own sequences named the same way.
