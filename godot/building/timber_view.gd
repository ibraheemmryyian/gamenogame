## Draws the timber: placed logs, planks and doors, wood lying loose, logs on people's shoulders, the ghost of
## where the held piece would go, the mark where the axe would bite, and the small things that make it feel
## physical (a log swinging into place, falling, creaking, chips and dust). The web client's version is
## client/src/render/timber.js; this one uses plain shapes until the art milestone brings bark and grain.
extends Node3D

const Rules := preload("res://building/timber_rules.gd")
const V := preload("res://building/v3.gd")

var play                      # timber_play.gd, for the pieces and loose wood
var hand_pos := Vector3.ZERO  # where a log on the local player's shoulder is, set every frame
var actors_at := {}           # actor id -> {x, y, z, yaw}: whose shoulders to draw logs on
var _pieces := {}             # id -> MeshInstance3D
var _loose := {}              # id -> MeshInstance3D
var _anim := {}               # node -> {kind, t, s, from: Transform3D, to: Transform3D, v}
var _shake := {}              # piece id -> true while it creaks
var _ghost: MeshInstance3D
var _pending: MeshInstance3D
var _cut: MeshInstance3D
var _shoulders: Node3D
var _mats := {}
var _meshes := {}


func _ready() -> void:
	_mats.bark = _mat(Color(0.33, 0.25, 0.18), 0.95)
	_mats.bark_worn = _mat(Color(0.24, 0.19, 0.15), 1.0)
	_mats.end = _mat(Color(0.78, 0.66, 0.48), 0.8)
	_mats.plank = _mat(Color(0.62, 0.5, 0.36), 0.85)
	_mats.plank_worn = _mat(Color(0.42, 0.35, 0.27), 0.95)
	_mats.door = _mat(Color(0.5, 0.39, 0.27), 0.85)
	_mats.ghost_ok = _ghost_mat(Color(0.55, 0.95, 0.6))
	_mats.ghost_bad = _ghost_mat(Color(1.0, 0.45, 0.35))
	_mats.pending = _ghost_mat(Color(0.9, 0.85, 0.7))
	_mats.cut = _mat(Color(1.0, 0.62, 0.2), 0.5); _mats.cut.emission_enabled = true; _mats.cut.emission = Color(1.0, 0.5, 0.1); _mats.cut.emission_energy_multiplier = 0.6
	_ghost = MeshInstance3D.new(); _ghost.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF; _ghost.visible = false; add_child(_ghost)
	_pending = MeshInstance3D.new(); _pending.visible = false; _pending.material_override = _mats.pending; add_child(_pending)
	var ring := TorusMesh.new(); ring.inner_radius = Rules.R + 0.01; ring.outer_radius = Rules.R + 0.045; ring.rings = 24; ring.ring_segments = 8
	_cut = MeshInstance3D.new(); _cut.mesh = ring; _cut.material_override = _mats.cut; _cut.visible = false; _cut.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF; add_child(_cut)
	_shoulders = Node3D.new(); _shoulders.name = "shoulders"; add_child(_shoulders)


static func _mat(c: Color, rough: float) -> StandardMaterial3D:
	var m := StandardMaterial3D.new(); m.albedo_color = c; m.roughness = rough; return m


static func _ghost_mat(c: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new(); m.albedo_color = Color(c, 0.42); m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED; m.no_depth_test = false; m.cull_mode = BaseMaterial3D.CULL_DISABLED
	return m


# --- shapes ----------------------------------------------------------------------

## a mesh along +y of length len (logs: a cylinder with end grain; planks: a board; doors: a panel)
func _mesh(k: String, len: float, sp: bool, h := 2.0) -> Mesh:
	var key := "%s:%.3f:%s:%.2f" % [k, len, sp, h]
	if _meshes.has(key): return _meshes[key]
	var m: Mesh
	if k == "log":
		var am := ArrayMesh.new()
		var body := CylinderMesh.new(); body.top_radius = Rules.R * (0.96 if not sp else 0.94); body.bottom_radius = Rules.R; body.height = len - (0.3 if sp else 0.0); body.radial_segments = 10; body.rings = 1
		var arr := body.get_mesh_arrays()
		var off := -0.15 if sp else 0.0
		var verts: PackedVector3Array = arr[Mesh.ARRAY_VERTEX]
		for i in verts.size(): verts[i].y += off
		arr[Mesh.ARRAY_VERTEX] = verts
		am.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr); am.surface_set_material(0, _mats.bark)
		if sp:
			var tip := CylinderMesh.new(); tip.top_radius = 0.004; tip.bottom_radius = Rules.R * 0.94; tip.height = 0.3; tip.radial_segments = 10; tip.rings = 1
			var ta := tip.get_mesh_arrays(); var tv: PackedVector3Array = ta[Mesh.ARRAY_VERTEX]
			for i in tv.size(): tv[i].y += len / 2.0 - 0.15
			ta[Mesh.ARRAY_VERTEX] = tv; am.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, ta); am.surface_set_material(1, _mats.end)
		m = am
	elif k == "plank":
		var b := BoxMesh.new(); b.size = Vector3(Rules.PW, len, Rules.PT); b.material = _mats.plank; m = b
	else:
		var b := BoxMesh.new(); b.size = Vector3(len, h, 0.08); b.material = _mats.door; m = b
	_meshes[key] = m
	return m


## where a placed piece sits: +y of the mesh along the piece, centred
static func piece_transform(p: Dictionary) -> Transform3D:
	var a := V.to_vec(p.a); var b := V.to_vec(p.b)
	if p.k == "door":
		var w := Vector3(b.x - a.x, 0, b.z - a.z); var len := w.length(); w = w / maxf(len, 1e-4)
		var basis := Basis(w, Vector3.UP, w.cross(Vector3.UP))
		var hinge := Transform3D(basis, a)
		if p.get("open", false): hinge = hinge.rotated_local(Vector3.UP, -1.45)
		return hinge * Transform3D(Basis(), Vector3(len / 2.0, p.h / 2.0, 0))
	var y := (b - a).normalized()
	var u: Vector3 = V.to_vec(p.u) if p.k == "plank" and p.has("u") else (Vector3.UP if absf(y.y) < 0.9 else Vector3.RIGHT)
	var x := y.cross(u).normalized(); var z := x.cross(y).normalized()
	if p.k == "plank": # the board's thin side (mesh z) faces u
		z = u.normalized(); x = y.cross(z).normalized(); z = x.cross(y).normalized()
	return Transform3D(Basis(x, y, z), (a + b) / 2.0)


static func loose_piece(l: Dictionary) -> Dictionary:
	var ends := Rules.loose_ends(l)
	return {"k": l.k, "q": l.q, "a": ends[0], "b": ends[1], "sp": l.get("sp", 0), "u": [0.0, 1.0, 0.0]}


# --- what changed ------------------------------------------------------------------

func clear() -> void:
	for n in _pieces.values(): n.queue_free()
	for n in _loose.values(): n.queue_free()
	_pieces.clear(); _loose.clear(); _anim.clear(); _shake.clear()


func set_piece(p: Dictionary, anim := {}) -> void:
	var mi: MeshInstance3D = _pieces.get(p.id)
	if mi == null: mi = MeshInstance3D.new(); add_child(mi); _pieces[p.id] = mi
	mi.mesh = _mesh(p.k, Rules.length_of(p), bool(p.get("sp", 0)), p.get("h", 2.0))
	var to := piece_transform(p)
	hurt(p)
	if anim.get("kind") == "lay":
		var from: Transform3D = to.translated(Vector3(0, 0.6, 0))
		if anim.get("from") != null: from = Transform3D(to.basis, anim.from)
		_start(mi, "lay", from, to, 0.52 if p.get("up", false) else 0.4)
		_pending.visible = false
	else: mi.transform = to


func hurt(p: Dictionary) -> void:
	var mi: MeshInstance3D = _pieces.get(p.id)
	if mi == null: return
	var worn: bool = p.get("hp", Rules.HP[p.k]) < Rules.HP[p.k] * 0.45
	if p.k == "log": mi.material_override = _mats.bark_worn if worn else null
	elif p.k == "plank": mi.material_override = _mats.plank_worn if worn else null


func remove_piece(id: int, _why := "") -> void:
	var mi: MeshInstance3D = _pieces.get(id)
	if mi == null: return
	_pieces.erase(id); _anim.erase(mi); _shake.erase(id); mi.queue_free()


func set_loose(l: Dictionary, anim := {}) -> void:
	var mi: MeshInstance3D = _loose.get(l.id)
	if mi == null: mi = MeshInstance3D.new(); add_child(mi); _loose[l.id] = mi
	var p := loose_piece(l)
	mi.mesh = _mesh(l.k, l.q * Rules.QL, bool(l.get("sp", 0))); var to := piece_transform(p)
	match anim.get("kind", ""):
		"fall": _start(mi, "fall", Transform3D(to.basis, Vector3(to.origin.x, anim.get("from_y", to.origin.y + 0.4), to.origin.z)), to, 0.0)
		"fly": _start(mi, "fall", Transform3D(to.basis, anim.from if anim.get("from") != null else to.origin + Vector3(0, 1.2, 0)), to, 0.0)
		_: mi.transform = to


func remove_loose(id: int) -> void:
	var mi: MeshInstance3D = _loose.get(id)
	if mi == null: return
	_loose.erase(id); _anim.erase(mi); mi.queue_free()


func animating(id: int) -> bool:
	return _loose.has(id) and _anim.has(_loose[id])


func creak(ids: Array) -> void:
	for id in ids: _shake[id] = true


func steady(ids: Array) -> void:
	for id in ids:
		_shake.erase(id)
		var p = play.rules.pieces.get(id) if play else null
		if p != null and _pieces.has(id): _pieces[id].transform = piece_transform(p)


func in_hand():
	return hand_pos


func _start(mi: Node3D, kind: String, from: Transform3D, to: Transform3D, s: float) -> void:
	mi.transform = from; _anim[mi] = {"kind": kind, "t": 0.0, "s": s, "from": from, "to": to, "v": 0.0}


# --- the held piece ---------------------------------------------------------------

func show_ghost(g, _eye: Vector3) -> void:
	if g == null: _ghost.visible = false; return
	var p: Dictionary = g.piece.duplicate(); Rules.shape(p)
	_ghost.mesh = _mesh(p.k, Rules.length_of(p), bool(g.get("sp", 0)), p.get("h", 2.0))
	_ghost.material_override = _mats.ghost_bad if g.why != null else _mats.ghost_ok
	_ghost.transform = piece_transform(p); _ghost.visible = true


func pending(piece) -> void:
	if piece == null: _pending.visible = false; return
	var p: Dictionary = piece.duplicate(); Rules.shape(p)
	_pending.mesh = _mesh(p.k, Rules.length_of(p), false, p.get("h", 2.0)); _pending.transform = piece_transform(p); _pending.visible = true


## where the axe would bite
func show_cut(c) -> void:
	if c == null: _cut.visible = false; return
	var a: Array = c.ends[0]; var b: Array = c.ends[1]; var at: Vector3
	match c.m:
		"cross": at = V.to_vec(V.mix(a, b, float(c.at) / c.q))
		"spike": at = V.to_vec(b) - (V.to_vec(b) - V.to_vec(a)).normalized() * 0.2
		"split": at = V.to_vec(a if not c.near else b).lerp(V.to_vec(b if not c.near else a), 0.08)
		_: at = Vector3(c.open.c[0], (c.open.y0 + c.open.y1) / 2.0, c.open.c[2])
	var y := (V.to_vec(b) - V.to_vec(a)).normalized()
	var x := y.cross(Vector3.UP if absf(y.y) < 0.9 else Vector3.RIGHT).normalized(); var z := x.cross(y)
	_cut.transform = Transform3D(Basis(x, y, z), at); _cut.visible = true


# --- small things ------------------------------------------------------------------

func chips(at: Vector3, n: int, _dir = null) -> void:
	_burst(at, n, Color(0.82, 0.7, 0.5), 0.03, 2.2, 0.7)


func dust(at: Vector3, k := 1.0) -> void:
	_burst(at, int(14 * k), Color(0.55, 0.5, 0.42, 0.5), 0.12, 0.8 * k, 1.1)


func _burst(at: Vector3, n: int, col: Color, size: float, speed: float, life: float) -> void:
	if n <= 0 or not is_inside_tree(): return
	var p := CPUParticles3D.new(); p.one_shot = true; p.amount = clampi(n, 1, 64); p.lifetime = life; p.explosiveness = 0.95
	p.direction = Vector3.UP; p.spread = 70.0; p.initial_velocity_min = speed * 0.4; p.initial_velocity_max = speed; p.gravity = Vector3(0, -6, 0)
	var q := BoxMesh.new(); q.size = Vector3.ONE * size; var m := StandardMaterial3D.new(); m.albedo_color = col
	if col.a < 1: m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	q.material = m; p.mesh = q; p.position = at; add_child(p); p.emitting = true
	get_tree().create_timer(life + 0.3).timeout.connect(p.queue_free)


# --- every frame ---------------------------------------------------------------------

func _process(dt: float) -> void:
	for mi in _anim.keys():
		if not is_instance_valid(mi): _anim.erase(mi); continue
		var a: Dictionary = _anim[mi]; a.t += dt
		if a.kind == "lay":
			var k := clampf(a.t / a.s, 0, 1); var e := 1.0 - pow(1.0 - k, 3)
			mi.transform = Transform3D(a.to.basis, a.from.origin.lerp(a.to.origin, e) + Vector3(0, sin(k * PI) * 0.25, 0))
			if k >= 1: mi.transform = a.to; _anim.erase(mi)
		else: # falls under gravity onto where it rests
			a.v += 9.8 * dt; var y: float = a.from.origin.y - 0.5 * 9.8 * a.t * a.t
			if y <= a.to.origin.y: mi.transform = a.to; _anim.erase(mi)
			else: mi.transform = Transform3D(a.to.basis, Vector3(a.to.origin.x, y, a.to.origin.z))
	for id in _shake:
		var mi: MeshInstance3D = _pieces.get(id); var p = play.rules.pieces.get(id) if play else null
		if mi != null and p != null:
			var j := Vector3(randf() - 0.5, 0, randf() - 0.5) * 0.02
			mi.transform = piece_transform(p).translated(j)
	_draw_shoulders()


## logs on shoulders: everyone who carries wood and whose position we know
func _draw_shoulders() -> void:
	if play == null: return
	var want := []
	for id in play.carry:
		var a = actors_at.get(id)
		if a == null: continue
		var c: Array = play.carry[id]
		for i in c.size(): want.append([a, c[i], i])
	while _shoulders.get_child_count() < want.size():
		var mi := MeshInstance3D.new(); _shoulders.add_child(mi)
	for i in _shoulders.get_child_count():
		var mi: MeshInstance3D = _shoulders.get_child(i); mi.visible = i < want.size()
		if i >= want.size(): continue
		var a: Dictionary = want[i][0]; var w: Dictionary = want[i][1]; var k: int = want[i][2]
		var len: float = w.q * Rules.QL; mi.mesh = _mesh(w.k, len, bool(w.get("sp", 0)))
		var fwd := Vector3(sin(a.yaw), 0, cos(a.yaw)); var right := Vector3(-fwd.z, 0, fwd.x)
		var dir := (fwd + Vector3(0, 0.08, 0)).normalized()
		var at := Vector3(a.x, a.y + 1.5 + k * 0.12, a.z) - right * (0.22 + k * 0.05) + fwd * 0.3 # the left shoulder: the camera looks over the right one
		var x := dir.cross(Vector3.UP).normalized(); var z := x.cross(dir)
		mi.transform = Transform3D(Basis(x, dir, z), at)
