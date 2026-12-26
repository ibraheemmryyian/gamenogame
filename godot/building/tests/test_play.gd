## Building in play, end to end on the real map, with the stand-in yard playing the server: shoulder logs,
## lay a wall course on course until it closes the ground's cell edges (so a blueprint there is refused, as the
## server's PvP rule does), cut a log with the axe, take one back, and the use prompt in between.
extends RefCounted

const Adapter := preload("res://building/world_adapter.gd")
const Rules := preload("res://building/timber_rules.gd")
const Play := preload("res://building/timber_play.gd")
const Blueprints := preload("res://building/blueprints.gd")
const Yard := preload("res://building/offline_yard.gd")

var runner


func _setup() -> Dictionary:
	var W = load("res://core/world.gd").new(); W._ready()
	var A = Adapter.new(W); var rules = Rules.new(A); W.timber = rules
	var bp = Blueprints.new(A); var play = Play.new(rules)
	var data: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://building/data/buildables.json"))
	var yard = Yard.new(A, bp.defs); play.net = yard; play.me = yard.me; play.noise = data.noise
	var me := {"x": 0.0, "y": 0.0, "z": 0.0, "yaw": 0.0}
	yard.player = func(): return me
	yard.message.connect(func(t, m):
		if not play.on_message(t, m):
			if t == "struct": bp.set_struct(m)
			elif t == "structGone": bp.remove_struct(int(m.id)))
	# an open, level spot of ground away from the haven
	for i in 400:
		var x := -300.0 + (i % 20) * 9.0; var z := 120.0 + (i / 20) * 9.0
		var g: float = W.height_at(x, z)
		var probe := {"k": "log", "q": 4, "a": [x, g + 0.18, z], "b": [x + 3.2, g + 0.18, z]}
		var flat := absf(W.height_at(x + 3.2, z) - g) < 0.12 and absf(W.height_at(x, z + 3) - g) < 0.12
		if flat and rules.check(probe.duplicate(true)) == null and rules.check({"k": "log", "q": 4, "a": [x, g + 0.18, z + 2.5], "b": [x + 3.2, g + 0.18, z + 2.5]}) == null:
			me.x = x + 1.6; me.z = z - 2.2; me.y = g; break
	return {"W": W, "rules": rules, "play": play, "bp": bp, "yard": yard, "me": me}


## the camera behind the player's eyes, looking at a point
static func cam_at(me: Dictionary, at: Vector3) -> Dictionary:
	var eye := Vector3(me.x, me.y + 1.55, me.z); var d := (at - eye).normalized()
	return {"pos": eye - d * 0.2, "dir": d, "eye": eye}


func _aim(s: Dictionary, at: Vector3) -> void:
	var me: Dictionary = s.me; var c := cam_at(me, at); me.yaw = atan2(c.dir.x, c.dir.z)
	s.play.tick = 0.0; s.play.update(0.016, c, me, true)


func test_lay_a_wall_that_closes_the_ground() -> void:
	var s := _setup(); var play = s.play; var yard = s.yard; var me: Dictionary = s.me; var W = s.W
	runner.check(me.y != 0.0, "found open ground to build on")
	yard.stock(me.x, me.z, 0.0)
	runner.check(play.loose.size() == 16, "the yard laid out wood: %d" % play.loose.size())
	# walk up to the logs and shoulder one
	var logs: Array = play.loose.values().filter(func(l): return l.k == "log" and l.q == 4)
	var l: Dictionary = logs[0]; me.x = l.x - 1.5; me.z = l.z
	var t: Dictionary = play.target(cam_at(me, Vector3(l.x, l.y, l.z)), me, {})
	runner.check(t.get("verb") == "Shoulder" and t.has("l"), "a log at your feet offers Shoulder: %s" % t)
	play.interact(t)
	runner.check(play.busy() and play.mine().size() == 1 and not play.loose.has(l.id), "the log is on the shoulder")
	# lay the first course on the ground, then keep laying on top
	var base := Vector3(me.x + 1.5, me.y, me.z + 2.0); var placed := 0; var labels := {}
	for course in 9:
		if not play.busy():
			var more: Array = play.loose.values().filter(func(x): return x.k == "log" and x.q == 4)
			if more.is_empty(): yard.stock(me.x, me.z, 0.0); more = play.loose.values().filter(func(x): return x.k == "log" and x.q == 4)
			play.interact({"kind": "timber", "id": more[0].id, "l": more[0]})
		var top := base
		for q in s.rules.pieces.values(): top = Vector3((q.a[0] + q.b[0]) / 2.0, maxf(q.a[1], q.b[1]) + 0.1, (q.a[2] + q.b[2]) / 2.0)
		_aim(s, top)
		var g = play.plan
		if not runner.check(g != null and g.why == null, "course %d has a place: %s" % [course, g]): break
		labels[g.label] = true; play.t += 1.0; play.put()
		placed += 1
	runner.check(placed >= 8, "eight courses laid: %d" % placed)
	runner.check(labels.has("Lay it on the ground") and (labels.has("Lay the next course") or labels.has("Stack it on the log")), "lay and stack: %s" % [labels.keys()])
	# the wall now closes the cell edges it crosses, and a blueprint there is refused
	var closed := 0
	for k in s.rules.owned: closed += 1 if s.rules.owned[k].main else 0
	runner.check(closed >= 2, "the wall closes the ground's cell edges: %d" % closed)
	if closed == 0: W.free(); return
	var k0: int = s.rules.owned.keys().filter(func(k): return s.rules.owned[k].main)[0]; var n: int = k0 >> 2; var d: int = k0 & 3
	runner.check(W.edge(n, d) == 8 and not W.can_pass(n, d), "World sees the closed edge: %d" % W.edge(n, d))
	var bp = s.bp; var def: Dictionary = bp.defs.wall_plank
	var x: int = n % 1536; var z: int = n / 1536
	var why = bp.why_not(def, {"x": x, "z": z, "node": n, "rot": d}, null)
	runner.check(why == "A wall is there already" or why == "Something is already here", "a blueprint over the log wall is refused: %s" % why)
	W.free()


func test_axe_take_and_door() -> void:
	var s := _setup(); var play = s.play; var yard = s.yard; var me: Dictionary = s.me
	yard.stock(me.x, me.z, 0.0)
	var l: Dictionary = play.loose.values().filter(func(x): return x.k == "log" and x.q == 4)[0]
	me.x = l.x - 1.4; me.z = l.z
	# with an axe the same log offers cuts; three blows cut it in half
	var axe := {"chop": 1}
	var t: Dictionary = play.target(cam_at(me, Vector3(l.x, l.y, l.z)), me, axe)
	runner.check(t.get("cut", false) and play.cut != null, "an axe on a log offers a cut: %s" % t)
	var before: float = 0.0
	for x in play.loose.values(): before += Rules.mass(x)
	for i in 3: runner.check(play.strike(me, []), "blow %d lands" % i)
	var after: float = 0.0
	for x in play.loose.values(): after += Rules.mass(x)
	runner.check(not play.loose.has(l.id) and before == after, "cut into pieces, no wood lost: %f -> %f" % [before, after])
	# a zombie in front stops the axe going into the wood
	var t2: Dictionary = play.target(cam_at(me, Vector3(l.x, l.y, l.z)), me, axe)
	runner.check(not play.strike(me, [{"x": me.x + sin(me.yaw) * 1.2, "y": me.y, "z": me.z + cos(me.yaw) * 1.2, "state": 3}]), "no cutting with the dead at arm's length")
	# shoulder a log, stand it in the ground as a post, then take it back
	var log2: Dictionary = play.loose.values().filter(func(x): return x.k == "log" and x.q == 4)[0]
	play.interact({"kind": "timber", "id": log2.id, "l": log2})
	play.mode = "stand"
	_aim(s, Vector3(me.x + sin(me.yaw) * 2.0, me.y, me.z + cos(me.yaw) * 2.0))
	runner.check(play.plan != null and play.plan.label.begins_with("Stand it"), "standing a log: %s" % play.plan)
	play.t += 1.0; play.put()
	var post = null
	for p in s.rules.pieces.values(): if p.up: post = p
	if runner.check(post != null, "a post stands"):
		var tt: Dictionary = play.target(cam_at(me, Vector3(post.a[0], post.a[1] + 1.4, post.a[2])), me, {})
		runner.check(tt.get("verb") == "Take back" and tt.get("hold") == 0.7, "a placed log offers Take back: %s" % tt)
		play.interact(tt)
		runner.check(not s.rules.pieces.has(post.id) and play.busy(), "taken back onto the shoulder")
	var prompt: Dictionary = play.prompt()
	runner.check(prompt.is_empty() or prompt.has("keys"), "the carry prompt lists its keys")
	s.W.free()


func test_blueprint_rises_with_hammering() -> void:
	var s := _setup(); var bp = s.bp; var yard = s.yard; var me: Dictionary = s.me
	bp.start("campfire")
	var at = bp.update(Vector3(me.x, me.y, me.z + 3.0), {"x": me.x, "z": me.z, "yaw": 0.0, "node": s.W.ground_cell(me.x, me.z)})
	runner.check(at != null and at.ok, "a campfire fits on open ground: %s %s" % [at, bp.reason])
	var m = bp.place_message()
	runner.check(m.get("t") == "build", "placing sends build: %s" % m)
	yard.send(m.t, m.body)
	runner.check(bp.structs.size() == 1, "the yard answers with the plan")
	var S: Dictionary = bp.structs.values()[0]
	var a: Dictionary = bp.action(S)
	runner.check(a.verb == "Put together" and a.act == "hammer", "a campfire is put together by hand: %s" % a)
	for i in S.need: yard.send("hammer", {"id": S.id})
	S = bp.structs.values()[0]
	runner.check(bp.is_built(S) and bp.action(S).verb == "Light", "built, it can be lit: %s" % bp.action(S))
	s.W.free()
