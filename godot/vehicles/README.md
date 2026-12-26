# Vehicles module (Godot)

The cars of z1, as the web game has them. **The web build has no driving.** Its 157 cars are abandoned wrecks: parked where worldgen left them, resting on their wheels, solid to walk into, and searchable. About a third still have a live alarm. This module does exactly that, so the Godot client plays the same game:

| Web game | Here |
|---|---|
| `client/src/render/scenery.js` `carPose` (PR #3): the car pitches and rolls with the ground, at most 24°, and rises where a bank would cut into it | `car_pose.gd`, checked against the JS on 40 poses |
| `client/src/player.js` findTarget: "Search Abandoned car", hold E for 1.5 s, offered within 3.2 m | `cars.gd` `target()`, same scoring |
| `interact {kind: 'car', id}`; the server rolls the loot and may set off the alarm (`server/game/loot.js`) | `cars.gd` `search()` |
| car shapes, sizes and paints (`tools/models/cars.mjs`, `scenery.js` PAINT) | `car_models.gd` builds stand-in bodies with the real sizes and wheel positions |

The cars are stand-in shapes. Real models come with the art milestone; their sizes already match, so the pose and the collision boxes stay right.

## Data

`data/cars.json` is written by `node tools/godot/export-cars.mjs` from `shared/worldgen.js`: id (the index the server uses), model, position, heading, paint and alarm. **Run it again after any worldgen change**, in particular once PR #3 is merged: PR #3 slides nine cars off steep banks, and the Godot cars must stand where the server thinks they are. `npm test` checks that the file is up to date.

## Driving

Drivable cars would be a new feature for both builds, not a port: the server would need to own the car (position, speed, who is in it, fuel, hitting zombies and people) and send it like an actor. It's a good fit for Godot (VehicleBody3D), but it's a design decision for you, so nothing here invents it.

## Tests

Run with the client's suite: `godot --headless --path godot --script res://tests/run_tests.gd`. `tests/test_vehicles.gd` runs `vehicles/tests/test_cars.gd`: poses against the JS, wheels on the ground on a slope, every exported car loads with the server's ids, the Search prompt (in front, behind, too far, behind a wall) and the message sent.
