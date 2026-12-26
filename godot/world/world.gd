extends Node3D
## World and rendering (owned by the lead): sky, sun, fog, terrain, water, trees, buildings, rocks,
## drawn for the whole map with no tree cap or distance cut-off. Reads the shared World autoload.
## With the web build's assets on disk (npm run assets) it draws the same tree, rock and street models as the web game,
## each model's own detail levels chosen per 128 m cell; without them it falls back to simple stand-in shapes.

const KINDS := ["pine", "fir", "broadleaf", "dead"]
const CELL := 128.0     # trees, rocks and props are grouped in square cells so each cell picks its own detail level
const LOD_SCALE := 2.5  # the web build's switch distances, pushed out for a desktop GPU
var assets: WebAssets
var tree_mm: Array[MultiMesh] = []
var tree_slot := {}   # tree id -> [[multimesh index, instance index], ...], so a felled tree can be hidden


func _ready() -> void:
	assets = WebAssets.new()
	if not assets.ok: push_warning("No web build models found at %s: drawing stand-in shapes. Run  npm run assets  in the repository for the real ones." % assets.root)
	_terrain()
	_water()
	if assets.ok:
		_real_trees(); _real_rocks(); _real_props()
	else:
		_trees(); _rocks()
	_buildings()
	for t in World.trees:
		if t.felled: _hide_tree(t.id)
	Net.message.connect(_on_message)


func _on_message(t: String, m: Dictionary) -> void:
	if t == "felled": _hide_tree(int(m.id))
	elif t == "welcome":
		for id in m.get("felled", []): _hide_tree(int(id))


func _hide_tree(id: int) -> void:
	for s in tree_slot.get(id, []): tree_mm[s[0]].set_instance_transform(s[1], Transform3D(Basis().scaled(Vector3.ZERO), Vector3.ZERO))


## places instances of one model, cell by cell, one MultiMesh per detail level with distance ranges that hand over with a fade.
## items: [{t: Transform3D, id: int (or -1)}]. Returns nothing; tree ids are recorded for felling.
func _place(name: String, items: Array, shadows := true) -> void:
	var p := assets.prop(name)
	if p.is_empty() or items.is_empty(): return
	var cells := {}
	for it in items:
		var o: Vector3 = it.t.origin; var k := Vector2i(floori(o.x / CELL), floori(o.z / CELL))
		if not cells.has(k): cells[k] = []
		cells[k].append(it)
	var lods: Array = p.lods; var reach := CELL * 0.75  # cell centre to its far corner
	for k in cells:
		var list: Array = cells[k]
		for li in lods.size():
			var mm := MultiMesh.new(); mm.transform_format = MultiMesh.TRANSFORM_3D; mm.mesh = lods[li].mesh; mm.instance_count = list.size()
			for i in list.size():
				mm.set_instance_transform(i, list[i].t)
				if list[i].id >= 0:
					if not tree_slot.has(list[i].id): tree_slot[list[i].id] = []
					tree_slot[list[i].id].append([tree_mm.size(), i])
			var mi := MultiMeshInstance3D.new(); mi.multimesh = mm
			var a: float = 0.0 if li == 0 else float(lods[li].dist) * LOD_SCALE + reach
			var b: float = 0.0 if li == lods.size() - 1 else float(lods[li + 1].dist) * LOD_SCALE + reach
			mi.visibility_range_begin = a; mi.visibility_range_end = b
			mi.visibility_range_begin_margin = 6.0 if li > 0 else 0.0; mi.visibility_range_end_margin = 6.0 if b > 0.0 else 0.0
			mi.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
			mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON if shadows and li < 2 else GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
			add_child(mi); tree_mm.append(mm)


## the web build's choice of model per tree (client/src/render/foliage.js): tree_<kind><variant>, picked by hash32(id, 5)
func _real_trees() -> void:
	var names := {}; var any := []
	for k in KINDS:
		var vs := []
		for v in ["", "1", "2", "3", "4"]:
			if assets.has_prop("tree_" + k + v): vs.append("tree_" + k + v)
		names[k] = vs; if any.is_empty() and not vs.is_empty(): any = vs
	if any.is_empty():
		push_warning("The web build has no tree models: drawing stand-in trees."); _trees(); return
	var by := {}
	for t in World.trees:
		var vs: Array = names[t.kind] if not names[t.kind].is_empty() else any
		var n: String = vs[Rng.hash32(t.id, 5) % vs.size()]
		if not by.has(n): by[n] = []
		by[n].append({t = Transform3D(Basis(Vector3.UP, t.rot).scaled(Vector3.ONE * t.s), Vector3(t.x, t.y - 0.06, t.z)), id = t.id})
	for n in by: _place(n, by[n])
	for t in World.trees:
		if t.felled: _hide_tree(t.id)


## boulders, with the web build's pick of model (client/src/render/foliage.js _rock), sunk a little into the slope
func _real_rocks() -> void:
	var names := ["rock2", "rock3", "rock"]; var by := {}
	for r in World.meta.rocks:
		var n: String = names[Rng.hash32(int(float(r.x) * 8), int(float(r.z) * 8)) % 3]
		if not assets.has_prop(n): n = "rock2"
		if not assets.has_prop(n): continue
		var s := float(r.s) * 0.85
		if not by.has(n): by[n] = []
		by[n].append({t = Transform3D(Basis(Vector3.UP, float(r.rot)).scaled(Vector3.ONE * s), Vector3(r.x, World.height_at(r.x, r.z) - 0.25 * s, r.z)), id = -1})
	for n in by: _place(n, by[n])


## street lamps, signs, benches and the like from the world generator
func _real_props() -> void:
	var by := {}
	for o in World.meta.get("props", []):
		if not assets.has_prop(o.model): continue
		if not by.has(o.model): by[o.model] = []
		by[o.model].append({t = Transform3D(Basis(Vector3.UP, float(o.rot)).scaled(Vector3.ONE * float(o.s)), Vector3(o.x, o.y, o.z)), id = -1})
	for n in by: _place(n, by[n])


func _terrain() -> void:
	var img := Image.new(); img.load_png_from_buffer(FileAccess.get_file_as_bytes(World.DATA + "surface.png"))
	var noise := NoiseTexture2D.new(); noise.width = 512; noise.height = 512; noise.seamless = true; noise.generate_mipmaps = true
	var fn := FastNoiseLite.new(); fn.frequency = 0.02; fn.fractal_octaves = 4; noise.noise = fn
	var mat := ShaderMaterial.new(); mat.shader = load("res://world/terrain.gdshader")
	mat.set_shader_parameter("surf", ImageTexture.create_from_image(img))
	mat.set_shader_parameter("noise", noise)
	mat.set_shader_parameter("half_size", float(World.HALF))
	mat.set_shader_parameter("map_size", float(World.N))
	var nrm := PackedVector3Array(); nrm.resize(World.tn * World.tn)
	for j in World.tn:
		for i in World.tn:
			var a := World.H[j * World.tn + maxi(0, i - 1)]; var b := World.H[j * World.tn + mini(World.tn - 1, i + 1)]
			var c := World.H[maxi(0, j - 1) * World.tn + i]; var d := World.H[mini(World.tn - 1, j + 1) * World.tn + i]
			nrm[j * World.tn + i] = Vector3((a - b) / (2.0 * World.grid), 1.0, (c - d) / (2.0 * World.grid)).normalized()
	var CH := 32  # quads per chunk side: 128 m chunks, the whole height grid at full resolution
	var j0 := 0
	while j0 < World.tn - 1:
		var i0 := 0
		while i0 < World.tn - 1:
			var w := mini(CH, World.tn - 1 - i0); var h := mini(CH, World.tn - 1 - j0)
			var verts := PackedVector3Array(); var norms := PackedVector3Array(); var idx := PackedInt32Array()
			for j in h + 1:
				for i in w + 1:
					var q := (j0 + j) * World.tn + i0 + i
					verts.append(Vector3((i0 + i) * World.grid - float(World.HALF), World.H[q], (j0 + j) * World.grid - float(World.HALF))); norms.append(nrm[q])
			for j in h:
				for i in w:
					var a := j * (w + 1) + i
					idx.append_array([a, a + 1, a + w + 1, a + 1, a + w + 2, a + w + 1])
			var arr := []; arr.resize(Mesh.ARRAY_MAX)
			arr[Mesh.ARRAY_VERTEX] = verts; arr[Mesh.ARRAY_NORMAL] = norms; arr[Mesh.ARRAY_INDEX] = idx
			var m := ArrayMesh.new(); m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr); m.surface_set_material(0, mat)
			var mi := MeshInstance3D.new(); mi.mesh = m; add_child(mi)
			i0 += CH
		j0 += CH


func _water() -> void:
	var p := PlaneMesh.new(); p.size = Vector2(float(World.N), float(World.N))
	var m := StandardMaterial3D.new(); m.albedo_color = Color(0.05, 0.09, 0.085, 0.86)
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA; m.roughness = 0.04; m.metallic = 0.15
	p.material = m
	var mi := MeshInstance3D.new(); mi.mesh = p; mi.position.y = 0.0 - 0.06; add_child(mi)


## stacks primitive meshes into one mesh, one surface per material
func _compose(parts: Array) -> ArrayMesh:
	var by_mat := {}
	for p in parts:
		var mat: Material = p[2]
		if not by_mat.has(mat):
			var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES); st.set_material(mat); by_mat[mat] = st
		by_mat[mat].append_from(p[0], 0, p[1])
	var out := ArrayMesh.new()
	for mat in by_mat: by_mat[mat].commit(out)
	return out


func _cyl(top: float, bottom: float, height: float, seg := 7) -> CylinderMesh:
	var c := CylinderMesh.new(); c.top_radius = top; c.bottom_radius = bottom; c.height = height; c.radial_segments = seg; c.rings = 1
	return c


func _mat(col: Color, rough := 0.9) -> StandardMaterial3D:
	var m := StandardMaterial3D.new(); m.albedo_color = col; m.roughness = rough; m.vertex_color_use_as_albedo = true
	return m


func _tree_meshes() -> Array:
	var bark := _mat(Color(0.30, 0.22, 0.16)); var dark := _mat(Color(0.17, 0.25, 0.14)); var leaf := _mat(Color(0.26, 0.34, 0.15))
	var dead := _mat(Color(0.36, 0.32, 0.27))
	var T := func(x: float, y: float, z: float) -> Transform3D: return Transform3D(Basis(), Vector3(x, y, z))
	var conifer := func(spread: float, height: float) -> ArrayMesh:
		var parts := [[_cyl(0.1, 0.28, height * 0.5), T.call(0, height * 0.25, 0), bark]]
		var tiers := 5
		for k in tiers:
			var f := float(k) / tiers
			var r := spread * (1.0 - f * 0.8); var hh := height * 0.30
			parts.append([_cyl(0.0, r, hh, 9), T.call(0, height * (0.22 + f * 0.66) + hh * 0.5, 0), dark])
		return _compose(parts)
	var blob := SphereMesh.new(); blob.radial_segments = 9; blob.rings = 5; blob.radius = 1.0; blob.height = 2.0
	var broad: ArrayMesh = _compose([
		[_cyl(0.16, 0.32, 7.0), T.call(0, 3.5, 0), bark],
		[blob, Transform3D(Basis().scaled(Vector3(3.6, 3.0, 3.6)), Vector3(0, 8.5, 0)), leaf],
		[blob, Transform3D(Basis().scaled(Vector3(2.6, 2.2, 2.6)), Vector3(1.8, 7.0, 0.8)), leaf],
		[blob, Transform3D(Basis().scaled(Vector3(2.4, 2.0, 2.4)), Vector3(-1.5, 7.4, -1.2)), leaf]])
	var bare: ArrayMesh = _compose([
		[_cyl(0.06, 0.26, 10.0), T.call(0, 5.0, 0), dead],
		[_cyl(0.02, 0.09, 3.6), Transform3D(Basis(Vector3.FORWARD, 0.9), Vector3(1.1, 6.5, 0)), dead],
		[_cyl(0.02, 0.08, 3.0), Transform3D(Basis(Vector3.RIGHT, -0.8), Vector3(0, 7.6, 1.0)), dead]])
	return [conifer.call(2.6, 17.0), conifer.call(3.3, 15.0), broad, bare]  # pine, fir, broadleaf, dead


func _trees() -> void:
	var meshes := _tree_meshes()
	var per := [[], [], [], []]
	for t in World.trees: per[KINDS.find(t.kind)].append(t)
	for kind in 4:
		var list: Array = per[kind]
		var mm := MultiMesh.new(); mm.transform_format = MultiMesh.TRANSFORM_3D; mm.use_colors = true; mm.mesh = meshes[kind]
		mm.instance_count = list.size()
		for i in list.size():
			var t: Dictionary = list[i]; var o: int = t.id * 6; var s: float = t.s
			mm.set_instance_transform(i, Transform3D(Basis(Vector3.UP, t.rot).scaled(Vector3(s, s * (0.9 + fmod(o * 0.618, 0.25)), s)), Vector3(t.x, t.y - 0.15, t.z)))
			tree_slot[t.id] = [[tree_mm.size(), i]]
			var v := 0.82 + fmod(o * 0.3819, 0.36)
			mm.set_instance_color(i, Color(v, v * (0.96 + fmod(o * 0.17, 0.08)), v * 0.92))
		var mmi := MultiMeshInstance3D.new(); mmi.multimesh = mm; add_child(mmi); tree_mm.append(mm)


func _buildings() -> void:
	var box := BoxMesh.new()
	var mat := ShaderMaterial.new(); mat.shader = load("res://world/building.gdshader"); box.material = mat
	var bl: Array = World.buildings
	var mm := MultiMesh.new(); mm.transform_format = MultiMesh.TRANSFORM_3D; mm.use_colors = true; mm.mesh = box; mm.instance_count = bl.size()
	var tint := {"apartment": Color(0.62, 0.55, 0.48), "office": Color(0.55, 0.58, 0.62), "hospital": Color(0.80, 0.80, 0.78), "house": Color(0.70, 0.64, 0.55), "shop": Color(0.66, 0.60, 0.52)}
	for i in bl.size():
		var b: Dictionary = bl[i]; var h := float(b.floors) * World.FLOOR_H + 0.6
		var y := float(b.y) - 1.0; h += 1.0  # sink the base so slopes never show under it
		mm.set_instance_transform(i, Transform3D(Basis().scaled(Vector3(b.w, h, b.d)), Vector3(float(b.x) + b.w * 0.5, y + h * 0.5, float(b.z) + b.d * 0.5)))
		mm.set_instance_color(i, tint.get(b.type, Color(0.6, 0.58, 0.55)))
	var mmi := MultiMeshInstance3D.new(); mmi.multimesh = mm; add_child(mmi)


func _rocks() -> void:
	var s := SphereMesh.new(); s.radial_segments = 7; s.rings = 4; s.material = _mat(Color(0.46, 0.44, 0.41), 1.0)
	var rl: Array = World.meta.rocks
	var mm := MultiMesh.new(); mm.transform_format = MultiMesh.TRANSFORM_3D; mm.mesh = s; mm.instance_count = rl.size()
	for i in rl.size():
		var r: Dictionary = rl[i]; var k := float(r.s)
		mm.set_instance_transform(i, Transform3D(Basis(Vector3.UP, float(r.rot)).scaled(Vector3(k * 1.3, k * 0.75, k)), Vector3(r.x, float(r.y) - k * 0.15, r.z)))
	var mmi := MultiMeshInstance3D.new(); mmi.multimesh = mm; add_child(mmi)
