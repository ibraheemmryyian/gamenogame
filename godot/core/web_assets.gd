class_name WebAssets
extends RefCounted
## Reads the models, textures and skies that the web build made with `npm run assets` (client/public/assets/,
## described by props.json), so Godot draws the same trees, rocks and props as the web game.
## The format is the one client/src/assets.js reads: one .bin per prop with {offset} views, int16 normals, v-down UVs.
## Set HUSH_ASSETS to point somewhere else. Returns nothing usable (ok == false) when the folder isn't there.

var root := ""
var ok := false
var manifest: Dictionary = {}
var _mats: Array = []          # built lazily, index = props.json materials index
var _tex := {}
var _props := {}


func _init(dir := "") -> void:
	root = dir if dir != "" else OS.get_environment("HUSH_ASSETS")
	if root == "": root = ProjectSettings.globalize_path("res://").path_join("../client/public/assets").simplify_path()
	var f := root.path_join("props.json")
	if not FileAccess.file_exists(f): return
	var m = JSON.parse_string(FileAccess.get_file_as_string(f))
	if typeof(m) != TYPE_DICTIONARY:
		push_error("Web build assets: %s is not valid JSON; run  npm run assets  again" % f); return
	manifest = m; _mats.resize(manifest.get("materials", []).size()); ok = true


func has_prop(name: String) -> bool: return ok and manifest.get("props", {}).has(name)
func prop_names() -> Array: return manifest.get("props", {}).keys() if ok else []


## {lods: [{mesh: ArrayMesh, dist: float}], size: [x, y, z], extra...} or {} when missing
func prop(name: String) -> Dictionary:
	if _props.has(name): return _props[name]
	if not has_prop(name): return {}
	var p: Dictionary = manifest.props[name]
	var buf := FileAccess.get_file_as_bytes(root.path_join(p.bin))
	if buf.is_empty():
		push_error("Web build assets: cannot read %s" % p.bin); return {}
	var lods := []
	for l in p.lods: lods.append({mesh = _mesh(buf, l.geo, l.mats), dist = float(l.get("dist", 0.0))})
	var out := {lods = lods, size = p.get("size", [1, 1, 1])}
	out.merge(p.get("extra", {}))
	_props[name] = out
	return out


func _mesh(buf: PackedByteArray, g: Dictionary, mats: Array) -> ArrayMesh:
	var nv := int(g.nv); var ni := int(g.ni)
	var pf := buf.slice(int(g.pos), int(g.pos) + nv * 12).to_float32_array()
	var uf := buf.slice(int(g.uv), int(g.uv) + nv * 8).to_float32_array()
	var pos := PackedVector3Array(); var nrm := PackedVector3Array(); var uv := PackedVector2Array()
	pos.resize(nv); nrm.resize(nv); uv.resize(nv)
	var no := int(g.nrm)
	for i in nv:
		pos[i] = Vector3(pf[i * 3], pf[i * 3 + 1], pf[i * 3 + 2])
		nrm[i] = Vector3(buf.decode_s16(no + i * 6), buf.decode_s16(no + i * 6 + 2), buf.decode_s16(no + i * 6 + 4)) / 32767.0
		uv[i] = Vector2(uf[i * 2], uf[i * 2 + 1])
	var col := PackedColorArray()
	if g.has("col"):
		col.resize(nv); var co := int(g.col)
		for i in nv: col[i] = Color(buf[co + i * 3] / 255.0, buf[co + i * 3 + 1] / 255.0, buf[co + i * 3 + 2] / 255.0)
	var idx := PackedInt32Array(); idx.resize(ni); var io := int(g.idx); var wide := int(g.get("i32", 0)) == 1
	for i in ni: idx[i] = buf.decode_u32(io + i * 4) if wide else buf.decode_u16(io + i * 2)
	var groups: Array = g.get("groups", [[0, ni, 0]])
	var mesh := ArrayMesh.new()
	for gr in groups:
		var s := int(gr[0]); var n := int(gr[1]); var sub := PackedInt32Array(); sub.resize(n)
		for k in range(0, n, 3):  # three.js fronts are counter-clockwise, Godot's clockwise
			sub[k] = idx[s + k]; sub[k + 1] = idx[s + k + 2]; sub[k + 2] = idx[s + k + 1]
		var arr := []; arr.resize(Mesh.ARRAY_MAX)
		arr[Mesh.ARRAY_VERTEX] = pos; arr[Mesh.ARRAY_NORMAL] = nrm; arr[Mesh.ARRAY_TEX_UV] = uv; arr[Mesh.ARRAY_INDEX] = sub
		if not col.is_empty(): arr[Mesh.ARRAY_COLOR] = col
		var st := SurfaceTool.new(); st.create_from_arrays(arr); st.generate_tangents()
		var gi := int(gr[2]); var mi := int(mats[gi]) if gi < mats.size() else int(mats[0])
		st.set_material(material(mi, not col.is_empty()))
		st.commit(mesh)
	return mesh


## props.json material -> Godot material: map, normal map, AO/rough/metal (ORM), alpha test, two-sided, emission
func material(i: int, vcol := false) -> Material:
	if _mats[i] != null and not vcol: return _mats[i]
	var m: Dictionary = manifest.materials[i]
	var mat: BaseMaterial3D = ORMMaterial3D.new() if m.has("arm") else StandardMaterial3D.new()
	var c: Array = m.get("color", [1, 1, 1]); mat.albedo_color = Color(c[0], c[1], c[2])
	mat.roughness = float(m.get("rough", 1.0)); mat.metallic = float(m.get("metal", 1.0 if m.has("arm") else 0.0))
	var rep := bool(m.get("repeat", false))
	mat.texture_repeat = rep
	if m.has("map"): mat.albedo_texture = texture(m.map, true)
	if m.has("normal"): mat.normal_enabled = true; mat.normal_texture = texture(m.normal, false)
	if m.has("arm"): (mat as ORMMaterial3D).orm_texture = texture(m.arm, false)
	if m.has("alphaTest"):
		mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR; mat.alpha_scissor_threshold = float(m.alphaTest); mat.alpha_antialiasing_mode = BaseMaterial3D.ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE
	if m.has("opacity"): mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA; mat.albedo_color.a = float(m.opacity)
	if m.get("double", false): mat.cull_mode = BaseMaterial3D.CULL_DISABLED
	if m.has("emissive"):
		var e: Array = m.emissive; mat.emission_enabled = true; mat.emission = Color(e[0], e[1], e[2]); mat.emission_energy_multiplier = float(m.get("emissiveIntensity", 1.0))
	if m.get("foliage", false): mat.specular_mode = BaseMaterial3D.SPECULAR_DISABLED; mat.backlight_enabled = true; mat.backlight = Color(0.25, 0.3, 0.15)
	if vcol: mat.vertex_color_use_as_albedo = true  # baked occlusion
	else: _mats[i] = mat
	return mat


func texture(url: String, srgb: bool) -> Texture2D:
	if _tex.has(url): return _tex[url]
	var img := Image.load_from_file(root.path_join(url))
	if img == null or img.is_empty():
		push_error("Web build assets: cannot read texture %s" % url); _tex[url] = null; return null
	img.generate_mipmaps(not srgb)
	var t := ImageTexture.create_from_image(img); _tex[url] = t
	return t


## sky picture for PanoramaSkyMaterial: day, dusk or night (Radiance .hdr)
func hdri(name: String) -> Texture2D:
	var h: Dictionary = manifest.get("hdri", {})
	if not h.has(name): return null
	var img := Image.load_from_file(root.path_join(h[name]))
	return null if img == null or img.is_empty() else ImageTexture.create_from_image(img)
