class_name WorldTerrain
extends Node3D
## The ground you walk on, drawn so that it matches the server's ground exactly where it matters.
## The server and World give the height as a bilinear blend of a 4 m grid (shared/worldgen.js cellHeight). A mesh
## made only of the 4 m grid points cuts each square into two flat triangles, which can sit a metre or more above that
## blend on a ridge, so the player looked sunk to the chest. Near the camera every 64 m chunk is therefore drawn with
## a vertex every metre, sampled from the same blend (within a centimetre of the walkable ground); further out the 4 m
## grid is enough. Chunk borders lie on 4 m grid lines, where the blend is a straight line, so the two levels meet
## without cracks. Normals are blended from the grid too, so the light doesn't change when a chunk switches level.

const CHUNK := 64            # metres per chunk side, a multiple of the 4 m height grid
const NEAR_STEP := 1         # metres between vertices near the camera
const FAR_STEP := 4          # the height grid itself
const NEAR_R := 200.0        # chunks whose nearest point is closer than this get the 1 m mesh
const KEEP_R := 320.0        # 1 m meshes further than this are freed again
const FIRST_R := 120.0       # built at once on the first frame, so the first picture has no coarse ground underfoot
const BUDGET_MS := 6.0       # time per frame for building 1 m chunks after that
const LAYERS := ["grass", "dirt", "rock", "gravel", "asphalt", "concrete"]  # texture layers, in the shader's order
const TEX := "res://world/assets/terrain/"

var w: Node                  # the World autoload (or a test's own copy)
var material: Material
var _nrm := PackedVector3Array()
var _far := {}               # Vector2i -> MeshInstance3D
var _near := {}              # Vector2i -> MeshInstance3D
var _first := true


func _init(world: Node = null, mat: Material = null) -> void:
	w = world; material = mat


func _ready() -> void:
	if w == null: w = get_node("/root/World")
	_nrm = grid_normals(w)
	var n := chunks_per_side(w)
	for cj in n:
		for ci in n:
			var k := Vector2i(ci, cj)
			var mi := _instance(chunk_arrays(w, _nrm, ci * CHUNK, cj * CHUNK, FAR_STEP))
			mi.name = "Far_%d_%d" % [ci, cj]; add_child(mi); _far[k] = mi


func _process(_dt: float) -> void:
	var cam := get_viewport().get_camera_3d()
	if cam == null: return
	var p := cam.global_position
	var want: Array = []
	for k in _far:
		var d := _chunk_dist(k, p)
		if d < NEAR_R and not _near.has(k): want.append([d, k])
		elif d > KEEP_R and _near.has(k):
			_near[k].queue_free(); _near.erase(k); _far[k].visible = true
	want.sort_custom(func(a, b): return a[0] < b[0])
	var t0 := Time.get_ticks_usec()
	for e in want:
		if not _first and float(Time.get_ticks_usec() - t0) > BUDGET_MS * 1000.0: break
		if _first and e[0] > FIRST_R: break
		var k: Vector2i = e[1]
		var mi := _instance(chunk_arrays(w, _nrm, k.x * CHUNK, k.y * CHUNK, NEAR_STEP))
		mi.name = "Near_%d_%d" % [k.x, k.y]; add_child(mi); _near[k] = mi; _far[k].visible = false
	_first = false


func _chunk_dist(k: Vector2i, p: Vector3) -> float:
	var x0 := k.x * CHUNK - float(w.HALF); var z0 := k.y * CHUNK - float(w.HALF)
	var dx := maxf(maxf(x0 - p.x, 0.0), p.x - (x0 + CHUNK)); var dz := maxf(maxf(z0 - p.z, 0.0), p.z - (z0 + CHUNK))
	return sqrt(dx * dx + dz * dz)


func _instance(arr: Array) -> MeshInstance3D:
	var m := ArrayMesh.new(); m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
	if material: m.surface_set_material(0, material)
	var mi := MeshInstance3D.new(); mi.mesh = m
	return mi


## the ground material: textures loaded straight from the PNGs (no import step), the surface map, a slow noise for patches
static func make_material(world: Node) -> ShaderMaterial:
	var mat := ShaderMaterial.new(); mat.shader = load("res://world/terrain.gdshader")
	var img := Image.new(); img.load_png_from_buffer(FileAccess.get_file_as_bytes(world.DATA + "surface.png"))
	mat.set_shader_parameter("surf", ImageTexture.create_from_image(img))
	var noise := NoiseTexture2D.new(); noise.width = 512; noise.height = 512; noise.seamless = true; noise.generate_mipmaps = true
	var fn := FastNoiseLite.new(); fn.frequency = 0.02; fn.fractal_octaves = 4; noise.noise = fn
	mat.set_shader_parameter("noise", noise)
	mat.set_shader_parameter("half_size", float(world.HALF))
	mat.set_shader_parameter("map_size", float(world.N))
	for kind in ["albedo", "normal"]:
		var imgs: Array[Image] = []
		for l in LAYERS:
			var path: String = TEX + l + "_" + kind + ".png"
			var im := Image.new()
			if not FileAccess.file_exists(path) or im.load_png_from_buffer(FileAccess.get_file_as_bytes(path)) != OK:
				push_error("Terrain texture %s is missing: run  python3 godot/world/tools/make_textures.py  in the repository." % path)
				im = Image.create(4, 4, false, Image.FORMAT_RGBA8); im.fill(Color(0.3, 0.32, 0.2, 0.5) if kind == "albedo" else Color(0.5, 0.5, 1.0, 0.9))
			im.convert(Image.FORMAT_RGBA8)
			if not imgs.is_empty() and im.get_size() != imgs[0].get_size(): im.resize(imgs[0].get_width(), imgs[0].get_height())
			im.generate_mipmaps()
			imgs.append(im)
		var arr := Texture2DArray.new(); arr.create_from_images(imgs)
		mat.set_shader_parameter("albedo" if kind == "albedo" else "normals", arr)
	return mat


## how many 1 m meshes are built now (for tests and the debug overlay)
func near_count() -> int: return _near.size()


static func chunks_per_side(world: Node) -> int: return ceili(float(world.N) / CHUNK)


## per grid point normals from central differences, as the web build's ground does
static func grid_normals(world: Node) -> PackedVector3Array:
	var tn: int = world.tn; var g: float = world.grid; var H: PackedFloat32Array = world.H
	var out := PackedVector3Array(); out.resize(tn * tn)
	for j in tn:
		for i in tn:
			var a := H[j * tn + maxi(0, i - 1)]; var b := H[j * tn + mini(tn - 1, i + 1)]
			var c := H[maxi(0, j - 1) * tn + i]; var d := H[mini(tn - 1, j + 1) * tn + i]
			out[j * tn + i] = Vector3((a - b) / (2.0 * g), 1.0, (c - d) / (2.0 * g)).normalized()
	return out


## mesh arrays for the chunk whose corner is at cell (x0, z0), with a vertex every `step` metres.
## Heights are the same bilinear blend of the 4 m grid that World.height_at uses.
static func chunk_arrays(world: Node, nrm: PackedVector3Array, x0: int, z0: int, step: int) -> Array:
	var tn: int = world.tn; var g: float = world.grid; var H: PackedFloat32Array = world.H; var half := float(world.HALF)
	var size := mini(CHUNK, int(world.N) - x0); var sz := mini(CHUNK, int(world.N) - z0)
	var nx := size / step; var nz := sz / step
	var verts := PackedVector3Array(); verts.resize((nx + 1) * (nz + 1))
	var norms := PackedVector3Array(); norms.resize(verts.size())
	var q := 0
	for j in nz + 1:
		var cz := float(z0 + j * step); var gz := clampf(cz / g, 0.0, tn - 1.001); var jj := int(gz); var v := gz - jj
		for i in nx + 1:
			var cx := float(x0 + i * step); var gx := clampf(cx / g, 0.0, tn - 1.001); var ii := int(gx); var u := gx - ii
			var a := jj * tn + ii
			var h := lerpf(lerpf(H[a], H[a + 1], u), lerpf(H[a + tn], H[a + tn + 1], u), v)
			verts[q] = Vector3(cx - half, h, cz - half)
			norms[q] = nrm[a].lerp(nrm[a + 1], u).lerp(nrm[a + tn].lerp(nrm[a + tn + 1], u), v).normalized()
			q += 1
	var idx := PackedInt32Array(); idx.resize(nx * nz * 6)
	q = 0
	for j in nz:
		for i in nx:
			var a := j * (nx + 1) + i
			idx[q] = a; idx[q + 1] = a + 1; idx[q + 2] = a + nx + 1
			idx[q + 3] = a + 1; idx[q + 4] = a + nx + 2; idx[q + 5] = a + nx + 1
			q += 6
	var arr := []; arr.resize(Mesh.ARRAY_MAX)
	arr[Mesh.ARRAY_VERTEX] = verts; arr[Mesh.ARRAY_NORMAL] = norms; arr[Mesh.ARRAY_INDEX] = idx
	return arr


## height of the drawn surface at world x, z for chunk arrays made by chunk_arrays (the triangle the point falls in)
static func drawn_height(arr: Array, x0: int, z0: int, step: int, half: float, x: float, z: float) -> float:
	var verts: PackedVector3Array = arr[Mesh.ARRAY_VERTEX]; var idx: PackedInt32Array = arr[Mesh.ARRAY_INDEX]
	var nx := int(sqrt(float(verts.size()))) - 1
	var fx := (x + half - x0) / step; var fz := (z + half - z0) / step
	var i := clampi(int(fx), 0, nx - 1); var j := clampi(int(fz), 0, nx - 1)
	var q := (j * nx + i) * 6
	var from := Vector3(x, 1e4, z); var dir := Vector3.DOWN
	for t in 2:
		var hit = Geometry3D.ray_intersects_triangle(from, dir, verts[idx[q + t * 3]], verts[idx[q + t * 3 + 1]], verts[idx[q + t * 3 + 2]])
		if hit == null: hit = Geometry3D.ray_intersects_triangle(from, dir, verts[idx[q + t * 3]], verts[idx[q + t * 3 + 2]], verts[idx[q + t * 3 + 1]])
		if hit != null: return hit.y
	return NAN
