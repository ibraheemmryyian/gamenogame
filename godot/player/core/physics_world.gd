class_name PhysicsPlayerWorld
extends PlayerWorld
## The player on whatever colliders the world module builds (StaticBody3D, CSG, imported meshes with collision).
## Walls stop the capsule, floors and roofs hold it up. Where no collider is under the feet (the terrain may not
## have one), it falls back to another PlayerWorld, usually HeightfieldPlayerWorld.

var space: PhysicsDirectSpaceState3D
var fallback: PlayerWorld
var mask := 0xFFFFFFFF
var exclude: Array[RID] = []
const STEP := 0.6        # what you can walk up without jumping, as on the web client
const BODY_H := 1.75


func _init(p_space: PhysicsDirectSpaceState3D, p_fallback: PlayerWorld = null, p_mask := 0xFFFFFFFF) -> void:
	space = p_space; fallback = p_fallback if p_fallback else PlayerWorld.new(); mask = p_mask


func _ray(a: Vector3, b: Vector3) -> Dictionary:
	var q := PhysicsRayQueryParameters3D.create(a, b, mask, exclude)
	q.hit_back_faces = false
	return space.intersect_ray(q)


func ground_at(x: float, z: float, y: float) -> float:
	var g := fallback.ground_at(x, z, y)
	var hit := _ray(Vector3(x, y + STEP, z), Vector3(x, minf(y, g) - 2.0, z))
	if not hit.is_empty() and hit.normal.y > 0.55:
		return maxf(hit.position.y, g) if hit.position.y < y + STEP else g
	return g


func raycast(a: Vector3, b: Vector3) -> float:
	var t := fallback.raycast(a, b)
	var hit := _ray(a, a.lerp(b, t))
	if hit.is_empty():
		return t
	var L := a.distance_to(b)
	return a.distance_to(hit.position) / L if L > 0.0 else 0.0


func is_water(x: float, z: float) -> bool:
	return fallback.is_water(x, z)


func move(pos: Vector3, dx: float, dz: float, r: float) -> Vector2:
	var p2 := fallback.move(pos, dx, dz, r)
	var motion := Vector3(p2.x - pos.x, 0.0, p2.y - pos.z)
	var shape := CapsuleShape3D.new()
	shape.radius = r; shape.height = maxf(2.0 * r + 0.05, BODY_H - STEP)
	var params := PhysicsShapeQueryParameters3D.new()
	params.shape = shape; params.collision_mask = mask; params.exclude = exclude; params.margin = 0.02
	var at := Vector3(pos.x, pos.y + STEP + shape.height * 0.5, pos.z)
	for _i in 3:
		if motion.length_squared() < 1e-10:
			break
		params.transform = Transform3D(Basis(), at)
		params.motion = motion
		var r2 := space.cast_motion(params)
		var safe: float = r2[0]
		at += motion * safe
		if safe >= 1.0:
			motion = Vector3.ZERO
			break
		params.transform = Transform3D(Basis(), at + motion * float(r2[1]))
		params.motion = Vector3.ZERO
		var info := space.get_rest_info(params)
		var rest := motion * (1.0 - safe)
		if info.is_empty():
			break
		var n: Vector3 = info.normal; n.y = 0.0
		if n.length_squared() < 1e-6:
			break
		n = n.normalized()
		motion = rest - n * rest.dot(n)
	return Vector2(at.x, at.z)
