# Loot, crafting and the road

The game now has a way to progress that is not a story: a long road from the coast road to the top of the downtown towers.
You start in the suburbs with a knife and a torch, settle down behind walls of your own, learn to mend and make your own gear,
and in the end you are well enough equipped to work the towers and the Checkpoint, where the best things and the most dead are.
Every step of that road outlasts death. What you carry does not.

## Rules that do not change

- **Noise stays the enemy.** Searching is still heard, crafting with a hammer still carries, nothing here makes anyone quieter.
- **PvP stays fair.** Nothing that carries between lives touches damage, health, speed or noise. A veteran is better at *finding,
  making and mending*, never at shooting. Ranks only add plain survival kit to a fresh start, never a weapon. Everything that does
  help in a fight (a long magazine, a schematic, a mended rifle) is an item that drops on your body and can be taken.
- **Scarcity stays.** Downtown holds fewer finds per room than the city (fill 0.52 against 0.58) but far better ones. The suburbs are
  picked clean. Schematics are rare and only turn up where it is dangerous.

## Loot by place (shared/loot.js)

A building's loot table still says *what kind* of things are inside (shared/items.js `LOOT`). Its **zone** says *how good*:

| Zone | Where | Fill | Luck | Found weapons | Adds |
|---|---|---|---|---|---|
| wild | cabins, the lumber yard, the farm, the lake camp, fuel stops | .55 | 0 | 10-80% | herbs, cloth, arrows |
| suburb | the two housing strips | .60 | .1 | 15-85% | a little duct tape, herbs |
| city | outer city blocks | .58 | .3 | 20-90% | duct tape, electronics |
| downtown | inner ring around the hospital, every tower and high-rise | .52 | .6 | 30-95% | duct tape, electronics, repair kits, schematics |
| military | Checkpoint Echo | .70 | .8 | 50-100% | repair kits, schematics, long magazines |
| raiders | the Quarry Dogs' camp | .70 | .5 | 30-90% | repair kits, duct tape, sheet metal |
| haven | Haven (stealing is a crime) | .62 | 0 | 40-90% | |

`luck` multiplies an entry's weight by `(1 + luck) ^ tier`, so it lifts rare things far more than common ones.
**Height:** from the 4th storey up, luck grows by 0.035 a floor (up to 0.9), and a list of what people who sheltered up high left
behind (medkits, antibiotics, 9mm, pistols, suppressors, schematics) weighs in, fully from the 14th storey. Measured over the world
(3 restocks): rare-or-better share is suburbs 1%, city 1.5%, downtown low floors 4%, downtown high floors 16%, Checkpoint 43%.

Rarity tiers (`TIER`): 0 Common, 1 Uncommon, 2 Rare (pistol, shotgun, bow, sledge, medkit, suppressor, long magazine, grenade,
schematic), 3 Prized (rifle, carbine). **The weapons task should give every new weapon a tier here and put it in the right tables:**
tier 1 melee and simple guns in city tables, tier 2 in police and downtown high floors, tier 3 in `military_armory` and the
Checkpoint zone extras. Found weapons arrive worn, by zone (`ZONES[zone].cond`), so a Checkpoint rifle is in better shape than a
cabin one.

## Crafting

New items (appended to `ITEMS`, so actor frames keep their held indices): duct tape, wild herbs, herb poultice, repair kit,
extended magazine, nailed bat, sheet metal, schematic.

| Recipe | Needs | Where | Notes |
|---|---|---|---|
| Herb poultice | 3 herbs, 1 cloth | by hand | the wilderness answer to bandages |
| Nailed bat | bat, 12 nails | by hand, loud | a melee upgrade |
| Repair kit | 3 scrap, 1 duct tape, 10 nails | bench | +55% condition to the weapon in your hands |
| Sheet metal | 3 scrap, 6 nails | bench, loud, **schematic** | for the sheet metal wall |
| Extended magazine | 4 scrap, 2 duct tape, 1 electronics | bench, **schematic** | pistol 15 to 24, carbine 30 to 48 |
| 5.56 rounds x15 | 4 scrap, 15 nails, 1 electronics | bench, **schematic** | |
| 7.62 rounds x6 | 4 scrap, 15 nails, 1 electronics | bench, **schematic** | |

**Weapon wear.** Every gun and blade has a condition (meta `cond`, 100 to 0, missing = 100). A player's shot or landed blow wears it
(`wear` per item: carbine 0.12 a shot, rifle 0.5, axe 0.5 a blow including felling). At 0 a gun jams and will not fire; a blade
still hits at half strength. A repair kit mends the weapon in your hands. NPC kit does not wear.

**Sheet metal wall.** 3 sheet metal, 1 log, 10 nails; 2600 hp against the reinforced wall's 1900, and 14 hammer blows against 26,
so it goes up quieter. Logs stay the cheap bulk material; plates cost scrap, a bench, and the schematic.

## What carries between lives (shared/progress.js)

- **Knowledge:** recipes learned from schematics, kept for good. Reading uses up the schematic; one you already know can be given away.
- **Skills** (half lost on death), 5 levels at 40/120/260/480/800 experience:
  - Scavenging, from searching places and cars (never from picking up a dropped stack): up to a 25% chance of a small extra find.
  - Crafting, from making and mending: up to 30% faster, and repair kits go up to 25 points further.
  - Field medicine, from treating real wounds: up to 40% more healing, 25% quicker.
- **The road:** five stages of milestones; finishing a stage raises your rank, which everyone sees on your name tag and in chat.

| Rank | Milestones | A fresh start also gets |
|---|---|---|
| Scavenger | search 10 places, make something, live a whole day | bandage, beans |
| Settler | build a bed or shelter, a workbench, a wall (log walls count), make 15 things | hammer, 20 nails |
| Outfitter | learn a schematic, mend a weapon, find something rare, live 3 days | 4 cloth, painkillers |
| Downtown runner | search 10 places downtown, climb to the 10th storey, find 5 rare things | alarm clock, water |
| Veteran | search the Checkpoint, climb to the 25th storey, learn every schematic, live a week | duct tape, 2 jerky |

All of it is saved with the player in `world.json` (keys `known`, `skills`, `record`). Saves from before this load with everyone fresh.

## Web client

Pack: rarity edges on slots, a wear bar on worn weapons, rarity and condition in the item facts, "Read it" for schematics,
"Mend the weapon in your hand" for repair kits, fitting and taking off the long magazine. Crafting: locked recipes show struck
through with "Needs its schematic". A new **Road** tab (key K): rank, every stage and milestone with counts, skills, known recipes
and your record. The held weapon's name says "jammed", "broken" or "falling apart". The death screen says what carried over.

## What the Godot client needs

1. **Data:** re-run `node tools/export-ui-data.mjs` after this merges (new items). Extend the export with `RECIPES`, `LEARNABLE`,
   `TIER`/`RARITY`, `ZONES` names, and `STAGES`/`SKILLS`/`LEVELS`/`COUNTS` from shared/progress.js; the milestone `test`
   functions are not data, the server decides them and sends `record.done`.
2. **Messages:** handle `prog` (store it), `rank` (toast), `dead.prog` (death screen line), `you.prog` on welcome and spawned,
   and the optional `rank` on actor cards (name tags). The client may send `attach {i:-2}`.
3. **HUD:** held item name as `heldLabel(id, meta)` in client/src/ui/logic.js (port it to `UiLogic`); predict a jam locally when
   `meta.cond <= 0` instead of firing; reload capacity is `magOf(id, meta)`.
4. **Pack and crafting page** (not ported yet): port `itemActions`, `itemFacts(id, meta, known)`, `recipeState(r, inv, bench, known)`,
   `roadView(prog)`, `skillView(prog)` from logic.js; their answers can be added to `logicCases()` for the Godot tests.
5. **Structures:** a model for the new buildable `wall_metal` (edge, 2 m, 3 m high, three riveted plates on posts).
6. **Art:** the new items borrow existing models (duct tape and poultice use the medical tape, the repair kit the nail box, the
   schematic the cloth). Give them their own when the asset pass comes round.

## Conflict risk

Touches shared/items.js (appended items, wear values, loot table entries, recipes), shared/buildables.js (one new buildable), new
shared/loot.js and shared/progress.js, server/game players/loot/combat/structs/net/people/society/timber, and client ui logic, book,
slots, screens, hud, player, main, style, input (one new key, K). The weapons task will edit `ITEMS`, `LOOT` and combat.js too:
append new items after `schematic`, give each a `wear` and a `TIER`, and reload with `magOf`.
