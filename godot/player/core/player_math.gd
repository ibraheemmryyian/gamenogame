class_name PlayerMath
extends RefCounted
## The web client's conventions, kept exactly so positions and angles mean the same on both clients
## and on the server: yaw 0 faces +z, yaw grows towards +x, pitch up is positive. World units are metres.

const ANIM := {IDLE = 0, MOVE = 1, SNEAK = 2, AIM = 3, FIRE = 4, MELEE = 5, RELOAD = 6, USE = 7, DOWN = 8, DEAD = 9, SIT = 10, WORK = 11}
const AF := {NPC = 1, HOSTILE = 2, CROUCH = 4, LIGHT = 8, AIMING = 16}
const MV := {IDLE = 0, SNEAK = 1, WALK = 2, RUN = 3}


static func forward(yaw: float) -> Vector2:
	return Vector2(sin(yaw), cos(yaw))


## the right of a player facing yaw (facing east, right is south)
static func right_of(yaw: float) -> Vector2:
	return Vector2(-cos(yaw), sin(yaw))


static func look_dir(yaw: float, pitch: float) -> Vector3:
	return Vector3(sin(yaw) * cos(pitch), sin(pitch), cos(yaw) * cos(pitch))


static func dir_to(a: Vector3, b: Vector3) -> Vector3:
	var d := b - a
	var l := d.length()
	return d / l if l > 0.0 else Vector3(0, 0, 1)


## the yaw a Godot node needs so that its -Z axis looks along the game's yaw
static func node_yaw(yaw: float) -> float:
	return yaw + PI


static func wrap_angle(a: float) -> float:
	return atan2(sin(a), cos(a))


static func damp(rate: float, dt: float) -> float:
	return 1.0 - exp(-dt * rate)


## Nearest body on a ray among upright capsules {x, y, z, h, r, ...}; returns {t, item} or {}.
## Same test as rayCapsules in client/src/player.js: horizontal circle, vertical span from y - 0.1 to y + h.
static func ray_capsules(o: Vector3, d: Vector3, max_t: float, items: Array) -> Dictionary:
	var best := {}
	var hd := d.x * d.x + d.z * d.z
	if hd < 1e-6:
		return best
	for it in items:
		var ox: float = it.x - o.x
		var oz: float = it.z - o.z
		var t := (ox * d.x + oz * d.z) / hd
		if t < 0.0 or t > max_t or (not best.is_empty() and t > best.t):
			continue
		var mx: float = o.x + d.x * t - it.x
		var mz: float = o.z + d.z * t - it.z
		var y: float = o.y + d.y * t
		if mx * mx + mz * mz < it.r * it.r and y > it.y - 0.1 and y < it.y + it.h:
			best = {"t": t, "item": it}
	return best


## Where the crosshair rests: the camera ray, started level with the player (never behind),
## stopped by the world or by the first body. Returns {p, t, hit}.
static func aim_point(world, cam: Dictionary, bodies: Array, max_t := 300.0) -> Dictionary:
	var o: Vector3 = cam.pos
	var d: Vector3 = cam.dir
	var skip := o.distance_to(cam.eye)
	var s := o + d * skip
	var t: float = world.raycast(s, s + d * max_t) * max_t
	var hit := ray_capsules(s, d, t, bodies)
	if not hit.is_empty():
		t = hit.t
	t = maxf(t, 1.0)
	return {"p": s + d * t, "t": t, "hit": hit.get("item", null)}
