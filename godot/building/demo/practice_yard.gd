extends Node3D
## The practice yard: try log building, blueprints and the cars on the real map without running the server.
## Open res://building/demo/practice_yard.tscn and press F6. A stand-in yard answers like the server would
## (building/offline_yard.gd); a simple walker stands in for the player module.
##
## Keys (the game's): WASD walk, Shift run, Space jump, mouse look (click to grab, Esc frees it)
##   1 bare hands, 2 axe, 3 hammer      E use (hold for logs, cars, loot)      G put down (hold to throw)
##   left mouse place / cut / hammer    R stand up or lay down, or turn a blueprint     wheel angle
##   B blueprints (wheel picks one)     Delete take apart what you look at        T over the shoulder or first person
## Command line (after --): shot=out.png [demo] saves a picture after building a little, then quits.

const TOOLS := [["Bare hands", {}], ["Axe", {"chop": 1}], ["Hammer", {"build": 1}]]

var building
var vehicles
var cam: Camera3D
var pos := Vector3.ZERO
var vy := 0.0
var yaw := 0.0
var pitch := -0.15
var tool := 0
var first := false
var hud: Label
var tips: Label
var _toasts := []
var _shot := ""
var _frames := 0
var _demo := false


func _ready() -> void:
	add_to_group("practice_yard")
	for m in ["res://graphics/graphics.tscn", "res://world/world.tscn"]:
		if ResourceLoader.exists(m): add_child(load(m).instantiate())
	_daylight.call_deferred()
	building = load("res://building/building.tscn").instantiate()
	building.player_source = _player; building.always_playing = true
	add_child(building)
	vehicles = load("res://vehicles/vehicles.tscn").instantiate(); add_child(vehicles)
	cam = Camera3D.new(); cam.far = 6000.0; cam.near = 0.05; cam.fov = 70.0; cam.current = true; add_child(cam)
	_start_spot()
	building.go_offline()
	building.toast.connect(func(t, _tone): _toasts.append([t, 4.0]))
	_hud()
	for a in OS.get_cmdline_user_args():
		if a.begins_with("shot="): _shot = a.substr(5)
		if a == "demo": _demo = true
	if _shot != "": _demo = true


## the graphics module brings the sky and sun; until it does, a plain one so the yard isn't dark
func _daylight() -> void:
	if not find_children("*", "DirectionalLight3D", true, false).is_empty(): return
	var sky_mat := ProceduralSkyMaterial.new(); var sky := Sky.new(); sky.sky_material = sky_mat
	var env := Environment.new(); env.background_mode = Environment.BG_SKY; env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY; env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new(); we.environment = env; add_child(we)
	var sun := DirectionalLight3D.new(); sun.rotation_degrees = Vector3(-40, -35, 0); sun.light_energy = 1.2; sun.shadow_enabled = true; sun.directional_shadow_max_distance = 200.0; add_child(sun)


## a flat open patch beside a road with parked cars
func _start_spot() -> void:
	var cars: Array = vehicles.cars.cars if vehicles.cars != null else []
	for c in cars:
		for k in 8:
			var a := k * TAU / 8; var x: float = c.x + sin(a) * 9; var z: float = c.z + cos(a) * 9; var g: float = World.height_at(x, z)
			var n: int = World.ground_cell(x, z)
			if World.b_of(n) >= 0 or World.flags[n] & 1: continue
			if absf(World.height_at(x + 4, z) - g) < 0.25 and absf(World.height_at(x, z + 4) - g) < 0.25:
				pos = Vector3(x, g, z); yaw = atan2(c.x - x, c.z - z) + 0.9; return
	pos = Vector3(-300, World.height_at(-300, 150), 150)


func _player() -> Dictionary:
	var dir := Vector3(sin(yaw) * cos(pitch), sin(pitch), cos(yaw) * cos(pitch))
	var eye := pos + Vector3(0, 1.6, 0)
	return {"x": pos.x, "y": pos.y, "z": pos.z, "yaw": yaw, "crouch": false, "cam": {"pos": cam.global_position if cam else eye, "dir": dir, "eye": eye}, "hands": TOOLS[tool][1], "node": World.node_at(pos.x, pos.z, pos.y)}


func _hud() -> void:
	var layer := CanvasLayer.new(); add_child(layer)
	hud = Label.new(); hud.position = Vector2(0, 0); hud.set_anchors_preset(Control.PRESET_CENTER_BOTTOM)
	hud.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER; hud.add_theme_font_size_override("font_size", 20)
	hud.add_theme_color_override("font_outline_color", Color.BLACK); hud.add_theme_constant_override("outline_size", 6)
	hud.size = Vector2(1100, 160); hud.position = Vector2(-550, -230); layer.add_child(hud)
	tips = Label.new(); tips.position = Vector2(16, 12); tips.add_theme_font_size_override("font_size", 15)
	tips.add_theme_color_override("font_outline_color", Color.BLACK); tips.add_theme_constant_override("outline_size", 5); layer.add_child(tips)
	var cross := Label.new(); cross.text = "+"; cross.set_anchors_preset(Control.PRESET_CENTER); cross.add_theme_font_size_override("font_size", 22); cross.position = Vector2(-6, -16); layer.add_child(cross)


func _unhandled_input(e: InputEvent) -> void:
	if e is InputEventMouseButton and e.pressed and Input.mouse_mode != Input.MOUSE_MODE_CAPTURED: Input.mouse_mode = Input.MOUSE_MODE_CAPTURED; return
	if e.is_action_pressed("pause"): Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	if e is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		yaw -= e.relative.x * 0.0025; pitch = clampf(pitch - e.relative.y * 0.0025, -1.45, 1.45)
	for i in 3:
		if e.is_action_pressed("slot_%d" % (i + 1)): tool = i; _toasts.append([TOOLS[i][0], 1.5])
	if e.is_action_pressed("view"): first = not first
	if e.is_action_pressed("fire") and not building.play.busy() and building.bp.def == null: # what the player module's hooks will do
		if tool == 1: building.strike()
		elif tool == 2: building.hammer_blow()


func _process(dt: float) -> void:
	_walk(dt)
	var d := Vector3(sin(yaw) * cos(pitch), sin(pitch), cos(yaw) * cos(pitch))
	var eye := pos + Vector3(0, 1.6, 0)
	if first: cam.global_position = eye
	else:
		var right := Vector3(-cos(yaw), 0, sin(yaw)); var back: float = 2.6 + building.play.load * 0.8
		var want: Vector3 = eye - d * back + right * 0.55 + Vector3(0, 0.15, 0)
		var f: float = World.raycast(eye.x, eye.y, eye.z, want.x, want.y, want.z)
		cam.global_position = eye.lerp(want, maxf(0.1, f - 0.05))
	cam.look_at(cam.global_position + d)
	_draw_hud(dt)
	if _demo: _run_demo()


func _walk(dt: float) -> void:
	var f := Input.get_action_strength("forward") - Input.get_action_strength("back")
	var s := Input.get_action_strength("right") - Input.get_action_strength("left")
	var speed: float = (5.6 if Input.is_action_pressed("sprint") else 3.0) * (1.0 - building.play.slow())
	var fw := Vector3(sin(yaw), 0, cos(yaw)); var rt := Vector3(-cos(yaw), 0, sin(yaw))
	var mv := (fw * f + rt * s); if mv.length() > 1: mv = mv.normalized()
	var e := {"x": pos.x, "z": pos.z, "node": World.node_at(pos.x, pos.z, pos.y), "y": pos.y}
	World.move(e, mv.x * speed * dt, mv.z * speed * dt)
	pos.x = e.x; pos.z = e.z
	var g: float = World.ground_at(World.node_at(pos.x, pos.z, pos.y), pos.x, pos.z, pos.y)
	if Input.is_action_just_pressed("jump") and pos.y <= g + 0.05: vy = 4.6
	vy -= 9.81 * dt; pos.y += vy * dt
	if pos.y <= g: pos.y = g; vy = 0.0


func _draw_hud(dt: float) -> void:
	var lines := []
	var cp: Dictionary = building.carry_prompt
	if not cp.is_empty():
		lines.append(cp.what); lines.append(cp.note)
		lines.append("   ".join(cp.keys.map(func(k): return "[%s] %s" % [_key(k[0]), k[1]])))
	elif building.build_plan != null:
		lines.append("%s: %s" % [building.build_plan.name, building.build_plan.reason if building.build_plan.reason else "Fits here"])
		lines.append("[Left mouse] Lay out the plan   [R] Turn   [Wheel] Other blueprints   [B or right mouse] Put away")
	else:
		var t: Dictionary = building.use_target
		if not t.is_empty():
			var verb = t.get("verb")
			lines.append(("[E] %s %s" % [verb, t.name]) if verb != null else str(t.name))
			if str(t.get("detail", "")) != "": lines.append(t.detail)
			var hold := float(t.get("hold", 0))
			if hold > 0 and building._hold > 0: lines.append("|".repeat(int(20 * building._hold / hold)))
	var keep := []
	for q in _toasts:
		q[1] -= dt
		if q[1] > 0: keep.append(q)
	_toasts = keep
	for q in _toasts.slice(-3): lines.append(q[0])
	hud.text = "\n".join(lines)
	tips.text = "Practice yard (no server)   In hand: %s   1 hands, 2 axe, 3 hammer   B blueprints   T camera\nE pick up / use   left mouse place, cut or hammer   R stand or lay   G put down   Delete take apart\nproposal %.1f ms   fps %d" % [TOOLS[tool][0], building.play.cost_ms, Engine.get_frames_per_second()]


static func _key(action: String) -> String:
	return {"fire": "Left mouse", "reload": "R", "slot_next": "Wheel", "drop": "G"}.get(action, action)


## for screenshots: build a little without hands, then save the picture
func _run_demo() -> void:
	_frames += 1
	var play = building.play; var yard = building.yard
	if _frames == 20 and yard != null:
		# a small corner of log wall: carry and place logs through the same calls the keys make
		for i in 14:
			if not play.busy():
				var logs: Array = play.loose.values().filter(func(l): return l.k == "log" and l.q == 4)
				if logs.is_empty(): yard.stock(pos.x, pos.z, yaw); continue
				play.interact({"kind": "timber", "id": logs[0].id, "l": logs[0]})
			var aim := pos + Vector3(sin(yaw), 0, cos(yaw)) * 3.0
			for p in building.rules.pieces.values(): aim = Vector3((p.a[0] + p.b[0]) / 2.0, maxf(p.a[1], p.b[1]) + 0.1, (p.a[2] + p.b[2]) / 2.0)
			var eye := pos + Vector3(0, 1.6, 0); var d := (aim - eye).normalized()
			play.tick = 0; play.update(0.016, {"pos": eye, "dir": d, "eye": eye}, {"x": pos.x, "y": pos.y, "z": pos.z, "yaw": atan2(d.x, d.z)}, true)
			play.t += 1.0; play.put()
		# a campfire and a gate beside it, hammered up, and one plan only half done
		for spec in [["campfire", 3.5, 99], ["gate", -3.5, 99], ["chest", 5.5, 2]]:
			building.start_blueprint(spec[0])
			var at = building.bp.update(pos + Vector3(sin(yaw + 0.9), 0, cos(yaw + 0.9)) * spec[1], {"x": pos.x, "z": pos.z, "yaw": yaw, "node": World.ground_cell(pos.x, pos.z)})
			var m = building.bp.place_message()
			if m.has("t"):
				yard.send(m.t, m.body)
				var id: int = building.bp.structs.keys().max()
				for k in mini(spec[2], 40): yard.send("hammer", {"id": id})
			building.stop_blueprint()
		var l2: Array = play.loose.values().filter(func(l): return l.k == "log")
		if l2.size(): play.interact({"kind": "timber", "id": l2[0].id, "l": l2[0]}) # one on the shoulder, so the ghost shows
		pos -= Vector3(sin(yaw), 0, cos(yaw)) * 3.5; pos.y = World.height_at(pos.x, pos.z); yaw += 0.45; pitch = -0.22
	if _frames == 120 and _shot != "":
		var img := get_viewport().get_texture().get_image(); img.save_png(_shot); print("saved ", _shot); get_tree().quit()
