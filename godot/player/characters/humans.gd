class_name Humans
extends RefCounted
## The people library: skinned bodies, their shared 33-bone skeleton and every animation clip, in the web build's own
## format (client/public/assets/humans.json). Clips are baked into one float texture, a row per frame and three texels
## per bone holding that bone's 3x4 skinning matrix, so any number of people animate on the GPU from one texture.
##
## Two sources, the first that exists wins:
##   1. the web build's dressed people, if they were built or copied in (see `WEB_DIRS`, or the command line `humans=<dir>`);
##   2. the stand-ins committed under res://player/assets/, made by tools/build-godot-humans.mjs from the MakeHuman
##      base body (CC0) and CMU motion capture, with clothing painted on.
## Both share the skeleton and the clips, so the animation code is the same for either.

const SKIN_SHADER := preload("res://player/characters/skin.gdshader")
const OWN_DIR := "res://player/assets"
const WEB_DIRS := ["res://player/assets_web", "res://../client/public/assets"]

static var _shared: Humans = null
static var _tried := false

var root := ""
var ok := false
var bone_names: PackedStringArray = []
var parent: PackedInt32Array = []
var rest: PackedVector3Array = []   # offset from the parent joint (the hips: absolute)
var joint: PackedVector3Array = []  # bind position of each joint, model space, 1.75 m person
var idx := {}                       # bone name -> index
var clips := {}                     # name -> {row, frames, fps, speed, loop, ...}
var bone_image: Image
var bone_tex: ImageTexture
var bone_data: PackedFloat32Array   # the same numbers as bone_image, for poses on the CPU
var bones_w := 0
var grip := Transform3D.IDENTITY        # hand bind space -> gun, barrel along +z (web convention)
var grip_melee := Transform3D.IDENTITY  # hand bind space -> handle, blade up past the thumb
var hand_bone := 0
var head_bone := 0
var variants: Array[Dictionary] = []    # {id, kind, sex, tags, scale, lods: [ArrayMesh], material}
var _manifest := {}
var _poses := {}


## the library everyone shares; loaded on first use. Null when no people assets exist at all.
static func shared() -> Humans:
	if not _tried:
		_tried = true
		var dirs: Array = []
		for a in OS.get_cmdline_user_args():
			if a.begins_with("humans="): dirs.append(a.substr(7))
		dirs.append_array(WEB_DIRS); dirs.append(OWN_DIR)
		for d in dirs:
			if FileAccess.file_exists(d.path_join("humans.json")):
				var h := Humans.new()
				if h.load_dir(d):
					_shared = h; break
		if _shared == null:
			push_error("No people found: run `node tools/fetch-assets.mjs mh cmu && node tools/build-godot-humans.mjs`, or check res://player/assets/humans.json. Falling back to stand-in shapes.")
	return _shared


static func reset() -> void:
	_shared = null; _tried = false


func load_dir(dir: String) -> bool:
	root = dir
	var j = JSON.parse_string(FileAccess.get_file_as_string(dir.path_join("humans.json")))
	if typeof(j) != TYPE_DICTIONARY or not j.has("skeleton") or not j.has("boneTex"):
		push_error("%s/humans.json has no skeleton or clips; rebuild it with tools/build-godot-humans.mjs" % dir)
		return false
	if (j.get("variants", []) as Array).is_empty():
		return false # clips only (the web build's `node tools/build-humans.mjs anim`): use the next source
	_manifest = j
	for b in j.skeleton.bones:
		bone_names.append(b.name); parent.append(int(b.parent))
		rest.append(Vector3(b.rest[0], b.rest[1], b.rest[2])); joint.append(Vector3(b.pos[0], b.pos[1], b.pos[2]))
	for i in bone_names.size(): idx[bone_names[i]] = i
	clips = j.clips
	var bt: Dictionary = j.boneTex
	var raw := FileAccess.get_file_as_bytes(dir.path_join(bt.file))
	bones_w = int(bt.w)
	if raw.size() != int(bt.w) * int(bt.h) * 16:
		push_error("%s: animation texture is %d bytes, expected %d; rebuild the people" % [bt.file, raw.size(), int(bt.w) * int(bt.h) * 16])
		return false
	bone_data = raw.to_float32_array()
	bone_image = Image.create_from_data(int(bt.w), int(bt.h), false, Image.FORMAT_RGBAF, raw)
	bone_tex = ImageTexture.create_from_image(bone_image)
	if j.has("hand"):
		hand_bone = int(j.hand.bone)
		grip = _mat4(j.hand.grip); grip_melee = _mat4(j.hand.get("gripMelee", j.hand.grip))
	head_bone = int(j.get("head", {}).get("bone", idx.get("head", 5)))
	for v in j.variants:
		variants.append({"id": v.id, "kind": v.get("kind", "survivor"), "sex": v.get("sex", "m"), "tags": v.get("tags", []),
			"scale": float(v.get("height", 1.75)) / float(j.skeleton.get("height", 1.75)), "src": v, "lods": [], "material": null})
	ok = true
	return true


## a three.js Matrix4 (16 numbers, column major) as a Transform3D
static func _mat4(a: Array) -> Transform3D:
	return Transform3D(Basis(Vector3(a[0], a[1], a[2]), Vector3(a[4], a[5], a[6]), Vector3(a[8], a[9], a[10])), Vector3(a[12], a[13], a[14]))


func of_kind(kind: String) -> Array[int]:
	var out: Array[int] = []
	for i in variants.size():
		if variants[i].kind == kind: out.append(i)
	if out.is_empty():
		for i in variants.size(): out.append(i)
	return out


func clip(name: String, fallback := "") -> Dictionary:
	if clips.has(name): return clips[name]
	if fallback != "" and clips.has(fallback): return clips[fallback]
	var pre := name.substr(0, 2) + "idle"
	return clips.get(pre, clips.values()[0])


## meshes (one per level of detail) and material of a person, built on first use
func meshes(vi: int) -> Array:
	var v: Dictionary = variants[vi]
	if not (v.lods as Array).is_empty(): return v.lods
	var src: Dictionary = v.src
	var buf := FileAccess.get_file_as_bytes(root.path_join(src.bin))
	if buf.is_empty():
		push_error("%s: missing %s" % [root, src.bin]); return []
	var lods: Array[ArrayMesh] = []
	for l in src.lods: lods.append(_mesh(buf, l))
	v.lods = lods
	var m := ShaderMaterial.new(); m.shader = SKIN_SHADER
	m.set_shader_parameter("albedo_tex", _texture(src.map, true))
	if src.get("normal", "") != "": m.set_shader_parameter("normal_tex", _texture(src.normal, false))
	if src.get("arm", "") != "": m.set_shader_parameter("arm_tex", _texture(src.arm, false))
	m.set_shader_parameter("zombie", v.kind == "zombie")
	v.material = m
	for mesh in lods: mesh.surface_set_material(0, m)
	return lods


func material(vi: int) -> ShaderMaterial:
	meshes(vi)
	return variants[vi].material


func _texture(rel: String, _srgb: bool) -> Texture2D:
	var img := Image.new()
	var bytes := FileAccess.get_file_as_bytes(root.path_join(rel))
	var err := img.load_webp_from_buffer(bytes) if rel.ends_with(".webp") else img.load_png_from_buffer(bytes)
	if err != OK:
		push_error("%s: cannot read %s" % [root, rel]); return null
	img.generate_mipmaps()
	return ImageTexture.create_from_image(img)


## one level of detail from the web build's geometry block: float positions, int16 normals, float uvs,
## byte skin indices and weights, 16 or 32 bit indices
static func _mesh(buf: PackedByteArray, g: Dictionary) -> ArrayMesh:
	var nv := int(g.nv); var ni := int(g.ni)
	var pf := buf.slice(int(g.pos), int(g.pos) + nv * 12).to_float32_array()
	var uf := buf.slice(int(g.uv), int(g.uv) + nv * 8).to_float32_array()
	var pos := PackedVector3Array(); pos.resize(nv)
	var nrm := PackedVector3Array(); nrm.resize(nv)
	var uv := PackedVector2Array(); uv.resize(nv)
	var no := int(g.nrm)
	for i in nv:
		pos[i] = Vector3(pf[i * 3], pf[i * 3 + 1], pf[i * 3 + 2])
		nrm[i] = Vector3(buf.decode_s16(no + i * 6), buf.decode_s16(no + i * 6 + 2), buf.decode_s16(no + i * 6 + 4)) / 32767.0
		uv[i] = Vector2(uf[i * 2], uf[i * 2 + 1])
	var ix := PackedInt32Array(); ix.resize(ni)
	var io := int(g.idx); var wide := int(g.get("i32", 0)) == 1
	# Godot's front faces wind clockwise, three.js and glTF counter-clockwise: swap two corners of each triangle
	for t in range(0, ni, 3):
		for k in 3:
			var src_k: int = [0, 2, 1][k]
			ix[t + k] = buf.decode_u32(io + (t + src_k) * 4) if wide else buf.decode_u16(io + (t + src_k) * 2)
	var arr := []; arr.resize(Mesh.ARRAY_MAX)
	arr[Mesh.ARRAY_VERTEX] = pos; arr[Mesh.ARRAY_NORMAL] = nrm; arr[Mesh.ARRAY_TEX_UV] = uv; arr[Mesh.ARRAY_INDEX] = ix
	arr[Mesh.ARRAY_CUSTOM0] = buf.slice(int(g.si), int(g.si) + nv * 4)
	arr[Mesh.ARRAY_CUSTOM1] = buf.slice(int(g.sw), int(g.sw) + nv * 4)
	var fmt := (Mesh.ARRAY_CUSTOM_RGBA8_UNORM << Mesh.ARRAY_FORMAT_CUSTOM0_SHIFT) | (Mesh.ARRAY_CUSTOM_RGBA8_UNORM << Mesh.ARRAY_FORMAT_CUSTOM1_SHIFT)
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr, [], {}, fmt)
	# the vertices move on the GPU: give culling a box that holds any pose, including lying down
	m.custom_aabb = AABB(Vector3(-1.4, -0.3, -1.4), Vector3(2.8, 2.6, 2.8))
	return m


## a baked frame as local rotations per bone and the hips position (model space), recovered from the skin matrices
func pose(row: int) -> Dictionary:
	if _poses.has(row): return _poses[row]
	var n := bone_names.size(); var w := bones_w * 4
	var q: Array[Quaternion] = []; q.resize(n)
	var g: Array[Quaternion] = []; g.resize(n)
	var hips := Vector3.ZERO
	for b in n:
		var o := row * w + b * 12
		var d := bone_data
		var basis := Basis(Vector3(d[o], d[o + 4], d[o + 8]), Vector3(d[o + 1], d[o + 5], d[o + 9]), Vector3(d[o + 2], d[o + 6], d[o + 10]))
		g[b] = basis.orthonormalized().get_rotation_quaternion()
		q[b] = g[b] if parent[b] < 0 else g[parent[b]].inverse() * g[b]
		if b == 0:
			hips = basis * joint[0] + Vector3(d[o + 3], d[o + 7], d[o + 11])
	var p := {"q": q, "hips": hips}
	if _poses.size() > 4000: _poses.clear()
	_poses[row] = p
	return p
