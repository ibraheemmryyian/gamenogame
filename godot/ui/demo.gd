extends Node3D
## A stand-alone room to see and hear the HUD, menus and sounds without the rest of the game.
##   godot --path godot res://ui/demo.tscn
## Keys: Esc pause, F1 to F6 put the HUD in a different state, 1 to 6 pick a belt slot, left click fires a pistol,
## G throws a grenade nearby, H plays a horde, K kills you. Walk with WASD; footsteps change on the concrete pad.
## For screenshots: -- screen=hud|title|pause|settings|death shot=/path/out.png

var hud: Hud
var menus: Menus
var cam: Camera3D
var t := 0.0
var state := 1
var yaw := 0.0
var pitch := 0.0
var you := {"loudness": 0, "stamina": 100, "hp": 100, "food": 80, "water": 70, "inv": [["pistol", 1, {"mag": 12}], ["axe", 1], ["bandage", 3], ["water", 1], null, ["noisemaker", 1], ["ammo_9mm", 34]], "slot": 0, "reserve": 34}
var ammo := 12
var zeds: Array = []
var shot := ""
var screen := "title"
var frames := 0
var step_t := 0.0


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("shot="): shot = a.substr(5)
		elif a.begins_with("screen="): screen = a.substr(7)
	_world()
	hud = Hud.new(); add_child(hud)
	hud.chat_done.connect(func(txt): if txt != "": hud.say("You", txt))
	menus = Menus.new(); add_child(menus)
	menus.play_pressed.connect(func(n): menus.show_title(false); Input.mouse_mode = Input.MOUSE_MODE_CAPTURED; hud.toast("Welcome to the valley, %s" % n, "good"))
	menus.resume_pressed.connect(func(): menus.close_all(); Input.mouse_mode = Input.MOUSE_MODE_CAPTURED)
	menus.quit_pressed.connect(func(): get_tree().quit())
	menus.respawn_pressed.connect(func(_at): menus.hide_death(); you.hp = 100)
	menus.title_progress(0.6)
	get_tree().create_timer(0.6).timeout.connect(menus.title_ready)
	hud.root.modulate.a = 0.0 if screen in ["title", "settings"] else 1.0
	menus.play_pressed.connect(func(_n): hud.set_hud_visible(true))
	match screen:
		"hud": menus.show_title(false); _scripted()
		"pause": menus.show_title(false); _scripted(); menus.open_pause()
		"settings": menus.show_title(false); menus.open_pause(); menus.open_settings()
		"death": menus.show_title(false); menus.show_death({"days": 3.4, "by": "Marta", "kills": 21}, [{"id": "b", "name": "bedroll by the mill"}])


func _world() -> void:
	var env := Environment.new(); var sky := Sky.new(); var sm := ProceduralSkyMaterial.new()
	sm.sky_top_color = Color(0.32, 0.47, 0.68); sm.sky_horizon_color = Color(0.70, 0.74, 0.78); sky.sky_material = sm
	env.background_mode = Environment.BG_SKY; env.sky = sky; env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY; env.tonemap_mode = Environment.TONE_MAPPER_AGX
	env.fog_enabled = true; env.fog_density = 0.004
	var we := WorldEnvironment.new(); we.environment = env; add_child(we)
	var sun := DirectionalLight3D.new(); sun.rotation_degrees = Vector3(-38, 30, 0); sun.shadow_enabled = true; add_child(sun)
	_box(Vector3(400, 1, 400), Vector3(0, -0.5, 0), Color(0.33, 0.38, 0.25))       # grass
	_box(Vector3(12, 0.05, 12), Vector3(0, 0.02, -14), Color(0.55, 0.55, 0.52))   # concrete pad
	_box(Vector3(14, 6, 0.6), Vector3(0, 3, -24), Color(0.45, 0.42, 0.38))        # a wall to hide sounds behind
	for i in 30:
		var a := randf() * TAU; var d := 20 + randf() * 80
		_box(Vector3(0.6, 8, 0.6), Vector3(sin(a) * d, 4, cos(a) * d), Color(0.25, 0.2, 0.15))
	cam = Camera3D.new(); cam.position = Vector3(0, 1.7, 0); cam.fov = float(GameSettings.get_value("fov")); add_child(cam)
	GameSettings.changed.connect(func(k): if k == "fov": cam.fov = float(GameSettings.get_value("fov")))


func _box(sz: Vector3, at: Vector3, col: Color) -> void:
	var body := StaticBody3D.new(); var mi := MeshInstance3D.new(); var bm := BoxMesh.new(); bm.size = sz; mi.mesh = bm
	var mat := StandardMaterial3D.new(); mat.albedo_color = col; mi.material_override = mat; body.add_child(mi)
	var cs := CollisionShape3D.new(); var sh := BoxShape3D.new(); sh.size = sz; cs.shape = sh; body.add_child(cs)
	add_child(body); body.position = at


## a busy moment for screenshots: hurt, bleeding, a gunshot heard, something to pick up
func _scripted() -> void:
	you.hp = 38; you.bleed = 1; you.food = 22; you.stamina = 45
	hud.heard({"k": "rifle", "r": 260, "x": -120, "z": 60}, {"x": 0, "z": 0}, false)
	hud.heard({"k": "car_alarm", "r": 230, "x": 80, "z": -40}, {"x": 0, "z": 0}, false)
	hud.heard({"k": "glass", "r": 38, "x": 10, "z": -30}, {"x": 0, "z": 0}, false)
	hud.heard({"k": "run", "r": 16}, {"x": 0, "z": 0}, true)
	hud.toast("Picked up 12 rounds of 9mm", "good"); hud.say("Marta", "two of them by the mill, stay quiet")
	zeds = [{"id": 1, "x": 9, "y": 0, "z": -20, "state": 3, "type": 0}, {"id": 2, "x": -14, "y": 0, "z": -30, "state": 2, "type": 1}, {"id": 3, "x": 30, "y": 0, "z": 10, "state": 1, "type": 0}]


func _unhandled_input(e: InputEvent) -> void:
	if e is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		var s := 0.0025 * float(GameSettings.get_value("sens")); var inv := -1.0 if GameSettings.get_value("invert") else 1.0
		yaw -= e.relative.x * s; pitch = clampf(pitch - e.relative.y * s * inv, -1.4, 1.4)
	if e.is_action_pressed("pause"):
		if menus.top(): menus.close_all(); Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
		else: menus.open_pause(); Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	if menus.top() or menus.title.visible: return
	if e.is_action_pressed("fire") and ammo > 0:
		ammo -= 1; GameAudio.shot("pistol"); hud.heard({"k": "pistol", "r": 150}, {}, true)
		var hit := cam.global_position - cam.global_transform.basis.z * 18
		GameAudio.impact(hit, Vector3.ZERO, "hard"); GameAudio.shell("pistol", cam.global_position, "grass")
		if randf() < 0.4: hud.hitmark(randf() < 0.3, randf() < 0.2); GameAudio.hit_confirm()
	if e.is_action_pressed("reload"): ammo = 15; GameAudio.own("reload", 0.6)
	if e.is_action_pressed("chat"): hud.open_chat(true); get_viewport().set_input_as_handled()
	for i in range(1, 7): if e.is_action_pressed("belt_%d" % i): you.slot = i - 1
	if e is InputEventKey and e.pressed and not e.echo:
		match e.physical_keycode:
			KEY_F1: state = 1; you.hp = 100; you.bleed = 0
			KEY_F2: _scripted()
			KEY_F3: hud.hurt(yaw, 3, 2, 30); you.hp = maxf(5, you.hp - 20); GameAudio.own("hurt", 0.6)
			KEY_G: GameAudio.sound({"k": "explosion", "x": cam.position.x + 8, "y": 0, "z": cam.position.z - 6, "r": 420}); hud.heard({"k": "explosion", "r": 420, "x": cam.position.x + 8, "z": cam.position.z - 6}, {"x": cam.position.x, "z": cam.position.z}, false)
			KEY_H: for i in 25: zeds.append({"id": 100 + i, "x": randf_range(-40, 40), "y": 0, "z": randf_range(-60, -20), "state": 3, "type": i % 3})
			KEY_K: you.hp = 0; menus.show_death({"days": 1.7, "by": "the dead", "kills": 6}); Input.mouse_mode = Input.MOUSE_MODE_VISIBLE


func _process(dt: float) -> void:
	t += dt
	cam.rotation = Vector3(pitch, yaw, 0)
	var mv := Vector3(Input.get_axis("left", "right"), 0, Input.get_axis("forward", "back"))
	var run := Input.is_action_pressed("sprint")
	if mv.length() > 0 and not menus.top() and not menus.title.visible:
		cam.position += cam.global_transform.basis * mv.normalized() * dt * (5.5 if run else 2.2) * Vector3(1, 0, 1)
		step_t -= dt
		if step_t <= 0:
			step_t = 0.33 if run else 0.55
			var on_pad := absf(cam.position.x) < 6 and absf(cam.position.z + 14) < 6
			GameAudio.step(3 if run else 2, "concrete" if on_pad else "grass")
			hud.heard({"k": "run" if run else "walk", "r": 16 if run else 7}, {}, true)
		you.stamina = maxf(0, you.stamina - dt * (12 if run else 0))
	else: you.stamina = minf(100, you.stamina + dt * 15)
	for z in zeds:  # the dead shuffle toward you
		var to := Vector2(cam.position.x - z.x, cam.position.z - z.z)
		if z.state >= 2 and to.length() > 3: var d := to.normalized() * dt * 1.4; z.x += d.x; z.z += d.y
	GameAudio.listener(cam.global_position, yaw + PI, -pitch, "")
	GameAudio.update(dt, {"zeds": zeds, "hour": 14.0, "rain": 0.0, "stamina": you.stamina, "hp": you.hp, "dead": you.hp <= 0, "tension": clampf(zeds.size() / 10.0, 0, 1), "agit": 0.0})
	var th := GameAudio.horde(zeds, cam.global_position)
	var dead_marks: Array = []
	for z in zeds: dead_marks.append([Vector2(z.x - cam.position.x, z.z - cam.position.z).length(), 1.0 if z.state >= 2 else 0.3])
	hud.strip.set_dead(dead_marks)
	var item = you.inv[you.slot][0] if you.inv[you.slot] != null else null
	hud.update_view(dt, {"you": you, "yaw": yaw + PI, "threat": {"awakeNear": th.awakeNear, "awakeFar": th.awake, "agit": 0.0}, "item": item, "meta": {}, "ammo": ammo, "reloading": false,
		"mode": "", "spread": 0.012, "pxPerRad": get_viewport().get_visible_rect().size.y / 2 / tan(deg_to_rad(cam.fov / 2)), "aim": Input.is_action_pressed("aim"),
		"target": {"verb": "Search", "name": "Abandoned car", "detail": "Hold E, it takes a while", "key": "interact"} if absf(cam.position.z + 14) < 6 else null, "hold": fmod(t, 2.0) / 2.0,
		"net": "%d fps" % Engine.get_frames_per_second(), "tags": [{"name": "Marta", "a": 0.9, "x": get_viewport().get_visible_rect().size.x * 0.62, "y": get_viewport().get_visible_rect().size.y * 0.45}]})
	if shot != "":
		frames += 1
		if frames == 4 and screen == "hud": _scripted()
		if frames == 40:
			get_viewport().get_texture().get_image().save_png(shot); print("saved ", shot); get_tree().quit()
