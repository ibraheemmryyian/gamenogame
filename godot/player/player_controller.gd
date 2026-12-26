class_name PlayerController
extends Node3D
## The local player, put together: keys and mouse, predicted movement, the camera (over the shoulder or in the
## head, T to switch, Q to swap shoulders), weapons and blows, recoil, hit markers, the body and the first-person
## hands. It follows the web client's playFrame and act (client/src/main.js) and sends the same messages.
##
## Networking: set `net` to the network client. The player calls net.send(type, body) and reads replies through
## on_message(type, msg); if net has a `message(type, msg)` signal it is connected for you. Messages it sends:
##   state  {x, y, z, yaw, pitch, mv, crouch, aim, light, seq}   20 times a second
##   fire   {o: [x,y,z], d: [x,y,z], seed}    melee {yaw, pitch}    throw {d}    reload {}    equip {slot}
## Messages it reads: welcome (you), you, pos, hurt, hitmark, dead, spawned.
## Everything else (zombies, other people, loot, buildings) belongs to the other modules; give the player the
## bodies its shots can land on through `bodies_provider` (a Callable returning [{id, x, y, z, h, r}]).

signal hit_marker(head: bool, kill: bool, melee: bool)
signal fired(item: String, origin: Vector3, dir: Vector3, hit: Vector3, what: String)
signal swung(item: String)
signal thrown(item: String)
signal footstep(mv: int, at: Vector3)
signal landed(speed: float)
signal jumped(kind: String)
signal dry_fire(item: String)
signal reload_started(item: String)
signal view_changed(view: String)
signal hurt(dmg: float, from_dir: Vector2)
signal notice(text: String)
signal died(msg: Dictionary)

@export var fov := 70.0
@export var sensitivity := 1.0
@export var invert_y := false
@export var input_enabled := true
@export var capture_mouse := true

var net = null
var world: PlayerWorld
var bodies_provider: Callable = func() -> Array: return []
var motor: PlayerMotor
var hands := Hands.new()
var you := {"inv": [], "slot": -1, "stamina": 100.0, "hp": 100.0, "weight": 0.0, "reserve": 0}
var ammo := 0
var dead := false
var busy: Dictionary = {}

var camera: Camera3D
var view_model: ViewModel
var rig: CharacterRig
var crosshair: PlayerCrosshair
var cam: Dictionary = {}

var t := 0.0
var _send_t := 0.0
var seq := 0
var shot_at := -9.0
var swing_at := -9.0
var swing_dur := 0.5
var _anim_t := {"fire": 0.0, "melee": 0.0, "use": 0.0, "work": 0.0}
var _slot_at := -9.0
var _look := Vector2.ZERO
var _pressed := false
var _fake: Dictionary = {}
var _dead_t := 0.0


func _ready() -> void:
	PlayerInput.ensure_actions()
	if world == null:
		var hf := HeightfieldPlayerWorld.from_export()
		world = PhysicsPlayerWorld.new(get_world_3d().direct_space_state, hf) if is_inside_tree() else hf
	motor = PlayerMotor.new(world)
	camera = get_node_or_null("Camera") as Camera3D
	if camera == null:
		camera = Camera3D.new(); camera.name = "Camera"; add_child(camera)
	camera.top_level = true; camera.near = 0.05; camera.far = 4000.0; camera.current = true
	view_model = ViewModel.new(); view_model.name = "ViewModel"; camera.add_child(view_model)
	rig = CharacterRig.new(1); rig.name = "Body"; rig.top_level = true; add_child(rig)
	var layer := CanvasLayer.new(); layer.name = "PlayerOverlay"; add_child(layer)
	crosshair = PlayerCrosshair.new(); layer.add_child(crosshair)
	if net != null and net is Object and (net as Object).has_signal("message"):
		(net as Object).connect("message", on_message)
	motor.place(global_position.x, global_position.y, global_position.z)
	if input_enabled and capture_mouse and DisplayServer.get_name() != "headless":
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


func send(type: String, body := {}) -> bool:
	if net == null: return false
	return bool(net.send(type, body))


# ------------------------------------------------------------------ input
func _unhandled_input(e: InputEvent) -> void:
	if not input_enabled: return
	if e is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		_look += (e as InputEventMouseMotion).relative
	elif e is InputEventMouseButton and e.pressed and Input.mouse_mode != Input.MOUSE_MODE_CAPTURED and capture_mouse:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED; get_viewport().set_input_as_handled(); return
	elif e is InputEventKey and e.pressed and (e as InputEventKey).keycode == KEY_ESCAPE:
		Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	if dead: return
	if e.is_action_pressed("fire"): _pressed = true
	elif e.is_action_pressed("jump"): _jump()
	elif e.is_action_pressed("crouch"): motor.crouch = not motor.crouch
	elif e.is_action_pressed("toggle_view"): toggle_view()
	elif e.is_action_pressed("swap_shoulder"): motor.shoulder = -motor.shoulder
	elif e.is_action_pressed("reload"): reload()
	elif e.is_action_pressed("fire_mode"):
		var m := hands.toggle_mode()
		if m != "": notice.emit(m)
	elif e.is_action_pressed("light"): motor.light = not motor.light
	elif e.is_action_pressed("empty_hands"): equip(-1)
	elif e.is_action_pressed("slot_next"): _wheel(1)
	elif e.is_action_pressed("slot_prev"): _wheel(-1)
	else:
		for i in 6:
			if e.is_action_pressed("slot_%d" % (i + 1)): equip(i)


func _jump() -> void:
	var k := motor.jump()
	if k != "": jumped.emit(k)


## T: first person or over the shoulder
func toggle_view() -> void:
	motor.view = "third" if motor.view == "first" else "first"
	view_changed.emit(motor.view)


func _wheel(dir: int) -> void:
	var n := mini(6, (you.inv as Array).size())
	if n <= 0: return
	var s := int(you.slot)
	for _i in n:
		s = (s + dir + n) % n
		if s < (you.inv as Array).size() and you.inv[s] != null: break
	equip(s)


# ------------------------------------------------------------------ inventory
## inv: Array of [id, count, meta?] or null, as the server sends it; slot: the belt slot in hand (-1 for none)
func set_inventory(inv: Array, slot := -1) -> void:
	you.inv = inv; you.slot = slot
	hands.equip(slot, inv)
	_refresh_ammo()


func equip(i: int) -> void:
	if i == int(you.slot): i = -1
	you.slot = i; _slot_at = t
	hands.equip(i, you.inv)
	_refresh_ammo()
	send("equip", {"slot": i})


func _refresh_ammo() -> void:
	var inv: Array = you.inv; var s := int(you.slot)
	var it = inv[s] if s >= 0 and s < inv.size() else null
	ammo = int(it[2].get("mag", 0)) if it is Array and it.size() > 2 and it[2] is Dictionary else 0
	var d := hands.def()
	var r := 0
	if d.has("ammo"):
		for q in inv:
			if q is Array and q.size() > 1 and q[0] == d.ammo: r += int(q[1])
	you.reserve = r


func reload() -> void:
	if hands.reload(ammo, int(you.reserve)):
		send("reload"); reload_started.emit(hands.item)
	elif hands.kind() == "weapon" and int(you.reserve) <= 0 and ammo < int(hands.def().get("mag", 0)):
		notice.emit("No %s left" % str(PlayerData.item(str(hands.def().ammo)).get("name", "ammunition")))


# ------------------------------------------------------------------ server
func on_message(type: String, m: Dictionary) -> void:
	match type:
		"welcome":
			if m.has("you"): _you(m.you, true)
			if m.has("you") and m.you.has("x"):
				motor.place(float(m.you.x), float(m.you.y), float(m.you.z))
				if m.you.has("yaw"): motor.yaw = float(m.you.yaw)
		"you": _you(m, false)
		"pos": motor.place(float(m.x), float(m.y), float(m.z), false)
		"hurt":
			motor.shake = minf(2.2, motor.shake + float(m.get("dmg", 10.0)) / 14.0); busy = {}
			hurt.emit(float(m.get("dmg", 0.0)), Vector2(float(m.get("dx", 0.0)), float(m.get("dz", 0.0))))
		"hitmark": _hitmark(m)
		"dead": dead = true; busy = {}; died.emit(m)
		"spawned":
			dead = false; var y: Dictionary = m.get("you", {})
			_you(y, true); motor.crouch = false
			if y.has("x"): motor.place(float(y.x), float(y.y), float(y.z))
			if y.has("yaw"): motor.yaw = float(y.yaw)


func _you(m: Dictionary, force: bool) -> void:
	var slot := int(you.slot)
	for k in m: you[k] = m[k]
	if not force and t - _slot_at < 0.8: you.slot = slot # our own choice is newer than this message
	if m.has("inv"):
		if force or hands.slot != int(you.slot): hands.equip(int(you.slot), you.inv)
		else: hands.sync(you.inv)
		_refresh_ammo()
	if m.has("ammo"):
		ammo = int(m.ammo) if t - shot_at > 0.4 else mini(ammo, int(m.ammo))


func _hitmark(m: Dictionary) -> void:
	var head := bool(m.get("head", false)); var kill := bool(m.get("kill", false)); var melee := bool(m.get("melee", false))
	crosshair.mark(head, kill)
	view_model.hit(1.0 if melee else 0.25)
	if melee: motor.shake = minf(2.2, motor.shake + (0.3 if kill else 0.2))
	hit_marker.emit(head, kill, melee)


# ------------------------------------------------------------------ frame
func _process(dt: float) -> void:
	if not input_enabled and _fake.is_empty(): return
	_frame(dt)


## Tests and bots: run the player for `secs` with the given input {mx, mz, sprint, fire, pressed, aim}.
func simulate(secs: float, fake: Dictionary) -> void:
	_fake = fake
	var n := maxi(1, int(round(secs * 60.0)))
	for i in n:
		_pressed = bool(fake.get("pressed", false)) and i == 0
		_frame(1.0 / 60.0)
	_fake = {}


func _axis(neg: String, pos_a: String) -> float:
	return (1.0 if Input.is_action_pressed(pos_a) else 0.0) - (1.0 if Input.is_action_pressed(neg) else 0.0)


func _frame(dt: float) -> void:
	t += dt
	var play := not dead
	var fake := not _fake.is_empty()
	var mx := 0.0; var mz := 0.0; var sprint := false; var fire := false; var aim_in := false
	if fake:
		mx = _fake.get("mx", 0.0); mz = _fake.get("mz", 0.0); sprint = _fake.get("sprint", false); fire = _fake.get("fire", false); aim_in = _fake.get("aim", false)
	elif play and input_enabled and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		mx = _axis("move_left", "move_right"); mz = _axis("move_back", "move_forward")
		sprint = Input.is_action_pressed("sprint"); fire = Input.is_action_pressed("fire"); aim_in = Input.is_action_pressed("aim")
	if play:
		motor.look(_look.x, _look.y, sensitivity, invert_y)
	_look = Vector2.ZERO
	var gun := hands.kind() == "weapon"
	var over := 0.3 if float(you.get("weight", 0.0)) > 42.0 else 0.0
	motor.step(dt, {"mx": mx, "mz": mz, "sprint": sprint, "aim": play and aim_in and gun and hands.reload_t == 0.0,
		"stamina": 0.0 if dead else float(you.stamina), "slow": minf(0.85, over + (0.55 if not busy.is_empty() else 0.0))})
	for e in motor.events:
		match e.k:
			"step": footstep.emit(int(e.mv), motor.pos())
			"land":
				landed.emit(float(e.v))
				if float(e.v) > 8.0: motor.shake += 0.8
	motor.events.clear()
	cam = motor.camera(dt, {"fov": fov, "zoom": 34.0 if hands.item == "rifle" else 20.0})
	if dead:
		_dead_t += dt; var k := 1.0 - exp(-_dead_t * 0.5)
		cam.pos -= Vector3(cam.dir.x, 0, cam.dir.z) * k; cam.pos.y += k * 2.2; cam.pitch = minf(cam.pitch, -0.75 * k); cam.first_person = false
	else:
		_dead_t = 0.0
	var bodies: Array = bodies_provider.call()
	if not busy.is_empty():
		busy.t += dt
		if busy.t >= busy.dur or (motor.speed > 2.2 and busy.t > 0.15): busy = {}
	if play: _act(dt, fire and busy.is_empty(), _pressed and busy.is_empty(), bodies)
	_pressed = false
	_send_t += dt
	if _send_t >= 0.05:
		_send_t = minf(0.05, _send_t - 0.05)
		if not dead:
			seq += 1
			send("state", {"x": snappedf(motor.x, 0.001), "y": snappedf(motor.y, 0.001), "z": snappedf(motor.z, 0.001),
				"yaw": snappedf(motor.yaw, 0.0001), "pitch": snappedf(motor.pitch, 0.0001), "mv": motor.mv,
				"crouch": motor.crouch, "aim": motor.aim, "light": motor.light, "seq": seq})
	_draw(dt)


## weapons, blows, throws, eating and hammering: what the hands did this frame
func _act(dt: float, fire: bool, pressed: bool, bodies: Array) -> void:
	var run := motor.mv == PlayerMath.MV.RUN and not motor.aim
	for e in hands.update(dt, {"fire": fire, "pressed": pressed, "ammo": ammo, "reserve": int(you.reserve),
			"stamina": float(you.stamina), "moving": motor.speed > 1.0, "aim": motor.aim, "run": run}):
		match e.k:
			"reload": reload()
			"dry":
				dry_fire.emit(hands.item); notice.emit("No %s left" % str(PlayerData.item(str(hands.def().get("ammo", ""))).get("name", "ammunition")))
			"shot": _shoot(e.def, bodies)
			"melee":
				var reach := float(e.def.get("reach", 1.4))
				var a := PlayerMath.aim_point(world, cam, bodies, reach + 1.6)
				send("melee", {"yaw": snappedf(melee_yaw_for(motor.pos(), motor.yaw, a, reach), 0.0001), "pitch": snappedf(motor.pitch, 0.0001)})
				_anim_t.melee = t + minf(0.7, float(e.def.rate)); _swing(float(e.def.rate))
				you.stamina = maxf(0.0, float(you.stamina) - float(e.def.stamina))
				swung.emit(hands.item)
			"throw":
				var a := PlayerMath.aim_point(world, cam, [], 60.0)
				var o := Vector3(motor.x, cam.eye.y, motor.z)
				var d := PlayerMath.dir_to(o, a.p)
				send("throw", {"d": [snappedf(d.x, 0.0001), snappedf(d.y, 0.0001), snappedf(d.z, 0.0001)]})
				_anim_t.use = t + 0.4; _swing(0.55); thrown.emit(hands.item)
			"use":
				var it := hands.def()
				send("use", {"i": int(you.slot)})
				busy = {"t": 0.0, "dur": float(it.get("use", 1.2)), "anim": PlayerMath.ANIM.USE}
			"hammer":
				_anim_t.work = t + 0.5; _swing(0.45); swung.emit(hands.item)  # core/hookup.gd hands the blow to the building code


func _shoot(d: Dictionary, bodies: Array) -> void:
	var a := PlayerMath.aim_point(world, cam, bodies, float(d.range))
	var o := Vector3(motor.x, cam.eye.y, motor.z)
	var dir := PlayerMath.dir_to(o, a.p)
	send("fire", {"o": [snappedf(o.x, 0.001), snappedf(o.y, 0.001), snappedf(o.z, 0.001)],
		"d": [snappedf(dir.x, 0.00001), snappedf(dir.y, 0.00001), snappedf(dir.z, 0.00001)], "seed": randi() % 1000000000})
	ammo -= 1; shot_at = t; _anim_t.fire = t + 0.13
	var rec := float(d.recoil)
	motor.recoil(rec * (0.8 if motor.aim else 1.15) * (0.8 if motor.crouch else 1.0))
	motor.yaw += (randf() - 0.5) * rec * 0.35
	motor.shake += rec * 3.0
	rig.kick()
	var what := "none" if a.t >= float(d.range) * 0.99 else ("body" if a.hit != null else "wall")
	var muzzle := view_model.muzzle_world() if cam.first_person and view_model.visible else rig.muzzle_world()
	fired.emit(hands.item, muzzle, dir, a.p, what)


func _swing(dur: float) -> void:
	swing_at = t; swing_dur = clampf(dur, 0.35, 0.8); rig.swing_again(dur)


## where to aim a blow: the body under the crosshair if it is in reach, otherwise straight ahead
static func melee_yaw_for(p: Vector3, yaw: float, aim: Dictionary, reach: float) -> float:
	var h = aim.get("hit", null)
	if h != null:
		var x: float = h.x - p.x; var z: float = h.z - p.z; var d := Vector2(x, z).length()
		if d < reach + 0.6 and d > 0.2: return atan2(x, z)
	return yaw


func anim() -> int:
	var A := PlayerMath.ANIM
	if dead: return A.DEAD
	if t < _anim_t.fire: return A.FIRE
	if t < _anim_t.melee: return A.MELEE
	if hands.reload_t > 0.0: return A.RELOAD
	if not busy.is_empty(): return busy.anim
	if t < _anim_t.work: return A.WORK
	if t < _anim_t.use: return A.USE
	if motor.aim: return A.AIM
	if motor.mv == PlayerMath.MV.SNEAK: return A.SNEAK
	return A.MOVE if motor.mv != PlayerMath.MV.IDLE else A.IDLE


## 0..1: how close a wall is in front of the eye, for lowering what is in your hands
func _wall_ahead() -> float:
	var d: Vector3 = cam.dir; var a: Vector3 = cam.pos + Vector3(0, -0.05, 0)
	var k := world.raycast(a, a + d * 0.62)
	return clampf((1.0 - k) * 1.6, 0.0, 1.0) if k < 1.0 else 0.0


func _draw(dt: float) -> void:
	camera.global_position = cam.pos
	camera.global_basis = Basis.from_euler(Vector3(cam.pitch, PlayerMath.node_yaw(cam.yaw), 0.0))
	camera.fov = cam.fov
	var fp: bool = cam.first_person and not dead
	var hd := hands
	view_model.update_view(dt, {"item": hd.item, "t": t, "yaw": cam.yaw, "pitch": cam.pitch, "aim": motor.aim_t,
		"run": 1.0 if motor.mv == PlayerMath.MV.RUN and not motor.aim else 0.0, "bob": motor.bob_a, "bob_ph": motor.bob_ph,
		"shot_at": shot_at, "swing_at": swing_at, "swing_dur": swing_dur,
		"reload": 1.0 - hd.reload_t / float(hd.def().reload) if hd.reload_t > 0.0 and hd.def().has("reload") else -1.0,
		"use": float(busy.t) / float(busy.dur) if busy.get("anim", -1) == PlayerMath.ANIM.USE else (hd.use_t / hd.use_time() if hd.use_t > 0.0 else 0.0),
		"block": _wall_ahead()} if fp else null)
	rig.global_position = cam.body
	rig.set_shadow_only(fp)
	rig.update_pose(dt, {"speed": motor.speed, "yaw": motor.yaw, "move_yaw": motor.move_yaw, "pitch": motor.pitch,
		"anim": anim(), "held": hd.item, "crouch": motor.crouch, "aim": motor.aim})
	# the crosshair opens with the spread: pixels per radian at this field of view
	var vh := get_viewport().get_visible_rect().size.y if is_inside_tree() else 900.0
	var px := vh * 0.5 / tan(deg_to_rad(cam.fov) * 0.5)
	crosshair.set_gap(hd.spread * px, not (fp and motor.aim_t > 0.6 and hd.kind() == "weapon"))
