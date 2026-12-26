## Blueprints snap and refuse exactly as client/src/build.js does on the real map.
## Golden answers: building/tests/fixtures/blueprints.json (node tools/godot/blueprint-fixtures.mjs).
extends RefCounted

const Adapter := preload("res://building/world_adapter.gd")
const Blueprints := preload("res://building/blueprints.gd")

var runner


## a fresh copy of the lead's World (core/world.gd), as the game has it
static func world():
	var W = load("res://core/world.gd").new(); W._ready()
	return W


func _bp():
	var f: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://building/tests/fixtures/blueprints.json"))
	var W = world()
	var bp = Blueprints.new(Adapter.new(W)); bp.set_meta("world_node", W)
	for S in f.structs: bp.set_struct(S.duplicate(true))
	return [bp, f]


func test_snap_and_why_not_match() -> void:
	var r: Array = _bp(); var bp = r[0]; var f: Dictionary = r[1]; var same := 0
	for c in f.cases:
		var d: Dictionary = bp.defs[c.id]; var pl: Dictionary = c.player
		var player := {"x": float(pl.x), "z": float(pl.z), "node": int(pl.node), "yaw": float(pl.yaw)}
		var dx: float = c.aim[0] - player.x; var dz: float = c.aim[1] - player.z; var dist := Vector2(dx, dz).length(); var k := 6.0 / dist if dist > 6 else 1.0
		var p = bp.snap(d, player.x + dx * k, player.z + dz * k, int(c.rot), player.node)
		var why = bp.why_not(d, p, player)
		var ok := true
		if c.at == null: ok = runner.check(p == null, "%s: snap should find nothing, got %s" % [c.id, p]) and ok
		else: ok = runner.check(p != null and p.x == int(c.at.x) and p.z == int(c.at.z) and p.rot == int(c.at.rot) and p.node == int(c.at.node), "%s snap %s vs %s" % [c.id, p, c.at]) and ok
		ok = runner.check(str(why) == str(c.why), "%s at %s: %s vs %s" % [c.id, c.at, why, c.why]) and ok
		if ok: same += 1
	print("    %d of %d blueprint cases identical" % [same, f.cases.size()])
	runner.check(bp.rot_from_yaw(0.1) == 2 and bp.rot_from_yaw(1.6) == 1 and bp.rot_from_yaw(3.1) == 0 and bp.rot_from_yaw(-1.6) == 3, "rot from yaw")
	bp.get_meta("world_node").free()


func test_centres_and_messages() -> void:
	var r: Array = _bp(); var bp = r[0]; var f: Dictionary = r[1]
	for c in f.centres:
		var got: Vector3 = bp.centre(bp.structs[int(c.id)])
		runner.check(absf(got.x - c.c.x) < 1e-6 and absf(got.z - c.c.z) < 1e-6, "centre of %d: %s vs %s" % [c.id, got, c.c])
	# a built log wall closes its edges; taking it away restores them
	var wall = null
	for S in bp.structs.values():
		if bp.defs[S.def].place == "edge" and bp.is_built(S) and not S.get("open", false): wall = S; break
	if runner.check(wall != null, "a standing wall in the fixture"):
		var g = bp.placed(bp.defs[wall.def], wall); var e: Array = g.edges[0]
		runner.check(bp.world.edge(e[0], e[1]) == 8, "built wall closes its edge")
		bp.on_message("structGone", {"id": wall.id})
		runner.check(bp.world.edge(e[0], e[1]) == 0 and not bp.structs.has(wall.id), "taken away, the edge is open again")
	# prompts read like the web client's
	var plan := {"id": 1, "def": "wall_log", "x": 800, "z": 800, "rot": 0, "done": 1, "need": 3, "hp": 300.0, "y": 0.0}
	var a: Dictionary = bp.action(plan)
	runner.check(a.name == "Log Wall (plan)" and a.verb == "Hammer in" and a.act == "hammer" and a.detail.begins_with("1 of 3 pieces in place. Each blow carries"), "plan prompt: %s" % a)
	runner.check(bp.use_message(a) == ["hammer", {"id": 1}], "hammering a plan sends hammer")
	var gate := {"id": 2, "def": "gate", "x": 800, "z": 800, "rot": 0, "done": 4, "need": 4, "hp": 400.0, "open": true}
	var g2: Dictionary = bp.action(gate)
	runner.check(g2.verb == "Close" and g2.detail == "50% intact", "open, damaged gate: %s" % g2)
	runner.check(bp.use_message(g2) == ["interact", {"kind": "struct", "id": 2}], "using a gate sends interact")
	bp.start("campfire"); var none = bp.place_message()
	runner.check(none.has("why"), "nothing to place before aiming")
	bp.get_meta("world_node").free()
