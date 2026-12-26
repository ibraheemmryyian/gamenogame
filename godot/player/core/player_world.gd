class_name PlayerWorld
extends RefCounted
## What the player needs to know about the world. The motor, the camera and the aim only talk to this,
## so the world module can plug in whatever it builds: the heightfield below, Godot physics (PhysicsPlayerWorld),
## or a port of shared/world.js with doors, windows and storeys (the closest match to the server).
##
## This base class is an endless flat plain at y = 0 with no walls: enough for tests and for trying out the feel.

## Floor under (x, z) for someone whose feet are at about y. Indoors that picks the storey, outdoors it is the terrain.
func ground_at(x: float, z: float, _y: float) -> float:
	return 0.0


## Move a body of radius r at pos by (dx, dz), sliding along anything solid. Returns the new x, z.
func move(pos: Vector3, dx: float, dz: float, _r: float) -> Vector2:
	return Vector2(pos.x + dx, pos.z + dz)


## Fraction 0..1 of the segment a->b that is clear (1 = nothing in the way).
func raycast(_a: Vector3, _b: Vector3) -> float:
	return 1.0


## Like raycast, but glass and window frames stop it too, so the camera never leaves the room.
func camera_ray(a: Vector3, b: Vector3) -> float:
	return raycast(a, b)


func is_water(_x: float, _z: float) -> bool:
	return false


## Rise per metre in the direction (dx, dz), open ground only (stairs return their own slope or 0).
func slope_ahead(x: float, z: float, dx: float, dz: float) -> float:
	return (ground_at(x + dx * 0.8, z + dz * 0.8, 0.0) - ground_at(x, z, 0.0)) / 0.8


## A window the player at pos faces closely, as {dir: Vector2 (unit, through the window), at: Vector2 (centre of
## the opening), broken: bool}; {} for none. Broken windows can be climbed through with Space.
func window_ahead(_pos: Vector3, _yaw: float) -> Dictionary:
	return {}


## Broken windows block walking (they need a vault). Worlds with windows override this during the vault.
func move_vault(pos: Vector3, dx: float, dz: float, r: float) -> Vector2:
	return move(pos, dx, dz, r)
