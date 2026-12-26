## The GDScript timber rules give the same answers as shared/timber.js.
## Golden answers: building/tests/fixtures/timber.json (regenerate with node tools/godot/timber-fixtures.mjs).
extends RefCounted

const Rules := preload("res://building/timber_rules.gd")
const World := preload("res://building/tests/timber_test_world.gd")

var runner
var fx: Dictionary


func _fixture() -> Dictionary:
	if fx.is_empty(): fx = JSON.parse_string(FileAccess.get_file_as_string("res://building/tests/fixtures/timber.json"))
	return fx


func _same3(a: Array, b: Array, tol := 2e-3) -> bool:
	return absf(a[0] - b[0]) <= tol and absf(a[1] - b[1]) <= tol and absf(a[2] - b[2]) <= tol


func _site() -> Array:
	var T = Rules.new(World.new())
	var n := 0
	for s in _fixture().steps:
		if s.added != null:
			var p: Dictionary = s.res.piece.duplicate(true); p.id = s.added; p.hp = 480.0 if p.k == "log" else (90.0 if p.k == "plank" else 460.0)
			T.add(p)
	return [T]


func test_proposals_match() -> void:
	var T = Rules.new(World.new())
	var same := 0; var total := 0; var t0 := Time.get_ticks_usec()
	for s in _fixture().steps:
		var i: Dictionary = s.input; var held: Dictionary = i.held.duplicate(); held.q = int(held.q); held.n = int(held.n)
		var g = T.propose(held, i.mode, i.o, i.d, i.yaw, i.turn, i.feet)
		total += 1
		if s.res == null:
			runner.check(g == null, "step %d: expected nothing, got %s" % [total, g])
		elif runner.check(g != null, "step %d: expected %s, got nothing" % [total, s.res.label]):
			var e: Dictionary = s.res; var ok := true
			ok = runner.check(g.label == e.label, "step %d label %s vs %s" % [total, g.label, e.label]) and ok
			ok = runner.check(str(g.why) == str(e.why), "step %d why %s vs %s" % [total, g.why, e.why]) and ok
			ok = runner.check(g.piece.k == e.piece.k and int(g.piece.q) == int(e.piece.q), "step %d piece kind" % total) and ok
			ok = runner.check(_same3(g.piece.a, e.piece.a) and _same3(g.piece.b, e.piece.b), "step %d ends %s %s vs %s %s" % [total, g.piece.a, g.piece.b, e.piece.a, e.piece.b]) and ok
			ok = runner.check(runner.near(g.cost, e.cost, 1e-3), "step %d cost %f vs %f" % [total, g.cost, e.cost]) and ok
			if e.piece.has("u"): ok = runner.check(_same3(g.piece.u, e.piece.u), "step %d plank side" % total) and ok
			if ok: same += 1
		if s.added != null: # follow the JS site exactly, so one difference does not spread
			var p: Dictionary = s.res.piece.duplicate(true); p.id = s.added; p.hp = 480.0 if p.k == "log" else (90.0 if p.k == "plank" else 460.0)
			T.add(p)
		runner.check(T.pieces.size() == int(s.count), "step %d piece count" % total)
	print("    %d of %d proposals identical, %.1f ms each" % [same, total, (Time.get_ticks_usec() - t0) / 1000.0 / total])


func test_surface_and_rays() -> void:
	var T = _site()[0]; var f := _fixture()
	for c in f.checks:
		var y: float = T.surface(c.x, c.z, T.ground(c.x, c.z) + 4)
		if c.surface == null: runner.check(not is_finite(y), "surface at %s,%s should be none, got %f" % [c.x, c.z, y])
		else:
			runner.check(runner.near(y, c.surface, 1e-4), "surface at %s,%s: %f vs %f" % [c.x, c.z, y, c.surface])
			runner.check(T.stood != null and int(T.stood.id) == int(c.stood), "stood on %s vs %s" % [T.stood.id if T.stood else null, c.stood])
	for r in f.rays:
		var h = T.hit(r.o[0], r.o[1], r.o[2], r.e[0], r.e[1], r.e[2])
		if r.hit == null: runner.check(h == null, "ray %s should miss, hit %s" % [r.o, h.id if h else null])
		elif runner.check(h != null, "ray %s should hit %s" % [r.o, r.hit.id]):
			runner.check(int(h.id) == int(r.hit.id) and runner.near(h.f, r.hit.f, 1e-5) and runner.near(h.s, r.hit.s, 1e-4), "ray hit %s %f vs %s %f" % [h.id, h.f, r.hit.id, r.hit.f])


func test_support_and_dependents() -> void:
	var T = _site()[0]
	for s in _fixture().settle:
		var deps: Array = T.dependents([int(s.id)]).keys(); deps.sort()
		var want: Array = s.deps.map(func(v): return int(v))
		runner.check(deps == want, "dependents of %d: %s vs %s" % [s.id, deps, want])


func test_axe() -> void:
	var T = _site()[0]
	for c in _fixture().cuts:
		var p: Dictionary = T.pieces[int(c.id)]
		var got = Rules.cut_at(p, c.s)
		if c.cut == null: runner.check(got == null, "cut_at %d should be none" % c.id); continue
		if not runner.check(got != null and got.m == c.cut.m and int(got.at) == int(c.cut.at) and int(got.blows) == int(c.cut.blows), "cut_at %d: %s vs %s" % [c.id, got, c.cut]): continue
		var parts: Array = Rules.cut_piece(p, got.m, got.at)
		runner.check(parts.size() == c.pieces.size(), "cut %d parts" % c.id)
		var m_in: float = Rules.mass(p); var m_out := 0.0
		for k in parts.size():
			m_out += Rules.mass(parts[k])
			runner.check(_same3(parts[k].a, c.pieces[k].a, 1e-4) and _same3(parts[k].b, c.pieces[k].b, 1e-4) and int(parts[k].q) == int(c.pieces[k].q), "cut %d part %d" % [c.id, k])
		runner.check(m_in == m_out, "cut %d keeps the wood: %f vs %f" % [c.id, m_in, m_out])
		var kinds := ["door", "window"]
		for k in 2:
			var o = T.opening_at(p, c.s, kinds[k]); var e = c.open[k]
			if e == null: runner.check(o == null, "opening %s at %d should be none" % [kinds[k], c.id])
			elif runner.check(o != null, "opening %s at %d expected" % [kinds[k], c.id]):
				var list: Array = o.list.map(func(q): return [int(q.p.id), int(q.from), int(q.to)])
				var want: Array = e.list.map(func(q): return [int(q[0]), int(q[1]), int(q[2])])
				runner.check(list == want and int(o.tall) == int(e.tall) and runner.near(o.y0, e.y0) and runner.near(o.y1, e.y1), "opening %s at %d: %s vs %s" % [kinds[k], c.id, list, want])


func test_push_bodies() -> void:
	var T = _site()[0]
	for c in _fixture().pushes:
		var e := {"x": float(c.x), "z": float(c.z)}
		var moved: bool = T.push(e, 0.32, T.ground(c.x, c.z))
		runner.check(moved == bool(c.moved) and runner.near(e.x, c.ox) and runner.near(e.z, c.oz), "push at %s,%s: %s %f %f vs %s %f %f" % [c.x, c.z, moved, e.x, e.z, c.moved, c.ox, c.oz])


func test_loose_and_form() -> void:
	var f := _fixture()
	var loose := [{"id": 1, "k": "log", "q": 4, "x": 1.0, "y": 21.0, "z": 2.0, "yaw": 0.7, "pit": 0.1}, {"id": 2, "k": "plank", "q": 2, "x": -1.0, "y": 20.5, "z": 0.0, "yaw": 2.1, "pit": 0.0}]
	for i in loose.size():
		var ends: Array = Rules.loose_ends(loose[i])
		runner.check(_same3(ends[0], f.looseRes[i][0], 1e-5) and _same3(ends[1], f.looseRes[i][1], 1e-5), "loose ends %d" % i)
	var h = Rules.hit_loose(loose, [0.0, 21.5, 0.0], [0.6, -0.1, 0.79], 5)
	if f.looseHit == null: runner.check(h == null, "loose hit should miss")
	else: runner.check(h != null and int(h.l.id) == int(f.looseHit.id) and runner.near(h.f, f.looseHit.f, 1e-5), "loose hit")
	for i in f.wellFormed.size():
		var p: Dictionary = f.wellFormed[i].duplicate(true)
		var got = Rules.new(World.new()).check(p)
		runner.check(str(got) == str(f.formChecks[i]), "check %d: %s vs %s" % [i, got, f.formChecks[i]])


func test_closed_edges_match() -> void:
	var T = _site()[0]; var f := _fixture()
	var got := []
	for k in T.owned: got.append([int(k), int(T.owned[k].kind), 1 if T.owned[k].main else 0, snappedf(T.owned[k].h, 1e-6)])
	got.sort_custom(func(a, b): return a[0] < b[0])
	runner.check(got.size() == f.owned.size(), "closed edges: %d vs %d" % [got.size(), f.owned.size()])
	var bad := 0
	for i in mini(got.size(), f.owned.size()):
		var e: Array = f.owned[i]
		if got[i][0] != int(e[0]) or got[i][1] != int(e[1]) or got[i][2] != int(e[2]) or absf(got[i][3] - e[3]) > 1e-4: bad += 1
	runner.check(bad == 0, "%d closed edges differ" % bad)
	runner.check(T.low.size() == f.low.size(), "low floors: %d vs %d" % [T.low.size(), f.low.size()])
