extends SceneTree
## Checks the GDScript ports against answers from the JavaScript code (tools/godot-fixtures.mjs).
## Run: godot --headless --path godot --script res://tests/run_tests.gd    (exit code 0 = all passed)
## Modules may add their own test files here as tests/test_<module>.gd with a static run(t) -> void using t.check().
## A test file that extends SceneTree is a suite of its own and is skipped here: run it with --script.

const FX := "res://tests/fixtures/"
var failed := 0
var passed := 0


func check(ok: bool, what: String) -> void:
	if ok: passed += 1
	else:
		failed += 1
		if failed <= 25: printerr("FAIL: " + what)


func near(a: float, b: float, eps := 2e-3) -> bool: return absf(a - b) <= eps


func _init() -> void:
	var ex: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(FX + "expect.json"))
	_protocol(ex)
	_world(ex)
	for f in DirAccess.get_files_at("res://tests"):
		if f.begins_with("test_") and f.ends_with(".gd"):
			var s = load("res://tests/" + f)
			check(s != null and s.can_instantiate(), f + " loads")
			if s == null or not s.can_instantiate(): continue
			if s.get_instance_base_type() == &"SceneTree": continue  # a suite of its own, run it separately with --script
			if s.get_script_method_list().any(func(m): return m.name == "run"): s.run(self)
	print("%d passed, %d failed" % [passed, failed])
	quit(1 if failed else 0)


func _protocol(ex: Dictionary) -> void:
	var P = load("res://core/protocol.gd")
	var z: Dictionary = P.decode_zombies(FileAccess.get_file_as_bytes(FX + "zombies.bin"))
	check(z.full == ex.zombies.full and near(z.time, ex.zombies.time) and z.count == ex.zombies.list.size(), "zombie header")
	for i in z.count:
		var e: Array = ex.zombies.list[i]  # id, x, y, z, yaw, state, type, speed, flags
		check(z.id[i] == int(e[0]) and near(z.pos[i].x, e[1]) and near(z.pos[i].y, e[2]) and near(z.pos[i].z, e[3]) and near(z.yaw[i], e[4]) and z.state[i] == int(e[5]) and z.type[i] == int(e[6]) and near(z.speed[i], e[7]) and z.flags[i] == int(e[8]), "zombie record %d" % i)
	var a: Dictionary = P.decode_actors(FileAccess.get_file_as_bytes(FX + "actors.bin"))
	check(near(a.time, ex.actors.time) and a.list.size() == ex.actors.list.size(), "actor header")
	for i in a.list.size():
		var e: Array = ex.actors.list[i]; var g: Dictionary = a.list[i]
		check(g.id == int(e[0]) and near(g.x, e[1]) and near(g.y, e[2]) and near(g.z, e[3]) and near(g.yaw, e[4]) and near(g.pitch, e[5]) and g.anim == int(e[6]) and g.flags == int(e[7]) and g.held == int(e[8]) and g.hp == int(e[9]) and near(g.speed, e[10]), "actor record %d" % i)


func _world(ex: Dictionary) -> void:
	var S = load("res://core/world.gd")
	check(S != null and S.can_instantiate(), "core/world.gd loads")
	if S == null or not S.can_instantiate(): return
	var W: Node = S.new(); W._ready()
	check(W.loaded and W.seed == int(ex.seed), "world loads with the fixture seed")
	for i in ex.queries.size():
		var q: Dictionary = ex.queries[i]; var p: Array = q.p; var x: float = p[0]; var y: float = p[1]; var z: float = p[2]
		check(near(W.height_at(x, z), q.height), "height %d" % i)
		var n: int = W.node_at(x, z, y)
		check(n == int(q.node), "node_at %d: %d vs %d" % [i, n, int(q.node)])
		check(near(W.node_y(n, x, z), q.nodeY), "node_y %d" % i)
		check(W.cell_x(n) == int(q.cell[0]) and W.cell_z(n) == int(q.cell[1]) and W.floor_of(n) == int(q.floor), "cell and floor %d" % i)
		for d in 4:
			check(W.neighbor(n, d) == int(q.nb[d]), "neighbor %d dir %d" % [i, d])
			check(W.can_pass(n, d) == bool(q.pass[d]), "can_pass %d dir %d" % [i, d])
		var e := {x = x, z = z, node = n}; W.move(e, float(q.move.d[0]), float(q.move.d[1]))
		check(near(e.x, q.move.to[0]) and near(e.z, q.move.to[1]) and e.node == int(q.move.node), "move %d: %.3f,%.3f vs %s" % [i, e.x, e.z, str(q.move.to)])
		var t: Array = q.ray.to
		check(near(W.raycast(x, y, z, t[0], t[1], t[2]), q.ray.f), "raycast %d: %.4f vs %.4f" % [i, W.raycast(x, y, z, t[0], t[1], t[2]), q.ray.f])
	W.free()
