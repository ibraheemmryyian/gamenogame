class_name HumanBody
extends Node3D
## One person's skinned body, animated like the web client's players and NPCs (client/src/render/actors.js):
## a locomotion clip below (idle, walk, run, sneak, crouch, sit, work, downed, death), an action clip above the waist
## (aiming a rifle or a pistol, reloading, a blow, using an item), legs turned towards where the person travels while
## the chest stays on the aim, aim pitch spread through the spine, the head following the look, recoil, flinches from
## hits and a tuck of the legs in the air. The pose is composed on the CPU and written to one row of a shared bone
## texture, which skin.gdshader reads; the held item rides the right hand through the grip baked with the clips.
##
## CharacterRig creates one of these when the people library exists and forwards update_pose() to it.

const ANIM := PlayerMath.ANIM
const UPPER := ["spine", "spine1", "chest", "neck", "head", "jaw", "clavicle", "arm", "fore", "hand", "finger", "thumb"]
const LOOK := {9: 0.0, 8: 0.0, 11: 0.0, 6: 0.4, 7: 0.5, 10: 0.6, 5: 0.75}
const ROWS := 128

# one texture row per person, shared by everyone drawn this way
static var _data := PackedFloat32Array()
static var _img: Image
static var _tex: ImageTexture
static var _free: Array[int] = []
static var _dirty := false
static var _hooked := false
static var _mats := {}

var H: Humans
var variant := 0
var row := -1
var seed_f := 0.0
var mesh_inst: MeshInstance3D
var item_mount: Node3D
var lod := -1

var _lo := {"n": "", "c": {}, "f": 0.0}
var _up := {"n": "", "c": {}, "f": 0.0}
var _q: Array[Quaternion] = []
var _g: Array[Quaternion] = []
var _p: PackedVector3Array = []
var _hips := Vector3.ZERO
var _has := false
var _is_up: Array[bool] = []
var _spine: Array[int] = []
var _up_w := 0.0
var _ready_k := 0.0
var _pitch_w := 0.0
var _look := 0.88
var _look_p := 0.0
var _kick := 0.0
var _hit_k := 0.0
var _hit_dir := Vector2.ZERO
var _again := false
var _last_anim := -1
var _air := 0.0
var _last_y := 0.0
var _vy := 0.0
var _hand_m := Transform3D.IDENTITY
var _melee_item := false


static func _ensure_texture(n_bones: int) -> void:
	if _img: return
	_data.resize(ROWS * n_bones * 12)
	_img = Image.create_from_data(n_bones * 3, ROWS, false, Image.FORMAT_RGBAF, _data.to_byte_array())
	_tex = ImageTexture.create_from_image(_img)
	for i in ROWS: _free.append(ROWS - 1 - i)
	if not _hooked:
		_hooked = true
		RenderingServer.frame_pre_draw.connect(_flush)


static func _flush() -> void:
	if not _dirty or not _img: return
	_dirty = false
	_img.set_data(_img.get_width(), ROWS, false, Image.FORMAT_RGBAF, _data.to_byte_array())
	_tex.update(_img)


func _init(lib: Humans, variant_index: int, person_seed: int) -> void:
	H = lib; variant = variant_index; name = "HumanBody"
	var n := H.bone_names.size()
	_ensure_texture(n)
	row = _free.pop_back() if not _free.is_empty() else ROWS - 1
	seed_f = float(hash(person_seed) & 1023) / 1023.0
	_q.resize(n); _g.resize(n); _p.resize(n); _is_up.resize(n)
	for i in n:
		var bn: String = H.bone_names[i]
		_is_up[i] = UPPER.any(func(k): return bn.begins_with(k))
	for k in ["spine", "spine1", "chest"]:
		if H.idx.has(k): _spine.append(H.idx[k])
	scale = Vector3.ONE * float(H.variants[variant].scale)
	mesh_inst = MeshInstance3D.new(); mesh_inst.name = "Mesh"; add_child(mesh_inst)
	mesh_inst.material_override = _material()
	mesh_inst.set_instance_shader_parameter("pose", Vector4(row, row, 0, row))
	mesh_inst.set_instance_shader_parameter("extra", Vector4(0, 0, seed_f, 0))
	item_mount = Node3D.new(); item_mount.name = "ItemMount"; add_child(item_mount)
	_set_lod(0)


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE and row >= 0:
		_free.append(row); row = -1


func _material() -> ShaderMaterial:
	if not _mats.has(variant):
		var m: ShaderMaterial = H.material(variant).duplicate()
		m.set_shader_parameter("bones", _tex); m.set_shader_parameter("crowd", false)
		_mats[variant] = m
	return _mats[variant]


func _set_lod(l: int) -> void:
	var lods: Array = H.meshes(variant)
	l = clampi(l, 0, lods.size() - 1)
	if l == lod: return
	lod = l; mesh_inst.mesh = lods[l]


func set_shadow_only(on: bool) -> void:
	mesh_inst.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_SHADOWS_ONLY if on else GeometryInstance3D.SHADOW_CASTING_SETTING_ON
	for mi in item_mount.find_children("*", "MeshInstance3D", true, false):
		(mi as MeshInstance3D).cast_shadow = mesh_inst.cast_shadow


func kick() -> void: _kick = 1.0
func swing_again() -> void: _again = true
func flinch(dir: Vector2, head_hit := false) -> void:
	_hit_k = minf(1.0, _hit_k * 0.5 + (1.0 if head_hit else 0.8)); _hit_dir = dir


## put an item model (HeldItems convention: grip at the origin, barrel or head along -z, up +y) in the right hand
func hold(item: Node3D, melee: bool) -> void:
	for c in item_mount.get_children(): item_mount.remove_child(c)
	_melee_item = melee
	if item:
		if item.get_parent(): item.get_parent().remove_child(item)
		item_mount.add_child(item); item.transform = Transform3D.IDENTITY
		for mi in item.find_children("*", "MeshInstance3D", true, false):
			(mi as MeshInstance3D).cast_shadow = mesh_inst.cast_shadow


## st: {speed, yaw, pitch, anim, held, crouch, aim}; twist and back come from the rig, which already worked them out
func update(dt: float, st: Dictionary, twist: float, back: bool) -> void:
	dt = minf(dt, 0.1)
	var gy := global_position.y
	if dt > 0.0:
		_vy = lerpf(_vy, (gy - _last_y) / dt, minf(1.0, dt * 12.0))
	_last_y = gy
	var anim: int = st.get("anim", ANIM.IDLE)
	var vsp: float = st.get("speed", 0.0)
	_air = lerpf(_air, 1.0 if absf(_vy) > 1.6 and anim != ANIM.DEAD else 0.0, minf(1.0, dt * 8.0))
	_tracks(dt, st, anim, vsp, back)
	_compose(dt, st, anim, twist)
	var cam := get_viewport().get_camera_3d() if is_inside_tree() else null
	if cam:
		var d := cam.global_position.distance_to(global_position)
		_set_lod(0 if d < 14.0 else (1 if d < 40.0 else 2))
	item_mount.transform = _hand_m * (H.grip_melee if _melee_item else H.grip) * Transform3D(Basis(Vector3.UP, PI), Vector3.ZERO)


func _tracks(dt: float, st: Dictionary, a: int, s: float, back: bool) -> void:
	var item := PlayerData.item(str(st.get("held", "")))
	var crouch: bool = st.get("crouch", false) or a == ANIM.SNEAK
	var lo := ""
	if a == ANIM.DEAD: lo = "s_die"
	elif a == ANIM.DOWN: lo = "s_downed"
	elif a == ANIM.SIT: lo = "s_sit"
	elif a == ANIM.WORK and s < 0.3: lo = "s_work"
	elif s > 0.25: lo = "s_sneak" if crouch else ("s_run" if s > (2.3 if _lo.n == "s_run" else 2.6) else "s_walk")
	else: lo = "s_crouch_idle" if crouch else "s_idle"
	var gun := str(item.get("kind", "")) == "weapon"
	var aim := a == ANIM.AIM or a == ANIM.FIRE or bool(st.get("aim", false))
	var up := ""; var ready := 0.0
	if a != ANIM.DEAD and a != ANIM.DOWN:
		if a == ANIM.MELEE: up = "s_melee"
		elif a == ANIM.RELOAD: up = "s_reload"
		elif a == ANIM.USE: up = "s_use"
		elif gun and (aim or (int(item.get("hands", 1)) == 2 and a != ANIM.SIT and a != ANIM.WORK)):
			up = "s_aim_pistol" if int(item.get("hands", 1)) == 1 else "s_aim_idle"; ready = 0.0 if aim else 1.0
	_run(_lo, lo, dt, s, back, true)
	if up != "":
		if a == ANIM.MELEE and (_last_anim != a or _again):
			_up.f = 0.0; _again = false
		_run(_up, up, dt, s, back, false)
	else:
		_up.n = ""
	_last_anim = a
	_up_w = lerpf(_up_w, 1.0 if up != "" else 0.0, minf(1.0, dt * 9.0))
	_ready_k = lerpf(_ready_k, ready, minf(1.0, dt * 9.0))
	var full := a == ANIM.DEAD or a == ANIM.DOWN
	_pitch_w = lerpf(_pitch_w, 0.0 if full else (1.0 if aim else 0.35), minf(1.0, dt * 9.0))
	_look = lerpf(_look, float(LOOK.get(a, 0.88)), minf(1.0, dt * 9.0))
	_look_p = lerpf(_look_p, clampf(float(st.get("pitch", 0.0)), -1.0, 1.0) * (1.0 if aim else 0.7), minf(1.0, dt * 12.0))
	_kick = maxf(0.0, _kick - dt * 7.0)
	_hit_k = maxf(0.0, _hit_k - dt * 4.5)


func _run(t: Dictionary, name_: String, dt: float, vsp: float, back: bool, dist: bool) -> void:
	var c := H.clip(name_)
	if t.n != name_:
		var old: Dictionary = t.c
		if not (old.get("loop", false) and c.get("loop", false) and float(old.get("speed", 0)) > 0.0 and float(c.get("speed", 0)) > 0.0):
			t.f = 0.0
		else:
			t.f = float(t.f) / float(old.frames) * float(c.frames)
		t.n = name_; t.c = c
	var r := float(c.fps)
	if dist and float(c.speed) > 0.05:
		r = float(c.fps) * vsp * (-1.0 if back else 1.0) / (float(c.speed) * float(H.variants[variant].scale))
	t.f = float(t.f) + r * dt
	var frames := float(c.frames)
	t.f = fposmod(float(t.f), frames) if c.loop else minf(float(t.f), frames - 1.001)


func _sample(t: Dictionary) -> Array:
	var c: Dictionary = t.c; var frames := int(c.frames)
	var f := int(floor(float(t.f))); var g := (f + 1) % frames if c.loop else mini(frames - 1, f + 1)
	return [H.pose(int(c.row) + f), H.pose(int(c.row) + g), float(t.f) - f]


func _compose(dt: float, st: Dictionary, anim: int, twist: float) -> void:
	var n := H.bone_names.size()
	var first := not _has; _has = true
	var A := _sample(_lo); var a: Dictionary = A[0]; var b: Dictionary = A[1]; var k: float = A[2]
	var U := _sample(_up) if _up_w > 0.01 and _up.n != "" else []
	var sm := 1.0 if first else 1.0 - exp(-dt * 16.0)
	var hip_t: Vector3 = (a.hips as Vector3).lerp(b.hips, k)
	_hips = hip_t if first else _hips.lerp(hip_t, sm)
	var yaw: float = st.get("yaw", 0.0)
	var fwd := PlayerMath.forward(yaw)
	var along := _hit_dir.dot(fwd) * _hit_k
	var side := _hit_dir.dot(Vector2(fwd.y, -fwd.x)) * _hit_k
	var tw_r := Quaternion(Vector3.UP, twist)
	var tw_s := Quaternion(Vector3.UP, (-twist + side * 0.35) / maxf(1.0, _spine.size()))
	var pitch := clampf(float(st.get("pitch", 0.0)), -1.25, 1.25) * _pitch_w - _ready_k * 0.42 * _up_w - along * 0.32
	var ax := Quaternion(Vector3.RIGHT, -(pitch + _kick * 0.05) / maxf(1.0, _spine.size()))
	var look_q := Quaternion.from_euler(Vector3(-_look_p, 0, 0))
	var head := H.head_bone; var neck: int = H.idx.get("neck", -1)
	for i in n:
		var q1: Quaternion = (a.q[i] as Quaternion).slerp(b.q[i], k)
		if not U.is_empty() and _is_up[i]:
			var uq: Quaternion = (U[0].q[i] as Quaternion).slerp(U[1].q[i], U[2])
			q1 = q1.slerp(uq, _up_w)
		if first: _q[i] = q1
		else: _q[i] = _q[i].slerp(q1, minf(1.0, sm * 2.0) if _is_up[i] and anim == ANIM.MELEE else sm)
	# in the air: knees up a little
	if _air > 0.02:
		for s in ["L", "R"]:
			var th: int = H.idx.get("thigh" + s, -1); var sh: int = H.idx.get("shin" + s, -1)
			if th >= 0: _q[th] = _q[th] * Quaternion(Vector3.RIGHT, -0.55 * _air)
			if sh >= 0: _q[sh] = _q[sh] * Quaternion(Vector3.RIGHT, 0.9 * _air)
	for i in n:
		var p := H.parent[i]
		if p < 0:
			_g[i] = tw_r * _q[i]; _p[i] = _hips
		else:
			var g := _g[p]
			if _spine.has(i): g = ax * tw_s * g
			_p[i] = _g[p] * H.rest[i] + _p[p]
			g = g * _q[i]
			if _look > 0.01 and (i == head or i == neck):
				g = g.slerp(look_q, _look if i == head else _look * 0.5)
			_g[i] = g
	# skin matrices into this person's texture row
	var w := n * 12; var off := row * w
	for i in n:
		var bs := Basis(_g[i]); var j := H.joint[i]; var at := off + i * 12
		for r in 3:
			var A0 := bs.x[r]; var B0 := bs.y[r]; var C0 := bs.z[r]
			_data[at + r * 4] = A0; _data[at + r * 4 + 1] = B0; _data[at + r * 4 + 2] = C0
			_data[at + r * 4 + 3] = _p[i][r] - (A0 * j.x + B0 * j.y + C0 * j.z)
	_dirty = true
	var hb := H.hand_bone
	_hand_m = Transform3D(Basis(_g[hb]), _p[hb]) * Transform3D(Basis(), -H.joint[hb])


## world position of the head's eye point, for name tags and checks
func head_world() -> Vector3:
	var hb := H.head_bone
	return global_transform * (_p[hb] + Basis(_g[hb]) * Vector3(0, 0.09, 0.1))
