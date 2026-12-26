extends Node3D
## Practice yard for the player module: walk, run, crouch, jump, switch the camera with T, swap shoulders with Q,
## and shoot or hit the dummies. No server needed: OfflineServer answers with the real server's hit rules.
## Open godot/project.godot in Godot, open res://player/demo/player_demo.tscn and press F6.

var server := OfflineServer.new()
var player: PlayerController
var dummies := []   # [{data, rig, dead_t}]
var info: Label
var mark_t := 9.0
## screenshot mode for checking the look without a person at the keyboard:
##   godot --path godot res://player/demo/player_demo.tscn -- shot=out.png view=first slot=0 aim=1 strafe=1 yaw=0.3
var shot := ""
var shot_frames := 0
var fake := {}


func _ready() -> void:
	_environment()
	_yard()
	player = load("res://player/player.tscn").instantiate()
	player.world = PhysicsPlayerWorld.new(get_world_3d().direct_space_state, PlayerWorld.new())
	player.net = server
	player.position = Vector3(0, 0, -6)
	add_child(player)
	server.attach(player)
	server.message.connect(_on_server)
	player.bodies_provider = server.bodies
	player.set_inventory([["carbine", 1, {"mag": 30}], ["pistol", 1, {"mag": 15}], ["rifle", 1, {"mag": 5}], ["shotgun", 1, {"mag": 6}],
		["bat", 1], ["knife", 1], ["ammo_556", 300], ["ammo_9mm", 150], ["ammo_762", 60], ["ammo_12g", 60]], 0)
	server.held = "carbine"
	player.notice.connect(func(s): info.text = _help() + "\n\n" + s)
	player.reload_started.connect(_on_reload)
	_hud()
	for a in OS.get_cmdline_user_args():
		var kv := a.split("=", true, 1)
		if kv.size() < 2: continue
		match kv[0]:
			"shot": shot = kv[1]; player.input_enabled = false; info.visible = false
			"view": player.motor.view = kv[1]
			"slot": player.equip(int(kv[1])) if int(kv[1]) != 0 else null
			"aim": fake.aim = kv[1] == "1"
			"strafe": fake.mx = float(kv[1])
			"walk": fake.mz = float(kv[1])
			"fire": fake.fire = kv[1] == "1"
			"yaw": player.motor.yaw = float(kv[1])
			"pitch": player.motor.pitch = float(kv[1])
			"crouch": player.motor.crouch = kv[1] == "1"


func _help() -> String:
	return "Click to grab the mouse, Esc frees it\nWASD move, Shift run, C crouch, Space jump\nLeft mouse fire or strike, right mouse aim, R reload, V fire mode\n1-6 or the wheel choose from the belt, X empty hands\nT first person / over the shoulder, Q swap shoulder"


func _on_reload(_item: String) -> void:
	# the offline server does not run reloads; top the magazine up when the reload time is over
	var slot := int(player.you.slot); var it = player.you.inv[slot]
	var d := player.hands.def()
	await get_tree().create_timer(float(d.reload)).timeout
	if int(player.you.slot) == slot and it is Array:
		it[2] = {"mag": int(d.mag)}; player.ammo = int(d.mag)


func _on_server(type: String, m: Dictionary) -> void:
	if type == "blood":
		for o in dummies:
			if o.data.id == m.id:
				o.rig.flinch(Vector2(m.dx, m.dz), m.head)


func _process(dt: float) -> void:
	if shot != "":
		player.simulate(1.0 / 60.0, fake if not fake.is_empty() else {"mx": 0.0})
		shot_frames += 1
		if shot_frames == 70 and fake.get("fire", false): player.hands.cool = 0.0; player.simulate(1.0 / 60.0, fake.merged({"pressed": true}, true))
		if shot_frames == 75:
			get_viewport().get_texture().get_image().save_png(shot); print("saved ", shot); get_tree().quit()
	for o in dummies:
		var dead: bool = float(o.data.get("hp", 100.0)) <= 0.0
		if dead:
			o.dead_t += dt
			if o.dead_t > 3.0: o.data.hp = 100.0; o.dead_t = 0.0
		var face := atan2(player.motor.x - float(o.data.x), player.motor.z - float(o.data.z))
		o.rig.update_pose(dt, {"speed": 0.0, "yaw": face, "pitch": 0.0, "anim": PlayerMath.ANIM.DEAD if dead else PlayerMath.ANIM.IDLE, "held": o.held, "crouch": o.data.crouch})


func _environment() -> void:
	var env := Environment.new()
	var sky := Sky.new(); sky.sky_material = ProceduralSkyMaterial.new()
	env.background_mode = Environment.BG_SKY; env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY; env.tonemap_mode = Environment.TONE_MAPPER_AGX
	var we := WorldEnvironment.new(); we.environment = env; add_child(we)
	var sun := DirectionalLight3D.new(); sun.rotation_degrees = Vector3(-50, -30, 0); sun.shadow_enabled = true
	add_child(sun)


func _solid(size: Vector3, at: Vector3, c: Color, rot := Vector3.ZERO) -> void:
	var b := StaticBody3D.new(); b.position = at; b.rotation = rot; add_child(b)
	var cs := CollisionShape3D.new(); var sh := BoxShape3D.new(); sh.size = size; cs.shape = sh; b.add_child(cs)
	var mi := MeshInstance3D.new(); var m := BoxMesh.new(); m.size = size
	var mat := StandardMaterial3D.new(); mat.albedo_color = c; mat.roughness = 0.95; m.material = mat
	mi.mesh = m; b.add_child(mi)


func _yard() -> void:
	_solid(Vector3(120, 1, 120), Vector3(0, -0.5, 0), Color(0.33, 0.36, 0.28))
	_solid(Vector3(12, 3, 0.3), Vector3(-8, 1.5, 6), Color(0.5, 0.45, 0.4))      # a wall to walk along
	_solid(Vector3(0.3, 3, 8), Vector3(-14, 1.5, 2), Color(0.5, 0.45, 0.4))
	_solid(Vector3(3, 0.6, 3), Vector3(6, 0.3, -2), Color(0.4, 0.4, 0.42))       # a low block to step and jump on
	_solid(Vector3(4, 0.2, 8), Vector3(10, 1.0, 6), Color(0.45, 0.42, 0.38), Vector3(0.26, 0, 0)) # a ramp
	_solid(Vector3(3, 2.2, 3), Vector3(10, 1.1, 12), Color(0.42, 0.4, 0.38))
	_solid(Vector3(1.2, 1.0, 3), Vector3(-3, 0.5, 14), Color(0.35, 0.3, 0.25))   # cover
	var spots := [[Vector3(0, 0, 6), false, "carbine"], [Vector3(-4, 0, 12), false, "bat"], [Vector3(3, 0, 18), true, "pistol"], [Vector3(-2, 0, 30), false, ""], [Vector3(6, 0, 45), false, "rifle"]]
	for i in spots.size():
		var d := {"id": 100 + i, "x": spots[i][0].x, "y": 0.0, "z": spots[i][0].z, "crouch": spots[i][1], "hp": 100.0}
		server.dummies.append(d)
		var rig := CharacterRig.new(100 + i); rig.position = spots[i][0]; add_child(rig)
		dummies.append({"data": d, "rig": rig, "dead_t": 0.0, "held": spots[i][2]})


func _hud() -> void:
	var layer := CanvasLayer.new(); add_child(layer)
	info = Label.new(); info.position = Vector2(14, 10); info.text = _help()
	info.add_theme_color_override("font_shadow_color", Color.BLACK); info.add_theme_constant_override("shadow_offset_x", 1); info.add_theme_constant_override("shadow_offset_y", 1)
	layer.add_child(info)
	var ammo := Label.new(); ammo.name = "Ammo"; ammo.anchor_left = 1.0; ammo.anchor_right = 1.0; ammo.anchor_top = 1.0; ammo.anchor_bottom = 1.0
	ammo.offset_left = -260; ammo.offset_top = -60; layer.add_child(ammo)
	var tick := Timer.new(); tick.wait_time = 0.1; tick.autostart = true; add_child(tick)
	tick.timeout.connect(func():
		var d := player.hands.def()
		ammo.text = "%s\n%s" % [str(d.get("name", "Empty hands")), ("%d / %d  %s" % [player.ammo, int(player.you.reserve), "Auto" if player.hands.is_auto() else ("Single" if d.get("auto", false) else "")]) if d.get("kind", "") == "weapon" else ""])
