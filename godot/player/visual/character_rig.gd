class_name CharacterRig
extends Node3D
## A person: a procedural stand-in body with the web client's animation rules, for the local player and for
## everyone in the actor snapshots. Legs walk, run and sneak in step with the ground speed and run backwards when
## the person backs off; when they strafe the legs turn towards where they travel (up to 70 degrees) while the
## chest stays on the aim. Aim pitch bends the spine, guns come up to the eye, blows wind up and strike through,
## reloads, eating, hammering, flinching from hits, going down and dying.
##
## The web client plays motion-capture clips on a MakeHuman body. Those assets are not in this repository, so
## this rig is built from capsules and posed in code; it keeps the same inputs (update_pose) so a skinned model with
## an AnimationTree can replace it later without touching the controller.

const ANIM := PlayerMath.ANIM
const THIGH := 0.45
const SHIN := 0.45
const FOOT_H := 0.06
const UPPER := 0.3
const FORE := 0.28
const SHOULDER_X := 0.19
const LOOK := {9: 0.0, 8: 0.0, 11: 0.0, 6: 0.4, 7: 0.5, 10: 0.6, 5: 0.75}

## public state, read by tests and by the controller
var twist := 0.0
var back := false
var phase := 0.0
var upper_pose := ""

var body: Node3D
var hips: Node3D
var spine: Node3D
var chest: Node3D
var head: Node3D
var legs := {}   # side -> {thigh, shin, foot}
var arms := {}   # side -> {upper, fore, hand}
var mount: Node3D
var _item: Node3D
var _item_id := "~"
var _shadow_only := false
## the skinned body (characters/human_body.gd) when the people library exists; the capsules stay hidden then
var skinned: HumanBody

var _pitch_w := 0.0
var _look := 0.88
var _look_p := 0.0
var _ready := 0.0
var _up_w := 0.0
var _kick := 0.0
var _hit_k := 0.0
var _hit_dir := Vector2.ZERO
var _swing_t := 9.0
var _swing_dur := 0.6
var _last_anim := -1
var _dead_k := 0.0
var _down_k := 0.0
var _crouch_k := 0.0
var _vsp := 0.0
var _t := 0.0
var _reload_k := 0.0
var _use_t := 0.0


func _init(seed := 0) -> void:
	var rng := RandomNumberGenerator.new(); rng.seed = seed
	var jackets := [Color(0.22, 0.25, 0.2), Color(0.3, 0.22, 0.16), Color(0.18, 0.2, 0.26), Color(0.35, 0.33, 0.3), Color(0.26, 0.12, 0.1)]
	var trousers := [Color(0.16, 0.17, 0.2), Color(0.25, 0.22, 0.16), Color(0.12, 0.12, 0.12), Color(0.28, 0.3, 0.24)]
	var skins := [Color(0.62, 0.45, 0.36), Color(0.45, 0.31, 0.22), Color(0.78, 0.6, 0.5), Color(0.3, 0.2, 0.14)]
	var jacket: Color = jackets[rng.randi() % jackets.size()]
	var trouser: Color = trousers[rng.randi() % trousers.size()]
	var skin: Color = skins[rng.randi() % skins.size()]
	var boot := Color(0.1, 0.09, 0.08)
	body = _node(self, "Body")
	hips = _node(body, "Hips", Vector3(0, 0.95, 0))
	_capsule(hips, 0.15, 0.3, Vector3(0, 0.02, 0), trouser, Vector3(0, 0, PI / 2))
	for side in [-1, 1]:
		var thigh := _node(hips, "Thigh%d" % side, Vector3(0.1 * side, 0, 0))
		_capsule(thigh, 0.075, THIGH + 0.1, Vector3(0, -THIGH * 0.5, 0), trouser)
		var shin := _node(thigh, "Shin%d" % side, Vector3(0, -THIGH, 0))
		_capsule(shin, 0.06, SHIN + 0.08, Vector3(0, -SHIN * 0.5, 0), trouser)
		var foot := _node(shin, "Foot%d" % side, Vector3(0, -SHIN, 0))
		_box(foot, Vector3(0.1, FOOT_H, 0.25), Vector3(0, -FOOT_H * 0.5 + 0.01, -0.06), boot)
		legs[side] = {"thigh": thigh, "shin": shin, "foot": foot}
	spine = _node(hips, "Spine", Vector3(0, 0.08, 0))
	_capsule(spine, 0.16, 0.5, Vector3(0, 0.2, 0), jacket)
	chest = _node(spine, "Chest", Vector3(0, 0.39, 0))
	_capsule(chest, 0.2, 0.46, Vector3(0, -0.04, 0.0), jacket, Vector3(0, 0, PI / 2))
	head = _node(chest, "Head", Vector3(0, 0.13, 0))
	_capsule(head, 0.045, 0.12, Vector3(0, 0.03, 0), skin)
	var skull := _sphere(head, 0.11, Vector3(0, 0.17, -0.01), skin)
	skull.scale = Vector3(0.9, 1.08, 1.0)
	_box(head, Vector3(0.2, 0.06, 0.2), Vector3(0, 0.26, 0.01), jacket.darkened(0.3)) # cap
	for side in [-1, 1]:
		var up := _node(chest, "Upper%d" % side, Vector3(SHOULDER_X * side, 0, 0))
		_capsule(up, 0.055, UPPER + 0.08, Vector3(0, -UPPER * 0.5, 0), jacket)
		var fo := _node(chest, "Fore%d" % side)
		_capsule(fo, 0.045, FORE + 0.06, Vector3(0, -FORE * 0.5, 0), jacket)
		var ha := _node(chest, "Hand%d" % side)
		_box(ha, Vector3(0.07, 0.09, 0.05), Vector3(0, -0.03, 0), skin)
		arms[side] = {"upper": up, "fore": fo, "hand": ha}
	mount = _node(chest, "ItemMount")
	var lib := Humans.shared()
	if lib:
		var pool := lib.of_kind("survivor")
		skinned = HumanBody.new(lib, pool[absi(hash(seed)) % pool.size()], seed)
		skinned.rotation.y = PI # the skeleton faces +z, this rig faces -z
		add_child(skinned)
		body.visible = false


func _node(parent: Node3D, n: String, at := Vector3.ZERO) -> Node3D:
	var x := Node3D.new(); x.name = n; x.position = at; parent.add_child(x); return x


func _mat(c: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new(); m.albedo_color = c; m.roughness = 0.9; return m


func _capsule(parent: Node3D, r: float, h: float, at: Vector3, c: Color, rot := Vector3.ZERO) -> MeshInstance3D:
	var mi := MeshInstance3D.new(); var m := CapsuleMesh.new()
	m.radius = r; m.height = maxf(h, 2.0 * r + 0.01); m.radial_segments = 10; m.rings = 3; m.material = _mat(c)
	mi.mesh = m; mi.position = at; mi.rotation = rot; parent.add_child(mi); return mi


func _sphere(parent: Node3D, r: float, at: Vector3, c: Color) -> MeshInstance3D:
	var mi := MeshInstance3D.new(); var m := SphereMesh.new()
	m.radius = r; m.height = 2.0 * r; m.radial_segments = 12; m.rings = 6; m.material = _mat(c)
	mi.mesh = m; mi.position = at; parent.add_child(mi); return mi


func _box(parent: Node3D, size: Vector3, at: Vector3, c: Color) -> MeshInstance3D:
	var mi := MeshInstance3D.new(); var b := BoxMesh.new(); b.size = size; b.material = _mat(c)
	mi.mesh = b; mi.position = at; parent.add_child(mi); return mi


## First person: the camera is in the head, so the body only casts its shadow.
func set_shadow_only(on: bool) -> void:
	if on == _shadow_only: return
	_shadow_only = on
	if skinned: skinned.set_shadow_only(on)
	for mi in find_children("*", "MeshInstance3D", true, false):
		(mi as MeshInstance3D).cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_SHADOWS_ONLY if on else GeometryInstance3D.SHADOW_CASTING_SETTING_ON


func hand_item() -> Node3D:
	return _item


## world position where this person's shots leave the gun
func muzzle_world() -> Vector3:
	if _item:
		return _item.global_transform * HeldItems.muzzle(PlayerData.item(_item_id))
	return global_transform * Vector3(0, 1.35, -0.4)


## a shot: the gun and the shoulders jump
func kick() -> void:
	_kick = 1.0
	if skinned: skinned.kick()


## another blow while still in the melee state: start the swing again
func swing_again(dur := 0.6) -> void:
	_swing_t = 0.0; _swing_dur = clampf(dur, 0.35, 0.8)
	if skinned: skinned.swing_again()


## blood on this person: they recoil from the blow (dir = the way it travelled, in world x, z)
func flinch(dir: Vector2, head_hit := false) -> void:
	_hit_k = minf(1.0, _hit_k * 0.5 + (1.0 if head_hit else 0.8)); _hit_dir = dir
	if skinned: skinned.flinch(dir, head_hit)


## st: {speed, yaw, move_yaw?, pitch, anim, held (item id), crouch, aim}
func update_pose(dt: float, st: Dictionary) -> void:
	dt = minf(dt, 0.1); _t += dt
	var yaw: float = st.get("yaw", 0.0)
	var anim: int = st.get("anim", ANIM.IDLE)
	var held: String = st.get("held", "")
	var pitch: float = clampf(float(st.get("pitch", 0.0)), -1.25, 1.25)
	var d := PlayerData.item(held)
	var crouch: bool = st.get("crouch", false) or anim == ANIM.SNEAK
	_vsp = lerpf(_vsp, float(st.get("speed", 0.0)), minf(1.0, dt * 10.0))
	rotation.y = PlayerMath.node_yaw(yaw)
	if held != _item_id: _set_item(held)

	# --- legs: twist towards travel, backwards when backing off
	var free := anim != ANIM.DEAD and anim != ANIM.DOWN and anim != ANIM.SIT and anim != ANIM.WORK
	var tw := 0.0
	if free and _vsp > 0.3 and st.has("move_yaw"):
		var rel := PlayerMath.wrap_angle(float(st.move_yaw) - yaw)
		back = cos(rel) < -0.3
		tw = clampf(PlayerMath.wrap_angle(rel + (PI if back else 0.0)), -1.22, 1.22)
	elif _vsp <= 0.3:
		back = false
	twist = lerpf(twist, tw, PlayerMath.damp(9.0, dt))
	hips.rotation.y = twist
	spine.rotation.y = -twist

	var run := _vsp > 2.6 and not crouch
	var stride := 0.75 if crouch else (1.35 if run else 0.82)
	if _vsp > 0.05: phase += _vsp * dt * PI / stride * (-1.0 if back else 1.0)
	var gait := clampf(_vsp / 1.2, 0.0, 1.0)
	_crouch_k = lerpf(_crouch_k, 1.0 if crouch else 0.0, PlayerMath.damp(10.0, dt))
	var amp := lerpf(0.42, 0.7, clampf((_vsp - 3.0) / 2.6, 0.0, 1.0)) * gait
	var knee_amp := lerpf(0.8, 1.35, clampf((_vsp - 3.0) / 2.6, 0.0, 1.0)) * gait
	var base_thigh := 0.95 * _crouch_k
	var base_knee := -1.75 * _crouch_k
	var drop := 0.0
	for side in [-1, 1]:
		var ph := phase + (0.0 if side == 1 else PI)
		var th := base_thigh + amp * sin(ph) * (0.7 if crouch else 1.0)
		var kn := base_knee - knee_amp * maxf(0.0, sin(ph + 1.2)) * (0.7 if crouch else 1.0)
		legs[side].thigh.rotation.x = th
		legs[side].shin.rotation.x = kn
		legs[side].foot.rotation.x = -(th + kn) * 0.6
		drop = maxf(drop, THIGH * cos(th) + SHIN * cos(th + kn))
	var bob := absf(cos(phase)) * 0.035 * gait
	var lean := (0.22 if run else 0.06 * gait) + 0.25 * _crouch_k
	var hip_y := drop + FOOT_H + bob

	# --- going down and dying
	_dead_k = lerpf(_dead_k, 1.0 if anim == ANIM.DEAD else 0.0, PlayerMath.damp(5.0, dt))
	_down_k = lerpf(_down_k, 1.0 if anim == ANIM.DOWN or anim == ANIM.SIT else 0.0, PlayerMath.damp(6.0, dt))
	hip_y = lerpf(hip_y, 0.32, _down_k)
	hip_y = lerpf(hip_y, 0.12, _dead_k)
	hips.position.y = hip_y
	_hit_k = maxf(0.0, _hit_k - dt * 4.5)
	var fwd := PlayerMath.forward(yaw)
	var along := _hit_dir.dot(fwd) * _hit_k
	var sideways := _hit_dir.dot(Vector2(fwd.y, -fwd.x)) * _hit_k
	body.rotation.x = -1.45 * _dead_k
	body.position.z = 0.7 * _dead_k
	spine.rotation.x = -lean - along * 0.32
	spine.rotation.z = sideways * 0.35

	# --- upper body: aim pitch in the chest, the head follows the look
	var gun := str(d.get("kind", "")) == "weapon"
	var aiming := anim == ANIM.AIM or anim == ANIM.FIRE or bool(st.get("aim", false))
	var full := anim == ANIM.DEAD or anim == ANIM.DOWN
	_pitch_w = lerpf(_pitch_w, 0.0 if full else (1.0 if aiming else 0.35), minf(1.0, dt * 9.0))
	_look = lerpf(_look, float(LOOK.get(anim, 0.88)), minf(1.0, dt * 9.0))
	_look_p = lerpf(_look_p, pitch * (1.0 if aiming else 0.7), minf(1.0, dt * 12.0))
	_kick = maxf(0.0, _kick - dt * 7.0)
	chest.rotation.x = pitch * _pitch_w + lean * 0.6 + _kick * 0.05
	head.rotation.x = (_look_p - pitch * _pitch_w) * _look - lean * 0.4

	if anim == ANIM.MELEE and (_last_anim != ANIM.MELEE):
		swing_again(minf(0.7, float(d.get("rate", 0.6))))
	if anim == ANIM.WORK and fmod(_t, 0.5) < dt:
		swing_again(0.45)
	_swing_t += dt
	_last_anim = anim
	_reload_k = lerpf(_reload_k, 1.0 if anim == ANIM.RELOAD else 0.0, PlayerMath.damp(10.0, dt))
	_use_t = _use_t + dt if anim == ANIM.USE else 0.0
	var ready := 0.0 if aiming else 1.0
	_ready = lerpf(_ready, ready, minf(1.0, dt * 9.0))
	_arms_pose(d, gun, aiming, anim, crouch)
	if skinned:
		skinned.update(dt, st, twist, back)


## where the hands go, in chest space; arms reach them with a two-bone solve
func _arms_pose(d: Dictionary, gun: bool, aiming: bool, anim: int, _crouch: bool) -> void:
	var kind := HeldItems.pose_kind(d)
	var swing_s := phase
	var gait := clampf(_vsp / 1.2, 0.0, 1.0)
	var r_t := Vector3(0.22, -0.56, 0.1 * sin(swing_s) * gait)
	var l_t := Vector3(-0.22, -0.56, -0.1 * sin(swing_s) * gait)
	var item_basis := Basis()
	var item_at := r_t
	var both := false
	upper_pose = kind
	var st := _swing_t / _swing_dur
	var swinging := st < 1.0 and (anim == ANIM.MELEE or anim == ANIM.WORK or anim == ANIM.USE)
	if anim == ANIM.DEAD or anim == ANIM.DOWN:
		r_t = Vector3(0.3, -0.4, -0.15); l_t = Vector3(-0.3, -0.4, -0.15)
		item_at = r_t; item_basis = Basis(Vector3.RIGHT, -PI / 2)
	elif gun and kind == "long":
		# rifle at the eye when aiming, down at the ready otherwise
		var down := 0.55 * _ready
		item_basis = Basis(Vector3.RIGHT, -down)
		item_at = Vector3(0.12 + 0.06 * _ready, 0.1 - 0.14 * _ready, -0.2 + 0.06 * _ready) + Vector3(0, 0, 0.06 * _kick)
		if _reload_k > 0.01:
			item_basis = item_basis.slerp(Basis(Vector3.FORWARD, 0.6) * Basis(Vector3.RIGHT, -0.5), _reload_k)
			item_at = item_at.lerp(Vector3(0.05, -0.12, -0.28), _reload_k)
		r_t = item_at + item_basis * Vector3(0, -0.04, 0.02)
		l_t = item_at + item_basis * Vector3(-0.02, -0.03, -0.32)
		if _reload_k > 0.5: l_t = item_at + item_basis * Vector3(0, -0.12, -0.12) + Vector3(0, -0.04 * sin(_t * 9.0), 0)
		both = true
	elif gun and kind == "short":
		if aiming or anim == ANIM.FIRE:
			item_basis = Basis(Vector3.RIGHT, 0.03)
			item_at = Vector3(0.04, 0.08, -0.48) + Vector3(0, 0.02, 0.04) * _kick
			r_t = item_at + Vector3(0, -0.05, 0.02); l_t = item_at + Vector3(-0.04, -0.07, 0.03); both = true
		else:
			item_basis = Basis(Vector3.RIGHT, -0.9)
			item_at = Vector3(0.2, -0.42, -0.2); r_t = item_at
		if _reload_k > 0.01:
			item_at = item_at.lerp(Vector3(0.08, -0.15, -0.32), _reload_k)
			item_basis = item_basis.slerp(Basis(Vector3.FORWARD, 0.7), _reload_k)
			r_t = item_at; l_t = item_at + Vector3(-0.05, -0.1, 0.0); both = true
	elif kind == "melee" or kind == "stab" or kind == "fist":
		var rest_p: Vector3 = {"melee": Vector3(0.24, -0.38, -0.2), "stab": Vector3(0.22, -0.36, -0.25), "fist": Vector3(0.18, -0.2, -0.25)}[kind]
		var rest_r: Vector3 = {"melee": Vector3(-0.7, 0, 0), "stab": Vector3(-1.2, 0, 0), "fist": Vector3.ZERO}[kind]
		var wind_p: Vector3 = {"melee": Vector3(0.32, 0.22, 0.12), "stab": Vector3(0.25, -0.15, 0.08), "fist": Vector3(0.2, -0.12, -0.05)}[kind]
		var wind_r: Vector3 = {"melee": Vector3(0.9, 0.3, -0.4), "stab": Vector3(-1.4, 0, 0), "fist": Vector3.ZERO}[kind]
		var end_p: Vector3 = {"melee": Vector3(-0.18, -0.3, -0.45), "stab": Vector3(0.05, 0.0, -0.55), "fist": Vector3(0.06, 0.02, -0.55)}[kind]
		var end_r: Vector3 = {"melee": Vector3(-1.9, -0.5, 0.6), "stab": Vector3(-1.5, 0, 0), "fist": Vector3.ZERO}[kind]
		var p: Vector3 = rest_p; var r: Vector3 = rest_r
		if swinging:
			if st < 0.16:
				var f := 1.0 - pow(1.0 - st / 0.16, 2); p = rest_p.lerp(wind_p, f); r = rest_r.lerp(wind_r, f)
			elif st < 0.34:
				var f := pow((st - 0.16) / 0.18, 2); p = wind_p.lerp(end_p, f); r = wind_r.lerp(end_r, f)
			else:
				var f := smoothstep(0.0, 1.0, (st - 0.34) / 0.66); p = end_p.lerp(rest_p, f); r = end_r.lerp(rest_r, f)
		# the poses above stand the handle up; the models run it forward, so tip them up by a quarter turn
		item_at = p; item_basis = Basis.from_euler(r) * Basis(Vector3.RIGHT, PI / 2); r_t = p
		if kind == "fist": l_t = Vector3(-0.17, -0.18, -0.24)
		elif float(d.get("hands", 1)) >= 2 or str(d.get("id", "")) in ["axe", "sledge", "bat"]:
			l_t = p + item_basis * Vector3(0, 0, -0.12); both = true
	else:
		item_at = Vector3(0.2, -0.32, -0.22); item_basis = Basis(Vector3.RIGHT, -0.3); r_t = item_at
	if anim == ANIM.USE:
		var u := sqrt(clampf(sin(PI * clampf(_use_t / 1.2, 0.0, 1.0)), 0.0, 1.0))
		item_at = item_at.lerp(Vector3(0.04, 0.16, -0.12), u); r_t = item_at
	_reach(-1, l_t if (both or kind == "fist") else l_t)
	_reach(1, r_t)
	mount.position = item_at
	mount.basis = item_basis


## two-bone solve for one arm: shoulder -> elbow -> hand, elbow down and out
func _reach(side: int, target: Vector3) -> void:
	var a: Dictionary = arms[side]
	var s := Vector3(SHOULDER_X * side, 0, 0)
	var to := target - s
	var dist := clampf(to.length(), 0.08, UPPER + FORE - 0.002)
	var dir := to.normalized() if to.length() > 1e-5 else Vector3.DOWN
	var pole := (Vector3(0.6 * side, -1.0, 0.5)).normalized()
	pole = (pole - dir * pole.dot(dir)).normalized()
	if pole.length_squared() < 1e-6: pole = Vector3.BACK
	var c := clampf((UPPER * UPPER + dist * dist - FORE * FORE) / (2.0 * UPPER * dist), -1.0, 1.0)
	var ang := acos(c)
	var elbow := s + dir * cos(ang) * UPPER + pole * sin(ang) * UPPER
	var hand := s + dir * dist
	_aim_bone(a.upper, s, elbow, pole)
	_aim_bone(a.fore, elbow, hand, pole)
	a.hand.position = hand
	a.hand.basis = mount.basis if side == 1 else Basis.looking_at((hand - elbow).normalized(), Vector3.UP)


static func _aim_bone(n: Node3D, from: Vector3, to: Vector3, pole: Vector3) -> void:
	var dir := (to - from)
	if dir.length_squared() < 1e-8: return
	dir = dir.normalized()
	var y := -dir
	var zz := pole - y * pole.dot(y)
	if zz.length_squared() < 1e-6: zz = Vector3.BACK - y * y.z
	zz = zz.normalized()
	var xx := y.cross(zz)
	n.position = from
	n.basis = Basis(xx, y, zz).orthonormalized()


func _set_item(id: String) -> void:
	if _item:
		_item.queue_free(); _item = null
	_item_id = id
	_item = HeldItems.make(id)
	if _item and skinned:
		var k := HeldItems.pose_kind(PlayerData.item(id))
		skinned.hold(_item, k == "melee" or k == "stab")
	elif _item:
		mount.add_child(_item)
		if _shadow_only:
			for mi in _item.find_children("*", "MeshInstance3D", true, false):
				(mi as MeshInstance3D).cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_SHADOWS_ONLY
