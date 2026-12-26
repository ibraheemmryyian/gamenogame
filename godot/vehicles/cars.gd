## The abandoned cars of z1, as the web game has them: parked where worldgen left them, resting on
## their four wheels (carPose from PR #3), solid to walk into, and searchable. Searching is the server's
## `interact {kind: "car", id}`; it rolls the loot, may set off the alarm and answers with toasts.
## The web build has no driving; see vehicles/README.md.
##
##   var cars := preload("res://vehicles/cars.gd").new()
##   cars.net = network_client              # send(type: String, body: Dictionary) -> bool
##   cars.build(func(x, z): return world.height_at(x, z))
##   add_child(cars)
extends Node3D

const Pose := preload("res://vehicles/car_pose.gd")
const Models := preload("res://vehicles/car_models.gd")

const PROMPT_REACH := 3.2  # client/src/player.js findTarget: a car is offered within 3.2 m of the eye
const PROMPT_SLACK := 1.7  # how far off the crosshair it may be
const SERVER_REACH := 3.6  # server/game/loot.js car(): further than this is "Too far away"
const HOLD := 1.5          # seconds the use key is held to search

var net
var collide := true
var cars: Array = []       # {id, model, x, y, z, rot, tint, alarm, size, pose}
var specs: Dictionary = {}
var paint: Array = []
var _bodies: Node3D


## load the cars (vehicles/data/cars.json, written by tools/godot/export-cars.mjs) and set them on the ground
func build(height: Callable, path := "res://vehicles/data/cars.json") -> void:
	var d: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(path))
	specs = d.specs; paint = d.paint; cars = []
	for c in d.cars:
		var spec: Dictionary = specs.get(c.model, specs.car_sedan)
		var size := Models.size_of(spec)
		var car := {"id": int(c.id), "model": c.model, "x": float(c.x), "y": float(c.y), "z": float(c.z), "rot": float(c.rot), "tint": int(c.tint), "alarm": bool(c.alarm), "size": size}
		car.pose = Pose.pose(height, car.x, car.z, car.rot, size)
		cars.append(car)
	_draw()
	if collide: _collide()


func _draw() -> void:
	for ch in get_children(): ch.queue_free()
	var mats := Models.materials()
	for model in specs:
		var list := cars.filter(func(c): return c.model == model)
		if list.is_empty(): continue
		var mesh := Models.build(specs[model])
		var order := ["paint", "glass", "tyre", "trim"]
		for i in mesh.get_surface_count(): mesh.surface_set_material(i, mats[order[i]])
		var mm := MultiMesh.new(); mm.transform_format = MultiMesh.TRANSFORM_3D; mm.use_colors = true; mm.mesh = mesh; mm.instance_count = list.size()
		for i in list.size():
			var c: Dictionary = list[i]; var p: Array = paint[c.tint % paint.size()]
			mm.set_instance_transform(i, Transform3D(c.pose.basis, c.pose.origin))
			mm.set_instance_color(i, Color(p[0], p[1], p[2]))
		var mi := MultiMeshInstance3D.new(); mi.name = model; mi.multimesh = mm; add_child(mi)
	_shade()


## under a car almost no sky is visible, which the sun's shadow alone does not show on an overcast day
func _shade() -> void:
	var quad := QuadMesh.new(); quad.size = Vector2(1, 1); quad.orientation = PlaneMesh.FACE_Y
	var sh := Shader.new()
	sh.code = "shader_type spatial;\nrender_mode unshaded, depth_draw_never, cull_disabled;\nvoid fragment() {\n\tvec2 q = UV;\n\tvec2 e = smoothstep(vec2(0.0), vec2(0.34, 0.2), min(q, 1.0 - q));\n\tALBEDO = vec3(0.012);\n\tALPHA = 0.86 * e.x * e.y;\n}\n"
	var mat := ShaderMaterial.new(); mat.shader = sh; mat.render_priority = -1; quad.material = mat
	var mm := MultiMesh.new(); mm.transform_format = MultiMesh.TRANSFORM_3D; mm.mesh = quad; mm.instance_count = cars.size()
	for i in cars.size():
		var c: Dictionary = cars[i]; var b: Basis = c.pose.basis; var s: Array = c.size
		var basis := Basis(b.x * s[0] * 1.22, b.y, b.z * s[2] * 1.08)
		mm.set_instance_transform(i, Transform3D(basis, Vector3(c.x, c.pose.ground + 0.012, c.z)))
	var mi := MultiMeshInstance3D.new(); mi.name = "shade"; mi.multimesh = mm; mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF; add_child(mi)


func _collide() -> void:
	_bodies = Node3D.new(); _bodies.name = "bodies"; add_child(_bodies)
	for c in cars:
		var s: Array = c.size
		var body := StaticBody3D.new(); body.name = "car_%d" % c.id; body.set_meta("car_id", c.id); body.add_to_group("cars")
		var shape := CollisionShape3D.new(); var box := BoxShape3D.new(); box.size = Vector3(s[0], s[1] * 0.92, s[2])
		shape.shape = box; shape.position = Vector3(0, s[1] * 0.46 + 0.05, 0)
		body.add_child(shape); body.transform = Transform3D(c.pose.basis, c.pose.origin)
		_bodies.add_child(body)


## The car the crosshair offers, scored as client/src/player.js findTarget scores it (lower is better),
## so the lead module can weigh it against loot, doors and people. {} when no car is in reach.
## eye = the player's eyes, cam = the camera position, dir = unit view direction.
## clear (optional): Callable(from: Vector3, to: Vector3) -> float fraction of the line that is free.
func target(eye: Vector3, cam: Vector3, dir: Vector3, player: Vector3, clear := Callable()) -> Dictionary:
	var best := {}
	for c in cars:
		if absf(c.x - player.x) >= 4 or absf(c.z - player.z) >= 4: continue
		var at := Vector3(c.x, c.y + 0.9, c.z)
		var s := score(eye, cam, dir, at, PROMPT_REACH, PROMPT_SLACK)
		if s < 0 or (not best.is_empty() and s >= best.score): continue
		if clear.is_valid() and clear.call(eye, at) < 0.9: continue
		best = {"kind": "car", "id": c.id, "name": "Abandoned car", "verb": "Search", "detail": "The alarm may still have power", "hold": HOLD, "point": at, "score": s}
	return best


## findTarget's add(): -1 when out of reach or off the crosshair, else the score
static func score(eye: Vector3, cam: Vector3, dir: Vector3, at: Vector3, reach: float, slack: float) -> float:
	var v := at - eye
	if Vector2(v.x, v.z).length() > reach or absf(v.y) > 2.6: return -1.0
	var c := at - cam; var along := c.dot(dir)
	if along <= 0: return -1.0
	var off := sqrt(maxf(0.0, c.length_squared() - along * along))
	if off > slack: return -1.0
	return off / slack + v.length() * 0.12


## held long enough: ask the server to search it
func search(id: int) -> bool:
	return net != null and net.send("interact", {"kind": "car", "id": id})


func car(id: int) -> Dictionary:
	return cars[id] if id >= 0 and id < cars.size() and cars[id].id == id else {}


## nothing car-specific comes back: loot arrives as toasts and `you`, the alarm as `sound {k: "car_alarm"}`
func on_message(_type: String, _m: Dictionary) -> bool:
	return false
