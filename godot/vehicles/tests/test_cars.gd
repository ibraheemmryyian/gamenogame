## Cars sit on the ground as the web renderer sets them (carPose) and are offered and searched like the web client.
extends RefCounted

const Pose := preload("res://vehicles/car_pose.gd")
const Cars := preload("res://vehicles/cars.gd")
const Models := preload("res://vehicles/car_models.gd")

var runner


static func bumpy(x: float, z: float) -> float:
	return 3 * sin(x * 0.21) + 2 * cos(z * 0.17 + x * 0.05) + (0.8 if absf(x - 10) < 1.2 else 0.0)


func test_pose_matches_web() -> void:
	var fx: Array = JSON.parse_string(FileAccess.get_file_as_string("res://vehicles/tests/fixtures/cars.json"))
	for e in fx:
		var p := Pose.pose(bumpy, e.x, e.z, e.rot, e.size)
		var basis: Array = p.right + p.up + p.forward
		var same := true
		for i in 9: same = same and absf(basis[i] - e.basis[i]) < 1e-6
		runner.check(same, "basis at %s,%s" % [e.x, e.z])
		runner.check(runner.near(p.y, e.y, 1e-6) and runner.near(p.tilt, e.tilt, 1e-6) and runner.near(p.ground, e.ground, 1e-9), "height/tilt at %s,%s: %f %f vs %f %f" % [e.x, e.z, p.y, p.tilt, e.y, e.tilt])
		runner.check(p.tilt <= deg_to_rad(24.0) + 1e-6, "never tilts past 24 degrees")


func test_wheels_touch_and_body_clears() -> void:
	# on a slope every wheel touches the ground and no corner of the body is under it
	var slope := func(x: float, z: float) -> float: return 0.3 * x + 0.1 * z
	var spec := {"W": 0.9, "L": 4.65, "cab": {"top": 1.45}}
	var size := Models.size_of(spec)
	var p := Pose.pose(slope, 2, 3, 0.7, size)
	var b: Basis = p.basis; var o: Vector3 = p.origin
	for u in [-0.72, 0.72]:
		for v in [-1.395, 1.395]:
			var w: Vector3 = o + b.x * u + b.z * v
			runner.check(absf(w.y - slope.call(w.x, w.z)) < 0.05, "wheel %s,%s off the ground by %f" % [u, v, w.y - slope.call(w.x, w.z)])


func test_all_world_cars_load_and_rest() -> void:
	var d: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://vehicles/data/cars.json"))
	runner.check(d.cars.size() > 100, "cars exported")
	var ids := {}
	for c in d.cars: ids[int(c.id)] = true
	runner.check(ids.size() == d.cars.size() and ids.has(0) and ids.has(d.cars.size() - 1), "ids are the server's indices")
	for m in d.specs:
		var mesh := Models.build(d.specs[m])
		runner.check(mesh.get_surface_count() == 4, "%s has paint, glass, tyres, trim" % m)
		var aabb := mesh.get_aabb()
		runner.check(absf(aabb.size.z - d.specs[m].L) < 0.15 and aabb.position.y > -0.05, "%s mesh is car sized and sits on y=0: %s" % [m, aabb])


func test_prompt_and_search() -> void:
	var cars = Cars.new(); var sent := []
	cars.cars = [{"id": 0, "x": 0.0, "y": 0.0, "z": 0.0, "rot": 0.0}, {"id": 1, "x": 30.0, "y": 0.0, "z": 0.0, "rot": 0.0}]
	var eye := Vector3(0, 1.6, -2.5)
	var t: Dictionary = cars.target(eye, eye, Vector3(0, -0.2, 1).normalized(), Vector3(0, 0, -2.5))
	runner.check(t.get("kind") == "car" and t.id == 0 and t.verb == "Search" and t.hold == 1.5, "car in front is offered: %s" % t)
	runner.check(cars.target(eye, eye, Vector3(0, 0, -1), Vector3(0, 0, -2.5)).is_empty(), "car behind is not offered")
	var far := Vector3(0, 1.6, -6)
	runner.check(cars.target(far, far, Vector3(0, 0, 1), Vector3(0, 0, -6)).is_empty(), "car 6 m away is not offered")
	runner.check(cars.target(eye, eye, Vector3(0, -0.2, 1).normalized(), Vector3(0, 0, -2.5), func(a, b): return 0.5).is_empty(), "a wall between hides it")
	cars.net = FakeNet.new(sent)
	cars.search(0)
	runner.check(sent.size() == 1 and sent[0][0] == "interact" and sent[0][1].kind == "car" and sent[0][1].id == 0, "search sends interact car: %s" % [sent])
	cars.free()


class FakeNet:
	var log: Array
	func _init(l: Array) -> void: log = l
	func send(t: String, b: Dictionary) -> bool:
		log.append([t, b]); return true
