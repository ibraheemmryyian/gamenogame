## Draws the blueprints people build (the B menu): each one rises piece by piece as it is hammered, the
## missing pieces shown as a faint plan, as in the web client (client/src/render/structures.js). Gates swing
## open, a lit campfire glows, a running floodlight throws light. Also draws the green or red ghost of the
## blueprint in hand. Shapes are simple stand-ins built from logs, boards and boxes.
extends Node3D

const HALF := 768
const DX := [0, 1, 0, -1]
const DZ := [-1, 0, 1, 0]

var bp                        # blueprints.gd
var height := Callable()      # (x, z) -> ground height, for blueprints the server sent without a height
var _all := {}                # id -> {sig, node: Node3D}
var _mats := {}
var _ghost: Node3D
var _ghost_sig := ""


func _ready() -> void:
	var m := func(c: Color, r := 0.9) -> StandardMaterial3D:
		var s := StandardMaterial3D.new(); s.albedo_color = c; s.roughness = r; return s
	_mats = {"log": m.call(Color(0.36, 0.27, 0.19)), "end": m.call(Color(0.78, 0.66, 0.48)), "board": m.call(Color(0.6, 0.48, 0.34)),
		"rust": m.call(Color(0.42, 0.3, 0.24), 0.7), "metal": m.call(Color(0.5, 0.52, 0.52), 0.45), "sheet": m.call(Color(0.6, 0.6, 0.57), 0.6),
		"cloth": m.call(Color(0.45, 0.42, 0.34)), "stone": m.call(Color(0.55, 0.54, 0.5)), "mud": m.call(Color(0.27, 0.21, 0.16)),
		"dark": m.call(Color(0.08, 0.08, 0.08)), "green": m.call(Color(0.25, 0.36, 0.17)), "rope": m.call(Color(0.62, 0.55, 0.42))}
	_mats.plan = _ghost_mat(Color(0.45, 0.52, 0.56), 0.22); _mats.ok = _ghost_mat(Color(0.5, 0.95, 0.55), 0.45); _mats.bad = _ghost_mat(Color(1.0, 0.42, 0.33), 0.45)
	_ghost = Node3D.new(); _ghost.name = "ghost"; add_child(_ghost)


static func _ghost_mat(c: Color, a: float) -> StandardMaterial3D:
	var m := StandardMaterial3D.new(); m.albedo_color = Color(c, a); m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED; m.cull_mode = BaseMaterial3D.CULL_DISABLED; return m


# --- where a structure stands (structures.js _frame) ---------------------------

func frame(d: Dictionary, S: Dictionary) -> Transform3D:
	var y = S.get("y")
	if d.place == "cell":
		var rot: int = int(S.rot) & 3; var w: int = d.d if rot & 1 else d.w; var dd: int = d.w if rot & 1 else d.d
		var x: float = S.x + w / 2.0 - HALF; var z: float = S.z + dd / 2.0 - HALF
		if y == null: y = height.call(x, z) if height.is_valid() else 0.0
		return Transform3D(Basis(Vector3.UP, atan2(DX[rot], DZ[rot])), Vector3(x, y, z))
	var q: int = int(S.rot) & 3; var len: float = d.get("len", 1); var x: float = S.x; var z: float = S.z
	if d.place == "open" and S.get("node") != null and int(S.node) >= 0 and bp != null:
		var n: int = int(S.node); x = n % 1536; z = n / 1536
		if y == null: y = bp.world.node_y(n)
	var nx: float = DX[q]; var nz: float = DZ[q]; var sx := nz; var sz := -nx
	var ox: float = x + 1 if q == 1 else x; var oz: float = z + 1 if q == 2 else z
	if q == 0: ox = x + len; oz = z
	if q == 1: oz = z + len
	if y == null: y = height.call(ox + sx * len / 2.0 - HALF, oz + sz * len / 2.0 - HALF) if height.is_valid() else 0.0
	return Transform3D(Basis(Vector3(sx, 0, sz), Vector3.UP, Vector3(nx, 0, nz)), Vector3(ox - HALF, y, oz - HALF))


# --- the pieces of each blueprint, in the order they are hammered in ------------------
# a part is [material, "tube", a, b, r] or [material, "box", centre, half size]

static func _t(m: String, a: Vector3, b: Vector3, r: float) -> Array: return [m, "tube", a, b, r]
static func _b(m: String, c: Vector3, h: Vector3) -> Array: return [m, "box", c, h]


func parts(id: String, S: Dictionary) -> Array:
	var r := RandomNumberGenerator.new(); r.seed = hash(int(S.get("id", 1)) * 77 + 1)
	var L := []
	match id:
		"wall_log":
			for i in 9:
				var x := (i + 0.5) * 2.0 / 9; L.append([_t("log", Vector3(x, -0.7, 0), Vector3(x + r.randf_range(-0.02, 0.02), 2.62 + r.randf_range(0, 0.22), 0), 0.118)])
			L.append([_t("log", Vector3(0, 0.75, -0.17), Vector3(2, 0.77, -0.17), 0.065), _t("log", Vector3(0, 2.05, -0.17), Vector3(2, 2.07, -0.17), 0.065)])
		"wall_plank":
			for x in [0.09, 1.0, 1.91]: L.append([_b("board", Vector3(x, 0.9, -0.055), Vector3(0.055, 1.5, 0.055))])
			for y in [0.35, 1.95]: L.append([_b("board", Vector3(1, y + 0.065, -0.02), Vector3(1, 0.065, 0.027))])
			for i in 11:
				var x := (i + 0.5) * 2.0 / 11; var h := 2.36 + r.randf_range(-0.06, 0.14); L.append([_b("board", Vector3(x, h / 2.0, 0.021), Vector3(1.0 / 11 - 0.006, h / 2.0, 0.013))])
		"wall_scrap":
			for x in [0.1, 0.7, 1.3, 1.9]: L.append([_t("log", Vector3(x, -0.7, -0.12), Vector3(x, 2.92, -0.12), 0.085)])
			for y in [0.5, 1.5, 2.6]: L.append([_b("rust", Vector3(1, y + 0.035, -0.02), Vector3(1, 0.035, 0.02))])
			var x := 0.0
			while x < 1.95:
				var w: float = minf(r.randf_range(0.55, 0.8), 2 - x); var h := 2.75 + r.randf_range(0, 0.2)
				L.append([_b("sheet", Vector3(x + w / 2.0, h / 2.0, 0.014), Vector3(w / 2.0 + 0.02, h / 2.0, 0.01))]); x += w
		"gate":
			var a: float = 1.45 if S.get("open", false) else 0.0
			for x in [0.0, 2.0]: L.append([_t("log", Vector3(x, -0.8, 0), Vector3(x, 3.05, 0), 0.12)])
			for s in [0, 1]:
				var hinge := Vector3(1.88 if s else 0.12, 0.06, 0); var ang: float = a if s == 0 else -a
				var basis := Basis(Vector3.UP, -ang if s == 0 else ang)
				var leaf := []
				for i in 4:
					var lx: float = (i + 0.5) * 0.215 * (-1 if s else 1)
					leaf.append(_t("log", hinge + basis * Vector3(lx, 0, 0), hinge + basis * Vector3(lx, 2.5 + r.randf_range(0, 0.12), 0), 0.103))
				leaf.append(_b("rust", hinge + basis * Vector3(0.43 * (-1 if s else 1), 0.5, 0.11), Vector3(0.43, 0.045, 0.012)))
				leaf.append(_b("rust", hinge + basis * Vector3(0.43 * (-1 if s else 1), 2.1, 0.11), Vector3(0.43, 0.045, 0.012)))
				L.append(leaf)
		"barricade":
			for y in [0.35, 0.95, 1.5, 1.98]: L.append([_b("board", Vector3(0.5, y, 0.14), Vector3(0.6, 0.085, 0.013))])
			L.append([_b("board", Vector3(0.5, 1.0, 0.17), Vector3(0.07, 0.95, 0.012))])
		"spikes":
			L.append([_t("log", Vector3(-1, 0.3, -0.12), Vector3(1, 0.32, -0.12), 0.075)])
			for i in 9:
				var x := -0.92 + i * 0.23; L.append([_t("log", Vector3(x, -0.25, -0.42), Vector3(x, 0.62, 0.22), 0.052), _t("end", Vector3(x, 0.62, 0.22), Vector3(x, 1.02, 0.52), 0.025)])
		"campfire":
			var ring := []
			for i in 11:
				var a := i / 11.0 * TAU; ring.append(_b("stone", Vector3(cos(a) * 0.43, 0.05, sin(a) * 0.43), Vector3(0.1, 0.07, 0.08)))
			ring.append(_b("mud", Vector3(0, -0.03, 0), Vector3(0.38, 0.06, 0.38))); L.append(ring)
			var sticks := []
			for i in 6:
				var a := i / 6.0 * TAU + 0.3; sticks.append(_t("dark", Vector3(cos(a) * 0.31, 0.05, sin(a) * 0.31), Vector3(-cos(a) * 0.03, 0.36, -sin(a) * 0.03), 0.038))
			L.append(sticks)
		"shelter":
			for z in [-1.35, 1.35]: L.append([_t("log", Vector3(-1.4, -0.3, z), Vector3(0.06, 2.25, z), 0.07), _t("log", Vector3(1.4, -0.3, z), Vector3(-0.06, 2.25, z), 0.07)])
			L.append([_t("log", Vector3(0, 2.14, -1.6), Vector3(0, 2.18, 1.6), 0.075)])
			for s in [-1, 1]:
				for i in 13:
					var t := (i + 0.3) / 13.0; var x: float = s * (1.46 - t * 1.4); var y := 0.02 + t * 2.24
					L.append([_t("log", Vector3(x, y, -1.5), Vector3(x, y, 1.5), 0.088)])
			L.append([_b("cloth", Vector3(0, 0.05, -0.1), Vector3(0.5, 0.05, 1.0))])
		"bed":
			L.append([_b("cloth", Vector3(0, 0.04, 0), Vector3(0.36, 0.04, 0.92))]); L.append([_b("cloth", Vector3(0, 0.1, 0.2), Vector3(0.38, 0.03, 0.6))]); L.append([_b("cloth", Vector3(0, 0.13, -0.72), Vector3(0.26, 0.06, 0.16))])
		"chest":
			for p in [[-0.4, -0.27], [0.4, -0.27], [-0.4, 0.27], [0.4, 0.27]]: L.append([_b("board", Vector3(p[0], 0.28, p[1]), Vector3(0.035, 0.28, 0.035))])
			for i in 4:
				var y := 0.095 + i * 0.135; L.append([_b("board", Vector3(0, y, 0.3), Vector3(0.43, 0.062, 0.011)), _b("board", Vector3(0, y, -0.3), Vector3(0.43, 0.062, 0.011)), _b("board", Vector3(-0.44, y, 0), Vector3(0.011, 0.062, 0.31)), _b("board", Vector3(0.44, y, 0), Vector3(0.011, 0.062, 0.31))])
			L.append([_b("board", Vector3(0, 0.58, 0), Vector3(0.47, 0.014, 0.33)), _b("rust", Vector3(0, 0.5, 0.32), Vector3(0.05, 0.055, 0.012))])
		"workbench":
			for x in [-0.86, 0.86]:
				for z in [-0.3, 0.3]: L.append([_b("board", Vector3(x, 0.43, z), Vector3(0.05, 0.43, 0.05))])
			L.append([_b("board", Vector3(0, 0.235, 0), Vector3(0.86, 0.015, 0.33))])
			for i in 5: L.append([_b("board", Vector3(0, 0.882, -0.42 + i * 0.168 + 0.08), Vector3(0.97, 0.022, 0.08))])
			L.append([_b("board", Vector3(0, 1.28, -0.415), Vector3(0.97, 0.37, 0.015)), _b("metal", Vector3(0.65, 0.98, 0.22), Vector3(0.1, 0.07, 0.12))])
		"tower":
			var H := 4.0
			for x in [-1.3, 1.3]:
				for z in [-1.3, 1.3]: L.append([_t("log", Vector3(x * 1.08, -0.8, z * 1.08), Vector3(x, H + 2.3, z), 0.115)])
			for y in [1.2, 2.7]:
				for s in [-1, 1]: L.append([_t("log", Vector3(-1.38, y, s * 1.36), Vector3(1.38, y, s * 1.36), 0.06), _t("log", Vector3(s * 1.36, y + 0.1, -1.38), Vector3(s * 1.36, y + 0.1, 1.38), 0.06)])
			L.append([_t("log", Vector3(-1.6, H - 0.12, -1.2), Vector3(1.6, H - 0.12, -1.2), 0.085), _t("log", Vector3(-1.6, H - 0.12, 0), Vector3(1.6, H - 0.12, 0), 0.085), _t("log", Vector3(-1.6, H - 0.12, 1.2), Vector3(1.6, H - 0.12, 1.2), 0.085)])
			for i in 8: L.append([_b("board", Vector3(-1.6 + i * 0.4 + 0.194, H - 0.02, 0.425 if i < 2 else 0.0), Vector3(0.194, 0.02, 1.175 if i < 2 else 1.6))])
			for s in [-1, 1]:
				for y in [0.5, 1.0]: L.append([_b("board", Vector3(0, H + y + 0.05, s * 1.42), Vector3(1.45, 0.05, 0.02)), _b("board", Vector3(s * 1.42, H + y + 0.05, 0), Vector3(0.02, 0.05, 1.45))])
		"garden":
			L.append([_b("board", Vector3(0, 0.06, -0.955), Vector3(0.98, 0.16, 0.025)), _b("board", Vector3(0, 0.06, 0.955), Vector3(0.98, 0.16, 0.025))])
			L.append([_b("board", Vector3(-0.955, 0.06, 0), Vector3(0.025, 0.16, 0.93)), _b("board", Vector3(0.955, 0.06, 0), Vector3(0.025, 0.16, 0.93))])
			L.append([_b("mud", Vector3(0, 0.05, 0), Vector3(0.93, 0.06, 0.93))])
			var greens := []
			for i in 4:
				for k in 5: greens.append(_b("green", Vector3(-0.68 + i * 0.45, 0.17, -0.75 + k * 0.37), Vector3(0.08, 0.08, 0.08)))
			L.append(greens)
		"rain":
			for p in [[-0.42, -0.42], [0.42, -0.42], [0.42, 0.42], [-0.42, 0.42]]: L.append([_t("log", Vector3(p[0], -0.3, p[1]), Vector3(p[0] * 1.04, 1.7, p[1] * 1.04), 0.035)])
			L.append([_b("cloth", Vector3(0, 1.5, 0), Vector3(0.44, 0.02, 0.44))])
			L.append([_t("rust", Vector3(0, 0, 0), Vector3(0, 0.86, 0), 0.29)])
		"tin_alarm":
			for x in [-0.95, 0.95]: L.append([_t("log", Vector3(x, -0.3, 0), Vector3(x, 0.62, 0), 0.03)])
			L.append([_t("rope", Vector3(-0.95, 0.52, 0), Vector3(0.95, 0.52, 0), 0.004)])
			var cans := []
			for i in 6:
				var x := -0.95 + (i + 0.7) / 6.4 * 1.9; cans.append(_t("metal", Vector3(x, 0.24, 0.01), Vector3(x, 0.36, 0.01), 0.037))
			L.append(cans)
		"generator":
			L.append([_b("stone", Vector3(0, -0.02, 0), Vector3(0.85, 0.08, 0.42))]); L.append([_b("rust", Vector3(0, 0.45, 0), Vector3(0.72, 0.35, 0.32))])
			L.append([_b("metal", Vector3(0.04, 0.36, 0), Vector3(0.24, 0.2, 0.2))]); L.append([_b("dark", Vector3(-0.16, 0.68, 0), Vector3(0.46, 0.1, 0.27))])
		"floodlight":
			L.append([_t("metal", Vector3(0, 0.3, 0), Vector3(0, 2.25, 0), 0.026), _t("metal", Vector3(0, 1.0, 0), Vector3(0.46, -0.05, 0), 0.018), _t("metal", Vector3(0, 1.0, 0), Vector3(-0.23, -0.05, 0.4), 0.018), _t("metal", Vector3(0, 1.0, 0), Vector3(-0.23, -0.05, -0.4), 0.018)])
			L.append([_b("metal", Vector3(0, 2.27, 0), Vector3(0.52, 0.03, 0.03))])
			for s in [-1, 1]: L.append([_b("dark", Vector3(s * 0.28, 2.44, -0.01), Vector3(0.2, 0.14, 0.09))])
		"sawmill":
			for x in [-1.2, 0.0, 1.2]: L.append([_b("board", Vector3(x, 0.32, -0.45), Vector3(0.06, 0.42, 0.06)), _b("board", Vector3(x, 0.32, 0.45), Vector3(0.06, 0.42, 0.06)), _b("board", Vector3(x, 0.56, 0), Vector3(0.05, 0.06, 0.5))])
			L.append([_b("metal", Vector3(0, 0.77, 0), Vector3(1.4, 0.03, 0.55))]); L.append([_t("metal", Vector3(0, 0.72, -0.008), Vector3(0, 0.72, 0.008), 0.4)])
		"fence_electric":
			for x in [0.04, 1.0, 1.96]: L.append([_b("board", Vector3(x, 0.89, 0), Vector3(0.045, 1.49, 0.045))])
			for i in 8:
				var y := 0.28 + i * 0.28; L.append([_t("metal", Vector3(0, y, 0.085), Vector3(2, y, 0.085), 0.0045)])
		"radio":
			var H := 7.4; var f := func(y: float) -> float: return 0.3 * (1 - y / H) + 0.07
			for i in 9:
				var y0 := i * H / 9.0; var y1 := (i + 1) * H / 9.0; var a: float = f.call(y0); var b: float = f.call(y1); var seg := []
				for c in [[-1, -1], [1, -1], [1, 1], [-1, 1]]: seg.append(_t("rust", Vector3(c[0] * a, y0, c[1] * a), Vector3(c[0] * b, y1, c[1] * b), 0.017))
				L.append(seg)
			L.append([_t("metal", Vector3(0, H, 0), Vector3(0, H + 1.5, 0), 0.012)])
		_:
			L.append([_b("board", Vector3(0, 0.4, 0), Vector3(0.4, 0.4, 0.4))])
	return L


# --- building meshes ----------------------------------------------------------------

func _mesh_of(list: Array, ghost_mat = null) -> ArrayMesh:
	var by := {}
	for part in list:
		var key: String = "ghost" if ghost_mat != null else part[0]
		if not by.has(key): var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES); by[key] = st
		if part[1] == "tube": _tube(by[key], part[2], part[3], part[4])
		else: _box(by[key], part[2], part[3])
	var mesh := ArrayMesh.new()
	for key in by:
		var st: SurfaceTool = by[key]; st.generate_normals(); st.commit(mesh)
		mesh.surface_set_material(mesh.get_surface_count() - 1, ghost_mat if ghost_mat != null else _mats[key])
	return mesh


static func _tube(st: SurfaceTool, a: Vector3, b: Vector3, r: float, seg := 8) -> void:
	var y := b - a; if y.length() < 1e-4: return
	var x := y.cross(Vector3.UP if absf(y.normalized().y) < 0.95 else Vector3.RIGHT).normalized() * r; var z := y.cross(x).normalized() * r
	for i in seg:
		var a0 := TAU * i / seg; var a1 := TAU * (i + 1) / seg
		var o0 := x * cos(a0) + z * sin(a0); var o1 := x * cos(a1) + z * sin(a1)
		for v in [a + o0, b + o0, b + o1, a + o0, b + o1, a + o1]: st.add_vertex(v)
		for v in [b, b + o1, b + o0, a, a + o0, a + o1]: st.add_vertex(v)


static func _box(st: SurfaceTool, c: Vector3, h: Vector3) -> void:
	var p := []
	for i in 8: p.append(c + Vector3(h.x if i & 1 else -h.x, h.y if i & 2 else -h.y, h.z if i & 4 else -h.z))
	for f in [[0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]]:
		for j in [0, 1, 2, 0, 2, 3]: st.add_vertex(p[f[j]])


# --- what the server says -------------------------------------------------------------

func set_struct(S: Dictionary) -> void:
	var d = bp.defs.get(S.def) if bp else null
	if d == null: return
	var hp_band := int(round(float(S.get("hp", d.hp)) / d.hp * 8))
	var sig := "%s|%s|%s|%s|%s|%s|%s|%s|%s|%s" % [S.def, S.x, S.z, S.rot, S.get("node"), S.get("y"), S.get("done"), S.get("open"), S.get("on"), hp_band]
	var old = _all.get(S.id)
	if old != null and old.sig == sig: return
	remove_struct(S.id)
	var node := Node3D.new(); node.name = "struct_%d" % S.id; node.transform = frame(d, S); add_child(node)
	var groups := parts(S.def, S); var need := maxi(1, int(S.get("need", 1))); var done := int(S.get("done", 0))
	var k: int = groups.size() if done >= need else mini(groups.size(), maxi(1 if done > 0 else 0, int(floor(groups.size() * float(done) / need))))
	var built := []; var todo := []
	for i in groups.size():
		if i < k: built.append_array(groups[i])
		else: todo.append_array(groups[i])
	if built.size():
		var mi := MeshInstance3D.new(); mi.mesh = _mesh_of(built); node.add_child(mi)
	if todo.size():
		var pi := MeshInstance3D.new(); pi.mesh = _mesh_of(todo, _mats.plan); pi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF; node.add_child(pi)
	if done >= need: _lights(node, S, d)
	_all[S.id] = {"sig": sig, "node": node}


func _lights(node: Node3D, S: Dictionary, d: Dictionary) -> void:
	if S.def == "campfire" and S.get("on", true) != false:
		var l := OmniLight3D.new(); l.light_color = Color(1.0, 0.49, 0.2); l.omni_range = 9.0; l.light_energy = 1.6; l.position = Vector3(0, 0.7, 0); node.add_child(l)
		var f := CPUParticles3D.new(); f.amount = 24; f.lifetime = 0.7; f.direction = Vector3.UP; f.spread = 15; f.initial_velocity_min = 0.6; f.initial_velocity_max = 1.2; f.gravity = Vector3(0, 0.6, 0)
		var q := SphereMesh.new(); q.radius = 0.06; q.height = 0.12; var m := StandardMaterial3D.new(); m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED; m.albedo_color = Color(1, 0.55, 0.15); q.material = m
		f.mesh = q; f.position = Vector3(0, 0.12, 0); f.scale_amount_min = 0.5; f.scale_amount_max = 1.4; node.add_child(f)
	if S.def == "floodlight" and S.get("on", false):
		var s := SpotLight3D.new(); s.light_energy = 6.0; s.spot_range = 30.0; s.spot_angle = 35.0; s.position = Vector3(0, 2.45, 0.15); s.rotation = Vector3(-0.2, PI, 0); node.add_child(s)


func remove_struct(id: int) -> void:
	var o = _all.get(id)
	if o != null: o.node.queue_free(); _all.erase(id)


func clear() -> void:
	for id in _all.keys(): remove_struct(id)


## the blueprint in hand: at = bp.update(...) result or null
func show_ghost(at) -> void:
	if at == null or bp == null or bp.def == null:
		_ghost.visible = false; return
	var d: Dictionary = bp.def; var S := {"id": 1, "def": d.id, "x": at.x, "z": at.z, "rot": at.rot, "node": at.node, "y": at.get("y")}
	var sig := "%s|%s|%s|%s|%s" % [d.id, at.x, at.z, at.rot, at.ok]
	if sig != _ghost_sig:
		_ghost_sig = sig
		for c in _ghost.get_children(): c.queue_free()
		var list := []
		for g in parts(d.id, S): list.append_array(g)
		var mi := MeshInstance3D.new(); mi.mesh = _mesh_of(list, _mats.ok if at.ok else _mats.bad); mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF; _ghost.add_child(mi)
	_ghost.transform = frame(d, S); _ghost.visible = true
