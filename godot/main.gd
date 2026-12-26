extends Node3D
## z1 native prototype: loads the world that tools/export-world.mjs writes from the game's own seed,
## and draws all of it at once: full terrain, every tree, every building, out to the far edge of the map.
## No tree cap and no distance cut-off. Controls are on screen.

const WORLD := "res://world/"
const FAR := 8000.0

var meta: Dictionary
var H: PackedFloat32Array
var tn := 0
var grid := 4.0
var half := 768.0

var cam: Camera3D
var hud: Label
var yaw := 0.0
var pitch := 0.0
var walking := false
var vel_y := 0.0
var shot := ""
var shot_frames := 0
var frame_ms: Array[float] = []


func _ready() -> void:
	var t0 := Time.get_ticks_msec()
	meta = JSON.parse_string(FileAccess.get_file_as_string(WORLD + "world.json"))
	H = FileAccess.get_file_as_bytes(WORLD + "height.bin").to_float32_array()
	tn = int(meta.verts); grid = float(meta.grid); half = float(meta.half)
	_environment()
	_terrain()
	_water()
	_trees()
	_buildings()
	_rocks()
	_cars()
	_camera()
	_hud()
	print("z1 prototype: world built in %d ms, %d trees, %d buildings" % [Time.get_ticks_msec() - t0, int(meta.treeCount), meta.buildings.size()])
	for a in OS.get_cmdline_user_args():
		if a.begins_with("shot="): shot = a.substr(5)
		elif a.begins_with("pos="): var p := a.substr(4).split_floats(","); cam.position = Vector3(p[0], p[1], p[2])
		elif a.begins_with("look="): var l := a.substr(5).split_floats(","); _look_at(Vector3(l[0], l[1], l[2]))


## ground height at world x,z, the same bilinear lookup the game uses
func height_at(x: float, z: float) -> float:
	var gx := clampf((x + half) / grid, 0.0, tn - 1.001)
	var gz := clampf((z + half) / grid, 0.0, tn - 1.001)
	var i := int(gx); var j := int(gz); var u := gx - i; var v := gz - j; var q := j * tn + i
	return lerpf(lerpf(H[q], H[q + 1], u), lerpf(H[q + tn], H[q + tn + 1], u), v)


func _environment() -> void:
	var sky_mat := ProceduralSkyMaterial.new()
	sky_mat.sky_top_color = Color(0.32, 0.47, 0.68)
	sky_mat.sky_horizon_color = Color(0.70, 0.74, 0.78)
	sky_mat.ground_horizon_color = Color(0.62, 0.64, 0.66)
	sky_mat.ground_bottom_color = Color(0.25, 0.25, 0.24)
	var sky := Sky.new(); sky.sky_material = sky_mat
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY; env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY; env.ambient_light_energy = 0.9
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_AGX; env.tonemap_exposure = 1.05
	# a light haze for depth: about a third at the far side of the map, so it still reads clearly
	env.fog_enabled = true; env.fog_mode = Environment.FOG_MODE_EXPONENTIAL
	env.fog_density = 0.00028; env.fog_light_color = Color(0.66, 0.70, 0.75)
	env.fog_aerial_perspective = 0.6; env.fog_sky_affect = 0.25
	env.ssao_enabled = true; env.ssao_radius = 1.5
	env.glow_enabled = true; env.glow_intensity = 0.25
	var we := WorldEnvironment.new(); we.environment = env; add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-38, -35, 0); sun.light_energy = 1.25; sun.light_color = Color(1.0, 0.95, 0.87)
	sun.shadow_enabled = true; sun.directional_shadow_max_distance = 350.0
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	add_child(sun)


func _terrain() -> void:
	var img := Image.new(); img.load_png_from_buffer(FileAccess.get_file_as_bytes(WORLD + "surface.png"))
	var noise := NoiseTexture2D.new(); noise.width = 512; noise.height = 512; noise.seamless = true; noise.generate_mipmaps = true
	var fn := FastNoiseLite.new(); fn.frequency = 0.02; fn.fractal_octaves = 4; noise.noise = fn
	var mat := ShaderMaterial.new(); mat.shader = load("res://terrain.gdshader")
	mat.set_shader_parameter("surf", ImageTexture.create_from_image(img))
	mat.set_shader_parameter("noise", noise)
	mat.set_shader_parameter("half_size", half)
	mat.set_shader_parameter("map_size", float(meta.size))
	var nrm := PackedVector3Array(); nrm.resize(tn * tn)
	for j in tn:
		for i in tn:
			var a := H[j * tn + maxi(0, i - 1)]; var b := H[j * tn + mini(tn - 1, i + 1)]
			var c := H[maxi(0, j - 1) * tn + i]; var d := H[mini(tn - 1, j + 1) * tn + i]
			nrm[j * tn + i] = Vector3((a - b) / (2.0 * grid), 1.0, (c - d) / (2.0 * grid)).normalized()
	var CH := 32  # quads per chunk side: 128 m chunks, the whole height grid at full resolution
	var j0 := 0
	while j0 < tn - 1:
		var i0 := 0
		while i0 < tn - 1:
			var w := mini(CH, tn - 1 - i0); var h := mini(CH, tn - 1 - j0)
			var verts := PackedVector3Array(); var norms := PackedVector3Array(); var idx := PackedInt32Array()
			for j in h + 1:
				for i in w + 1:
					var q := (j0 + j) * tn + i0 + i
					verts.append(Vector3((i0 + i) * grid - half, H[q], (j0 + j) * grid - half)); norms.append(nrm[q])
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
	var p := PlaneMesh.new(); p.size = Vector2(float(meta.size), float(meta.size))
	var m := StandardMaterial3D.new(); m.albedo_color = Color(0.05, 0.09, 0.085, 0.86)
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA; m.roughness = 0.04; m.metallic = 0.15
	p.material = m
	var mi := MeshInstance3D.new(); mi.mesh = p; mi.position.y = float(meta.water) - 0.06; add_child(mi)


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
	var tr := FileAccess.get_file_as_bytes(WORLD + "trees.bin").to_float32_array()
	var meshes := _tree_meshes(); var n := int(meta.treeCount)
	var per := [[], [], [], []]
	for k in n: per[int(tr[k * 6 + 5])].append(k)
	for kind in 4:
		var list: Array = per[kind]
		var mm := MultiMesh.new(); mm.transform_format = MultiMesh.TRANSFORM_3D; mm.use_colors = true; mm.mesh = meshes[kind]
		mm.instance_count = list.size()
		for i in list.size():
			var o: int = list[i] * 6; var s := tr[o + 3]
			mm.set_instance_transform(i, Transform3D(Basis(Vector3.UP, tr[o + 4]).scaled(Vector3(s, s * (0.9 + fmod(o * 0.618, 0.25)), s)), Vector3(tr[o], tr[o + 1] - 0.15, tr[o + 2])))
			var v := 0.82 + fmod(o * 0.3819, 0.36)
			mm.set_instance_color(i, Color(v, v * (0.96 + fmod(o * 0.17, 0.08)), v * 0.92))
		var mmi := MultiMeshInstance3D.new(); mmi.multimesh = mm; add_child(mmi)


func _buildings() -> void:
	var box := BoxMesh.new()
	var mat := ShaderMaterial.new(); mat.shader = load("res://building.gdshader"); box.material = mat
	var bl: Array = meta.buildings
	var mm := MultiMesh.new(); mm.transform_format = MultiMesh.TRANSFORM_3D; mm.use_colors = true; mm.mesh = box; mm.instance_count = bl.size()
	var tint := {"apartment": Color(0.62, 0.55, 0.48), "office": Color(0.55, 0.58, 0.62), "hospital": Color(0.80, 0.80, 0.78), "house": Color(0.70, 0.64, 0.55), "shop": Color(0.66, 0.60, 0.52)}
	for i in bl.size():
		var b: Dictionary = bl[i]; var h := float(b.floors) * float(meta.floorHeight) + 0.6
		var y := float(b.y) - 1.0; h += 1.0  # sink the base so slopes never show under it
		mm.set_instance_transform(i, Transform3D(Basis().scaled(Vector3(b.w, h, b.d)), Vector3(float(b.x) + b.w * 0.5, y + h * 0.5, float(b.z) + b.d * 0.5)))
		mm.set_instance_color(i, tint.get(b.type, Color(0.6, 0.58, 0.55)))
	var mmi := MultiMeshInstance3D.new(); mmi.multimesh = mm; add_child(mmi)


func _rocks() -> void:
	var s := SphereMesh.new(); s.radial_segments = 7; s.rings = 4; s.material = _mat(Color(0.46, 0.44, 0.41), 1.0)
	var rl: Array = meta.rocks
	var mm := MultiMesh.new(); mm.transform_format = MultiMesh.TRANSFORM_3D; mm.mesh = s; mm.instance_count = rl.size()
	for i in rl.size():
		var r: Dictionary = rl[i]; var k := float(r.s)
		mm.set_instance_transform(i, Transform3D(Basis(Vector3.UP, float(r.rot)).scaled(Vector3(k * 1.3, k * 0.75, k)), Vector3(r.x, float(r.y) - k * 0.15, r.z)))
	var mmi := MultiMeshInstance3D.new(); mmi.multimesh = mm; add_child(mmi)


func _cars() -> void:
	var body := BoxMesh.new(); body.size = Vector3(1.8, 1.3, 4.4); body.material = _mat(Color(0.55, 0.55, 0.55), 0.6)
	var cl: Array = meta.cars
	var mm := MultiMesh.new(); mm.transform_format = MultiMesh.TRANSFORM_3D; mm.use_colors = true; mm.mesh = body; mm.instance_count = cl.size()
	var paints := [Color(0.5, 0.12, 0.1), Color(0.15, 0.2, 0.32), Color(0.75, 0.74, 0.7), Color(0.12, 0.12, 0.12), Color(0.35, 0.38, 0.3)]
	for i in cl.size():
		var c: Dictionary = cl[i]
		mm.set_instance_transform(i, Transform3D(Basis(Vector3.UP, float(c.rot)), Vector3(c.x, height_at(c.x, c.z) + 0.7, c.z)))
		mm.set_instance_color(i, paints[i % paints.size()])
	var mmi := MultiMeshInstance3D.new(); mmi.multimesh = mm; add_child(mmi)


func _camera() -> void:
	cam = Camera3D.new(); cam.far = FAR; cam.near = 0.1; cam.fov = 70; add_child(cam)
	# start on the high ground in the north-west, looking across the whole map to the city
	var start := Vector3(-560, 0, -540); start.y = height_at(start.x, start.z) + 6.0
	cam.position = start; _look_at(Vector3(40, 20, 0))


func _look_at(p: Vector3) -> void:
	var d := (p - cam.position).normalized()
	yaw = atan2(-d.x, -d.z); pitch = asin(clampf(d.y, -1, 1)); cam.rotation = Vector3(pitch, yaw, 0)


func _hud() -> void:
	var layer := CanvasLayer.new(); add_child(layer)
	hud = Label.new(); hud.position = Vector2(14, 10)
	hud.add_theme_color_override("font_shadow_color", Color.BLACK); hud.add_theme_constant_override("shadow_offset_x", 1); hud.add_theme_constant_override("shadow_offset_y", 1)
	layer.add_child(hud)


func _unhandled_input(e: InputEvent) -> void:
	if e is InputEventMouseButton and e.pressed: Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
	elif e is InputEventKey and e.pressed and e.keycode == KEY_ESCAPE: Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	elif e is InputEventKey and e.pressed and e.keycode == KEY_F: walking = not walking; vel_y = 0.0
	elif e is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		yaw -= e.relative.x * 0.0022; pitch = clampf(pitch - e.relative.y * 0.0022, -1.5, 1.5); cam.rotation = Vector3(pitch, yaw, 0)


func _process(dt: float) -> void:
	frame_ms.append(dt * 1000.0); if frame_ms.size() > 120: frame_ms.pop_front()
	var f := -cam.global_transform.basis.z; var r := cam.global_transform.basis.x
	var mv := Vector3.ZERO
	if Input.is_key_pressed(KEY_W): mv += f
	if Input.is_key_pressed(KEY_S): mv -= f
	if Input.is_key_pressed(KEY_D): mv += r
	if Input.is_key_pressed(KEY_A): mv -= r
	var speed := 6.0 if walking else 40.0
	if Input.is_key_pressed(KEY_SHIFT): speed *= 4.0
	if walking:
		mv.y = 0.0
		var g := height_at(cam.position.x, cam.position.z) + 1.7
		vel_y -= 20.0 * dt
		if Input.is_key_pressed(KEY_SPACE) and cam.position.y <= g + 0.05: vel_y = 6.5
		cam.position.y = maxf(g, cam.position.y + vel_y * dt)
		if cam.position.y <= g: vel_y = 0.0
	else:
		if Input.is_key_pressed(KEY_E) or Input.is_key_pressed(KEY_SPACE): mv.y += 1.0
		if Input.is_key_pressed(KEY_Q) or Input.is_key_pressed(KEY_CTRL): mv.y -= 1.0
	if mv.length() > 0.0: cam.position += mv.normalized() * speed * dt
	cam.position.x = clampf(cam.position.x, -half, half); cam.position.z = clampf(cam.position.z, -half, half)
	if not walking: cam.position.y = maxf(cam.position.y, height_at(cam.position.x, cam.position.z) + 1.0)
	var avg := 0.0
	for m in frame_ms: avg += m
	avg /= maxf(1.0, frame_ms.size())
	var prims := RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_PRIMITIVES_IN_FRAME)
	var calls := RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME)
	hud.text = "%d fps (%.1f ms)   %d draw calls   %.1fM triangles\nAll %d trees and %d buildings drawn, view distance: the whole map (%.1f km across)\n%s   WASD move, mouse look (click), Shift faster, %s, F %s, Esc frees the mouse" % [
		Engine.get_frames_per_second(), avg, calls, prims / 1e6, int(meta.treeCount), meta.buildings.size(), float(meta.size) / 1000.0,
		"Walking" if walking else "Flying", "Space jump" if walking else "E/Q up and down", "to fly" if walking else "to walk"]
	if shot != "":
		shot_frames += 1
		if shot_frames == 90:
			get_viewport().get_texture().get_image().save_png(shot)
			print("z1 prototype: saved %s, avg frame %.1f ms, %d draw calls, %.2fM triangles" % [shot, avg, calls, prims / 1e6])
			get_tree().quit()
