class_name WorldBuildings
extends Node3D
## Buildings drawn from the same wall grid the server collides with (World.edges): walls, windows with glass, doors,
## floors, stairs, railings and roofs. Each building has an outside shell that is always drawn, so the skyline shows
## from anywhere on the map, and storey interiors that are built when you come within INTERIOR_R and shown up close.
## Door and window changes from the server (`edge`) rebuild only what they touch.

const INTERIOR_R := 140.0
const SHOW_R := 120.0
const T2 := World.WALL_T / 2.0
const SLAB := 0.2
# outside wall colour per type, from the web build's facade styles (client/src/render/facade.js STYLES)
const WALLS := {
	hospital = [0xcfcdc4], office = [0xb4b2aa, 0xb9b5ab, 0xc0b9ab], apartment = [0xd6cbc2, 0xd8cdbf, 0xc9c1b1], store = [0xc4bdae, 0xcabfb5, 0xc8bda5],
	hardware = [0xcfc4b7, 0xbab5a8], gas = [0xcac6b9], police = [0xc3bcb2], barracks = [0x8c9484], warehouse = [0xb7b9b4, 0xa3adb0],
	tower = [0x5d6870, 0xc8c6be, 0x3e4a52, 0x7a6a58], highrise = [0xc4c0b6, 0xb8b4aa, 0xc2b9aa], house = [0xd6d3c8, 0xb4bdc0, 0xc9bd9f, 0xa9b3a0],
	cabin = [0x8c7357], barn = [0xa8604c, 0xa59a8b],
}

var _mat := {}        # key -> Material
var _shell := {}      # building index -> MeshInstance3D
var _floors := {}     # building index -> {floor -> MeshInstance3D}
var _queue: Array = []
var _noise: NoiseTexture2D


func _ready() -> void:
	_noise = NoiseTexture2D.new(); _noise.width = 256; _noise.height = 256; _noise.seamless = true
	var fn := FastNoiseLite.new(); fn.frequency = 0.05; _noise.noise = fn
	var ramp := Gradient.new(); ramp.set_color(0, Color(0.86, 0.86, 0.86)); ramp.set_color(1, Color(1, 1, 1)); _noise.color_ramp = ramp  # faint grain, not dirt
	for i in World.buildings.size(): _build_shell(i)
	Net.message.connect(_on_message)


func _on_message(t: String, m: Dictionary) -> void:
	if t != "edge": return
	var n := int(m.node); var bi := World.b_of(n)
	if bi < 0: bi = World.b_of(World.neighbor(n, int(m.dir)))  # the outside cell of a ground-floor door
	if bi < 0: return
	_build_shell(bi)
	var f := World.floor_of(n) if World.b_of(n) == bi else 0
	if _floors.get(bi, {}).has(f): _build_floor(bi, f)


func _process(_dt: float) -> void:
	var cam := get_viewport().get_camera_3d()
	if cam == null: return
	var p := cam.global_position; var budget := 2
	for i in World.buildings.size():
		var b: Dictionary = World.buildings[i]
		var d := Vector2(p.x - (float(b.x) + b.w * 0.5), p.z - (float(b.z) + b.d * 0.5)).length() - maxf(b.w, b.d) * 0.5
		var have: Dictionary = _floors.get(i, {})
		if d < INTERIOR_R and have.size() < int(b.floors) and budget > 0:
			for f in int(b.floors):
				if not have.has(f) and budget > 0: _build_floor(i, f); budget -= 1; have = _floors.get(i, {})


# --- materials: flat colours with a little world-space grain, so they read as surfaces and not as plastic
func _m(key: String, col: Color, rough := 0.9, metal := 0.0) -> Material:
	if _mat.has(key): return _mat[key]
	var m := StandardMaterial3D.new(); m.albedo_color = col; m.roughness = rough; m.metallic = metal
	m.albedo_texture = _noise; m.uv1_triplanar = true; m.uv1_world_triplanar = true; m.uv1_scale = Vector3(0.35, 0.35, 0.35)
	_mat[key] = m; return m

func _glass() -> Material:
	if _mat.has("glass"): return _mat.glass
	var m := StandardMaterial3D.new(); m.albedo_color = Color(0.32, 0.38, 0.42, 0.42); m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.roughness = 0.04; m.metallic = 0.6; m.cull_mode = BaseMaterial3D.CULL_DISABLED; _mat.glass = m; return m

func _outside(b: Dictionary) -> Material:
	var list: Array = WALLS.get(b.type, [0xb8b4aa])
	var c: int = list[Rng.hash32(int(b.seed), 3) % list.size()]
	return _m("out%x" % c, Color.hex((c << 8) | 0xff), 0.88 if b.type != "tower" else 0.5, 0.0 if b.type != "tower" else 0.35)


# --- geometry: quads collected per material, then one surface per material
class Geo:
	var by := {}  # Material -> [PackedVector3Array verts, PackedVector3Array normals]
	## p0..p3 counter-clockwise seen from the front; written clockwise, as Godot draws fronts
	func quad(m: Material, p0: Vector3, p1: Vector3, p2: Vector3, p3: Vector3) -> void:
		if not by.has(m): by[m] = [PackedVector3Array(), PackedVector3Array()]
		var n := (p1 - p0).cross(p3 - p0).normalized(); var a: Array = by[m]
		a[0].append_array([p0, p2, p1, p0, p3, p2])
		for k in 6: a[1].append(n)
	func mesh() -> ArrayMesh:
		var out := ArrayMesh.new()
		for m in by:
			var arr := []; arr.resize(Mesh.ARRAY_MAX); arr[Mesh.ARRAY_VERTEX] = by[m][0]; arr[Mesh.ARRAY_NORMAL] = by[m][1]
			out.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr); out.surface_set_material(out.get_surface_count() - 1, m)
		return out


## one face of a wall on edge `dir` of the cell at (x0, z0), from along-edge fraction t0..t1 and height h0..h1 above y.
## side = -1: the face inside this cell; +1: the face toward the neighbour.
func _face(g: Geo, m: Material, x0: float, z0: float, y: float, dir: int, side: float, t0: float, t1: float, h0: float, h1: float) -> void:
	var a: Vector2; var e: Vector2  # edge start and direction, going round the cell anticlockwise seen from above
	match dir:
		0: a = Vector2(x0, z0); e = Vector2(1, 0)
		1: a = Vector2(x0 + 1, z0); e = Vector2(0, 1)
		2: a = Vector2(x0 + 1, z0 + 1); e = Vector2(-1, 0)
		_: a = Vector2(x0, z0 + 1); e = Vector2(0, -1)
	var o := Vector2(World.DX[dir], World.DZ[dir]) * T2 * side
	var ext0 := -T2 if t0 <= 0.0 else 0.0; var ext1 := T2 if t1 >= 1.0 else 0.0  # cover the wall's thickness at corners
	var s := a + e * (t0 + ext0) + o; var f := a + e * (t1 + ext1) + o
	if side < 0: # inside face looks into the cell: walk the edge the other way so the front faces inward
		var tmp := s; s = f; f = tmp
	g.quad(m, Vector3(s.x, y + h0, s.y), Vector3(f.x, y + h0, f.y), Vector3(f.x, y + h1, f.y), Vector3(s.x, y + h1, s.y))


## a wall with its opening (window, door) on both faces; glass and a door leaf in the opening
func _wall(g: Geo, mi: Material, mo: Material, x0: float, z0: float, y: float, dir: int, k: int, both := true) -> void:
	var faces := [[-1, mi], [1, mo]] if both else [[1, mo]]
	var E := World.EDGE
	for fc in faces:
		var sd: float = fc[0]; var m: Material = fc[1]
		match k:
			E.WALL, E.STRUCT:
				_face(g, m, x0, z0, y, dir, sd, 0, 1, 0, World.FLOOR_H)
			E.WINDOW, E.WINDOW_BROKEN:
				_face(g, m, x0, z0, y, dir, sd, 0, 1, 0, World.SILL_H); _face(g, m, x0, z0, y, dir, sd, 0, 1, World.WIN_TOP, World.FLOOR_H)
				_face(g, m, x0, z0, y, dir, sd, 0, 0.15, World.SILL_H, World.WIN_TOP); _face(g, m, x0, z0, y, dir, sd, 0.85, 1, World.SILL_H, World.WIN_TOP)
			E.DOOR, E.DOOR_OPEN, E.DOORWAY:
				_face(g, m, x0, z0, y, dir, sd, 0, 1, World.DOOR_H, World.FLOOR_H)
				_face(g, m, x0, z0, y, dir, sd, 0, 0.1, 0, World.DOOR_H); _face(g, m, x0, z0, y, dir, sd, 0.9, 1, 0, World.DOOR_H)
			E.RAIL:
				_face(g, _m("rail", Color(0.25, 0.26, 0.27), 0.5, 0.6), x0, z0, y, dir, sd, 0, 1, 0.9, 1.0)
			E.FENCE:
				_face(g, m, x0, z0, y, dir, sd, 0, 1, 0, 2.6)
	if k == E.WINDOW: _face(g, _glass(), x0, z0, y, dir, 0, 0.15, 0.85, World.SILL_H, World.WIN_TOP)
	elif k == E.DOOR:
		var wood := _m("door", Color(0.36, 0.27, 0.19), 0.7)
		for sd in [-0.25, 0.25]: _face(g, wood, x0, z0, y, dir, sd, 0.1, 0.9, 0, World.DOOR_H)


func _cell_xz(b: Dictionary, x: int, z: int) -> Vector2: return Vector2(int(b.cx) + x - World.HALF, int(b.cz) + z - World.HALF)


## the outside: outer faces of the perimeter walls on every storey, glass and doors, and the roof
func _build_shell(bi: int) -> void:
	var b: Dictionary = World.buildings[bi]; var g := Geo.new(); var mo := _outside(b); var w := int(b.w); var d := int(b.d)
	for f in int(b.floors):
		var y := float(b.y) + f * World.FLOOR_H
		for x in w:
			_edge_out(g, b, f, x, 0, 0, y, mo); _edge_out(g, b, f, x, d - 1, 2, y, mo)
		for z in d:
			_edge_out(g, b, f, 0, z, 3, y, mo); _edge_out(g, b, f, w - 1, z, 1, y, mo)
	var top := float(b.y) + int(b.floors) * World.FLOOR_H; var o := _cell_xz(b, 0, 0); var roof := _m("roof", Color(0.30, 0.30, 0.29), 0.95)
	g.quad(roof, Vector3(o.x - T2, top, o.y + d + T2), Vector3(o.x + w + T2, top, o.y + d + T2), Vector3(o.x + w + T2, top, o.y - T2), Vector3(o.x - T2, top, o.y - T2))
	var base := float(b.y) - 1.0  # a plinth down into the ground, so slopes never show a gap
	for e in [[0, 0, 0], [0, d - 1, 2], [0, 0, 3], [w - 1, 0, 1]]:
		var n := int(e[2]); var len_ := w if n % 2 == 0 else d
		for i in len_:
			var cx := i if n % 2 == 0 else int(e[0]); var cz := int(e[1]) if n % 2 == 0 else i; var p := _cell_xz(b, cx, cz)
			_face(g, _m("plinth", Color(0.42, 0.41, 0.39)), p.x, p.y, base, n, 1, 0, 1, 0, 1.0)
	var mi: MeshInstance3D = _shell.get(bi)
	if mi == null:
		mi = MeshInstance3D.new(); add_child(mi); _shell[bi] = mi
		_core(b)
	mi.mesh = g.mesh()


## a dark block just inside the outer walls: from a distance the windows show rooms in shadow instead of the sky behind,
## and the sun never shines through a building whose storeys aren't built yet. A shadow-only copy stays at every distance.
func _core(b: Dictionary) -> void:
	var box := BoxMesh.new(); var h := int(b.floors) * World.FLOOR_H - 0.3
	box.size = Vector3(maxf(0.2, b.w - 0.8), h, maxf(0.2, b.d - 0.8)); box.material = _m("core", Color(0.10, 0.10, 0.11), 1.0)
	var at := Vector3(float(b.x) + b.w * 0.5, float(b.y) + 0.15 + h * 0.5, float(b.z) + b.d * 0.5)
	var far := MeshInstance3D.new(); far.mesh = box; far.position = at; far.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	far.visibility_range_begin = SHOW_R - 10.0; far.visibility_range_begin_margin = 10.0; far.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
	add_child(far)
	var sh := MeshInstance3D.new(); sh.mesh = box; sh.position = at; sh.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_SHADOWS_ONLY; add_child(sh)


func _edge_out(g: Geo, b: Dictionary, f: int, x: int, z: int, dir: int, y: float, mo: Material) -> void:
	var n := World.bnode(b, f, x, z); var k := World.edge(n, dir); var p := _cell_xz(b, x, z)
	if k == World.EDGE.OPEN: k = World.EDGE.WALL if f > 0 else k  # an upper storey never has a hole in its outside wall
	_wall(g, mo, mo, p.x, p.y, y, dir, k, false)


## one storey's inside: floor, ceiling, stairs, inner walls and the inside faces of the outer walls
func _build_floor(bi: int, f: int) -> void:
	var b: Dictionary = World.buildings[bi]; var g := Geo.new(); var w := int(b.w); var d := int(b.d); var y := float(b.y) + f * World.FLOOR_H
	var plaster := _m("plaster%d" % (Rng.hash32(int(b.seed), f) % 3), [Color(0.80, 0.79, 0.74), Color(0.76, 0.74, 0.68), Color(0.71, 0.73, 0.70)][Rng.hash32(int(b.seed), f) % 3])
	var floor_m := _m("floor_" + str(b.type), Color(0.55, 0.53, 0.50) if b.type in ["warehouse", "barracks", "hospital", "tower", "office"] else Color(0.50, 0.40, 0.30), 0.8)
	var ceil_m := _m("ceiling", Color(0.82, 0.82, 0.80))
	for z in d:
		for x in w:
			var n := World.bnode(b, f, x, z); var p := _cell_xz(b, x, z); var fl := World.flags[n]
			var r := World.ramp[n]
			if r != 0:  # stairs: the walking surface itself, from World.node_y at the cell's corners
				var c := [Vector2(p.x, p.y + 1), Vector2(p.x + 1, p.y + 1), Vector2(p.x + 1, p.y), Vector2(p.x, p.y)]
				var v := []
				for q in c: v.append(Vector3(q.x, World.node_y(n, clampf(q.x, p.x + 0.001, p.x + 0.999), clampf(q.y, p.y + 0.001, p.y + 0.999)), q.y))
				g.quad(_m("stair", Color(0.58, 0.57, 0.54)), v[0], v[1], v[2], v[3])
			elif f == 0 or not (fl & World.NF.HOLE):
				g.quad(floor_m, Vector3(p.x, y, p.y + 1), Vector3(p.x + 1, y, p.y + 1), Vector3(p.x + 1, y, p.y), Vector3(p.x, y, p.y))
			var above_hole := f + 1 < int(b.floors) and (World.flags[World.bnode(b, f + 1, x, z)] & World.NF.HOLE) != 0
			if not above_hole:
				var cy := y + World.FLOOR_H - SLAB
				g.quad(ceil_m, Vector3(p.x, cy, p.y), Vector3(p.x + 1, cy, p.y), Vector3(p.x + 1, cy, p.y + 1), Vector3(p.x, cy, p.y + 1))
			for dir in 4:
				var k := World.edge(n, dir)
				var inside := (dir == 1 and x + 1 < w) or (dir == 2 and z + 1 < d)
				var outer := (dir == 0 and z == 0) or (dir == 2 and z == d - 1) or (dir == 3 and x == 0) or (dir == 1 and x == w - 1)
				if inside and k != World.EDGE.OPEN: _wall(g, plaster, plaster, p.x, p.y, y, dir, k)
				elif outer:
					if k == World.EDGE.OPEN and f > 0: k = World.EDGE.WALL
					if k != World.EDGE.OPEN: _wall_inner(g, plaster, p.x, p.y, y, dir, k)
	var all: Dictionary = _floors.get(bi, {}); _floors[bi] = all
	var mi: MeshInstance3D = all.get(f)
	if mi == null:
		mi = MeshInstance3D.new(); add_child(mi); all[f] = mi
		mi.visibility_range_end = SHOW_R; mi.visibility_range_end_margin = 10.0; mi.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
	mi.mesh = g.mesh()


## the inside face of an outer wall (the shell draws the outside face)
func _wall_inner(g: Geo, m: Material, x0: float, z0: float, y: float, dir: int, k: int) -> void:
	var E := World.EDGE
	match k:
		E.WALL, E.STRUCT, E.FENCE: _face(g, m, x0, z0, y, dir, -1, 0, 1, 0, World.FLOOR_H)
		E.WINDOW, E.WINDOW_BROKEN:
			_face(g, m, x0, z0, y, dir, -1, 0, 1, 0, World.SILL_H); _face(g, m, x0, z0, y, dir, -1, 0, 1, World.WIN_TOP, World.FLOOR_H)
			_face(g, m, x0, z0, y, dir, -1, 0, 0.15, World.SILL_H, World.WIN_TOP); _face(g, m, x0, z0, y, dir, -1, 0.85, 1, World.SILL_H, World.WIN_TOP)
		E.DOOR, E.DOOR_OPEN, E.DOORWAY:
			_face(g, m, x0, z0, y, dir, -1, 0, 1, World.DOOR_H, World.FLOOR_H)
			_face(g, m, x0, z0, y, dir, -1, 0, 0.1, 0, World.DOOR_H); _face(g, m, x0, z0, y, dir, -1, 0.9, 1, 0, World.DOOR_H)
