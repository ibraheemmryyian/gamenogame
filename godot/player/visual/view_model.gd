class_name ViewModel
extends Node3D
## First person: forearms, hands and the held item drawn from the camera, a port of client/src/render/viewmodel.js.
## All motion is procedural, with the web client's key poses and springs: bob with the footsteps, sway behind the
## mouse, recoil, reload, swings, throws, eating, raising a new item, lowering it at a wall, a jolt on a hit.
## Drawn at half size and half the distance, so a wall in front of the lens never cuts through it.
## Add it as a child of the Camera3D.

const SCALE := 0.5
## key poses, camera space in metres: p position of the grip, r rotation (x up, y left, z roll)
const POSE := {
	"long": {"hip": [Vector3(0.16, -0.19, -0.32), Vector3(0, 0.04, 0)], "run": [Vector3(0.1, -0.27, -0.27), Vector3(-0.5, 0.75, 0.35)]},
	"short": {"hip": [Vector3(0.15, -0.17, -0.33), Vector3(0.02, 0.05, 0)], "run": [Vector3(0.12, -0.26, -0.25), Vector3(-0.75, 0.25, 0.2)]},
	"melee": {"hip": [Vector3(0.2, -0.27, -0.36), Vector3(1.05, 0.25, -0.3)], "run": [Vector3(0.18, -0.3, -0.3), Vector3(0.7, 0.35, -0.6)], "wind": [Vector3(0.32, -0.1, -0.24), Vector3(1.75, 0.7, -1.1)], "end": [Vector3(-0.2, -0.33, -0.44), Vector3(0.15, -0.75, 0.7)]},
	"stab": {"hip": [Vector3(0.17, -0.24, -0.33), Vector3(0.25, 0.2, -0.2)], "run": [Vector3(0.15, -0.28, -0.28), Vector3(0.05, 0.35, -0.3)], "wind": [Vector3(0.22, -0.2, -0.18), Vector3(0.45, 0.35, -0.4)], "end": [Vector3(0.03, -0.15, -0.62), Vector3(-0.05, -0.05, 0.1)]},
	"fist": {"hip": [Vector3(0.15, -0.2, -0.3), Vector3(0.3, 0, 0)], "run": [Vector3(0.16, -0.25, -0.24), Vector3(0.1, 0.2, 0)], "wind": [Vector3(0.18, -0.18, -0.2), Vector3(0.35, 0.15, 0)], "end": [Vector3(0.05, -0.12, -0.6), Vector3(0.15, -0.1, 0)]},
	"hold": {"hip": [Vector3(0.14, -0.2, -0.3), Vector3(0.15, 0.25, 0)], "run": [Vector3(0.13, -0.26, -0.24), Vector3(-0.2, 0.45, 0.2)], "wind": [Vector3(0.24, -0.08, -0.18), Vector3(1.2, 0.5, -0.3)], "end": [Vector3(0.08, -0.12, -0.62), Vector3(-0.2, 0.1, 0)]},
}

var pivot: Node3D
var item: Node3D
var item_id := "~"
var kind := "fist"
var def: Dictionary = {}
var top := 0.05
var tip := 0.3
var arm_r: Dictionary
var arm_l: Dictionary
var sway := Vector2.ZERO
var _last_yaw := INF
var _last_pitch := 0.0
var kick := 0.0
var kick_v := 0.0
var jolt := 0.0
var jolt_v := 0.0
var equip_t := 1.0
var block_s := 0.0
var run_s := 0.0
var aim_s := 0.0
var _last_shot := -9.0
var _fist_l := Vector3.ZERO


func _ready() -> void:
	scale = Vector3.ONE * SCALE
	pivot = Node3D.new(); pivot.name = "Grip"; add_child(pivot)
	var sleeve := StandardMaterial3D.new(); sleeve.albedo_color = Color(0.2, 0.21, 0.18); sleeve.roughness = 0.95
	var skin := StandardMaterial3D.new(); skin.albedo_color = Color(0.61, 0.46, 0.38); skin.roughness = 0.7
	arm_r = _arm(sleeve, skin); arm_l = _arm(sleeve, skin)


func _arm(sleeve: Material, skin: Material) -> Dictionary:
	var g := Node3D.new(); add_child(g)
	var a := MeshInstance3D.new(); var cm := CylinderMesh.new()
	cm.top_radius = 0.036; cm.bottom_radius = 0.046; cm.height = 1.0; cm.radial_segments = 10; cm.material = sleeve
	a.mesh = cm; a.position = Vector3(0, 0.5, 0); g.add_child(a)
	var h := MeshInstance3D.new(); var bm := BoxMesh.new(); bm.size = Vector3(0.075, 0.095, 0.05); bm.material = skin
	h.mesh = bm; g.add_child(h)
	for m in [a, h]: (m as MeshInstance3D).cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	return {"g": g, "a": a, "h": h}


func _set_item(id: String) -> void:
	if item:
		item.queue_free(); item = null
	item_id = id; def = PlayerData.item(id); kind = HeldItems.pose_kind(def); equip_t = 0.0
	item = HeldItems.make(id)
	if item:
		for mi in item.find_children("*", "MeshInstance3D", true, false):
			(mi as MeshInstance3D).cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		# the stock would sit against the lens; in the hands it is behind the cheek, so leave it out
		for c in item.get_children():
			if String(c.name).begins_with("Stock"): c.free()
		pivot.add_child(item)
		var b := HeldItems.bounds(item); tip = maxf(0.05, -b.position.z); top = maxf(0.02, b.end.y)


## a confirmed hit: the hands feel it
func hit(k := 1.0) -> void:
	jolt_v += 5.0 * k


func muzzle_world() -> Vector3:
	if item and item.is_inside_tree():
		return item.global_transform * HeldItems.muzzle(def)
	return global_position


## s: {item, t, yaw, pitch, aim, run, bob, bob_ph, shot_at, swing_at, swing_dur, reload (0..1 or -1), use (0..1), block (0..1)}
## or null when the camera is not in the head
func update_view(dt: float, s) -> void:
	if s == null:
		visible = false; _last_yaw = INF; return
	visible = true; dt = minf(dt, 0.1)
	if s.item != item_id: _set_item(s.item)
	var K: Dictionary = POSE[kind]
	var k := func(r: float) -> float: return 1.0 - exp(-dt * r)
	if _last_yaw == INF:
		_last_yaw = s.yaw; _last_pitch = s.pitch
	var dy := PlayerMath.wrap_angle(s.yaw - _last_yaw); var dp: float = s.pitch - _last_pitch
	_last_yaw = s.yaw; _last_pitch = s.pitch
	var sw := 1.0 - 0.75 * aim_s
	sway.x += (clampf(dy * 1.6, -0.07, 0.07) * sw - sway.x) * k.call(9.0)
	sway.y += (clampf(-dp * 1.6, -0.06, 0.06) * sw - sway.y) * k.call(9.0)
	aim_s += ((1.0 if s.aim > 0.5 and str(def.get("kind", "")) == "weapon" else 0.0) - aim_s) * k.call(14.0)
	run_s += (s.run - run_s) * k.call(8.0)
	block_s += (s.block - block_s) * k.call(10.0)
	equip_t = minf(1.0, equip_t + dt / 0.32)
	if s.shot_at != _last_shot:
		_last_shot = s.shot_at; kick_v += 1.0 + float(def.get("recoil", 0.02)) * 22.0
	kick_v -= (kick * 260.0 + kick_v * 22.0) * dt; kick += kick_v * dt
	jolt_v -= (jolt * 300.0 + jolt_v * 20.0) * dt; jolt += jolt_v * dt
	var p: Vector3 = K.hip[0]; var r: Vector3 = K.hip[1]
	if kind == "long" or kind == "short":
		var a := smoothstep(0.0, 1.0, aim_s)
		p = Vector3(lerpf(p.x, 0.0, a), lerpf(p.y, -top - 0.012, a), lerpf(p.z, -0.24 if kind == "long" else -0.3, a))
		r.x *= 1.0 - a; r.y *= 1.0 - a
	var R := smoothstep(0.0, 1.0, run_s * (1.0 - aim_s))
	p = p.lerp(K.run[0], R); r = r.lerp(K.run[1], R)
	var st: float = (s.t - s.swing_at) / maxf(0.25, s.swing_dur)
	if K.has("wind") and st >= 0.0 and st < 1.0:
		var W: Array = K.wind; var E: Array = K.end
		if st < 0.16:
			var f := 1.0 - pow(1.0 - st / 0.16, 2); p = p.lerp(W[0], f); r = r.lerp(W[1], f)
		elif st < 0.34:
			var f := pow((st - 0.16) / 0.18, 2); p = (W[0] as Vector3).lerp(E[0], f); r = (W[1] as Vector3).lerp(E[1], f)
		else:
			var f := smoothstep(0.0, 1.0, (st - 0.34) / 0.66); p = (E[0] as Vector3).lerp(p, f); r = (E[1] as Vector3).lerp(r, f)
	if s.reload >= 0.0: # magazine side up, into the light
		var rr := sin(PI * clampf(s.reload, 0.0, 1.0)); p.y -= 0.1 * rr; p.z += 0.04 * rr; r.x -= 0.35 * rr; r.z += 0.7 * rr; r.y -= 0.15 * rr
	if s.use > 0.0: # to the mouth
		var u := sqrt(sin(PI * clampf(s.use, 0.0, 1.0))); p = p.lerp(Vector3(0.02, -0.1, -0.16), u); r.x = lerpf(r.x, 0.9, u)
	var e := 1.0 - equip_t; p.y -= 0.32 * e * e; r.x -= 0.9 * e * e # raising what you just took out
	var b := smoothstep(0.0, 1.0, block_s); p.y -= 0.06 * b; p.z += 0.1 * b; r.x -= 0.75 * b; r.y += 0.3 * b # a wall in front: lower it
	var bob: float = s.bob * (1.0 - 0.85 * aim_s) * (1.0 - 0.4 * run_s); var ph: float = s.bob_ph
	p.x += sin(ph) * 0.014 * bob + sway.x
	p.y += sin(ph * 2.0) * 0.011 * bob + sway.y - 0.004 * sin(s.t * 1.3) * (1.0 - aim_s)
	r.z += sin(ph) * 0.03 * bob
	p.z += 0.2 * kick + 0.08 * jolt; r.x += 0.5 * kick * (1.5 if kind == "short" else 1.0) + 0.25 * jolt; p.y += 0.03 * kick
	pivot.position = p; pivot.rotation = r
	_fist_l = Vector3(-0.15 + sway.x - sin(ph) * 0.014 * bob, -0.21 + sway.y + sin(ph * 2.0) * 0.011 * bob - 0.32 * e * e - 0.06 * b, -0.29 + 0.1 * b)
	_arms()


## forearms run from below the picture to the hands; the left hand goes where the item needs it
func _arms() -> void:
	var two := kind == "long" or kind == "short"; var fist := kind == "fist"
	var m := pivot.transform
	_reach(arm_r, Vector3(0.3, -0.55, 0.12), m * Vector3(0, -0.01, 0.02))
	if two or fist:
		var at := _fist_l if fist else (m * (Vector3(-0.012, -0.02, -minf(0.32, tip * 0.55)) if kind == "long" else Vector3(-0.035, -0.045, 0.01)))
		_reach(arm_l, Vector3(-0.26, -0.6, 0.15), at); arm_l.g.visible = true
	else:
		arm_l.g.visible = false


func _reach(A: Dictionary, from: Vector3, to: Vector3) -> void:
	var d := to - from
	var len := maxf(0.05, d.length() - 0.05)
	A.g.position = from
	var y := d.normalized()
	var x := y.cross(Vector3.BACK)
	if x.length_squared() < 1e-6: x = Vector3.RIGHT
	x = x.normalized()
	A.g.basis = Basis(x, y, x.cross(y)).orthonormalized()
	A.a.scale = Vector3(1, len, 1); A.a.position = Vector3(0, len * 0.5, 0)
	A.h.position = Vector3(0, len, 0)
