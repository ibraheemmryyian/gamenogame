extends Node
## Joins the modules into one game, the way client/src/main.js does in the web build: HUD, menus and sound follow the
## local player and the server's messages; axe blows and hammering go to the building code first. Added by main.gd.

var player: Node3D = null
var building: Node = null
var hud = null
var menus = null
var _yaw := 0.0


func _ready() -> void:
	player = Game.local_player
	building = get_tree().get_first_node_in_group("building")
	var ui := get_parent().get_node_or_null("UI")
	var hud_script = load("res://ui/hud.gd") if ResourceLoader.exists("res://ui/hud.gd") else null
	if ui != null and hud_script != null:
		hud = hud_script.new(); ui.add_child(hud)
		hud.chat_done.connect(func(t: String): if t != "": Net.send("chat", {text = t}))
		var menus_script = load("res://ui/menus.gd")
		if menus_script != null:
			menus = menus_script.new(); ui.add_child(menus)
			menus.show_title(false)
			menus.resume_pressed.connect(func(): menus.close_all(); Input.mouse_mode = Input.MOUSE_MODE_CAPTURED)
			menus.quit_pressed.connect(func(): get_tree().quit())
			menus.respawn_pressed.connect(func(at: String): Net.send("respawn", {at = at}); menus.hide_death())
		if player != null and ResourceLoader.exists("res://ui/player_glue.gd"):
			load("res://ui/player_glue.gd").connect_player(player, hud)
	if player != null and player.has_signal("swung"): player.swung.connect(_on_swung)
	Net.message.connect(_on_message)
	Net.status.connect(func(s: String, info: Dictionary): if hud: hud.toast("Connection lost, trying again" if s == "lost" else "Connected" if s == "joined" else "Connecting to %s" % info.get("url", ""), "warn" if s == "lost" else ""))


## a blow with a hammer lands on what the building code has in view
func _on_swung(item: String) -> void:
	if building == null or not building.has_method("hammer_blow"): return
	var d: Dictionary = player.hands.def() if player.get("hands") != null else {}
	if d.get("hammer", false) or item == "hammer": building.hammer_blow()


## the player's Net stand-in: an axe blow that the building code takes (a log, a stranger's timber) is not sent as melee
func intercept(t: String, body: Dictionary) -> bool:
	if t == "melee" and building != null and building.has_method("strike") and player != null and player.get("hands") != null:
		if player.hands.def().get("chop", false) and building.strike(): return true
	return Net.send(t, body)


func _on_message(t: String, m: Dictionary) -> void:
	if hud == null: return
	match t:
		"toast": hud.toast(str(m.get("text", "")), str(m.get("tone", "")))
		"chat": hud.say(str(m.get("from", "")), str(m.get("text", "")))
		"sound":
			var me := {"x": player.global_position.x, "z": player.global_position.z} if player else {}
			hud.heard(m, me, int(m.get("by", 0)) == Game.my_id)
			if has_node("/root/GameAudio"): get_node("/root/GameAudio").sound(m, Game.my_id)
		"hurt": hud.hurt(_yaw, float(m.get("dx", 0)), float(m.get("dz", 0)), float(m.get("dmg", 0)))
		"dead":
			if menus: menus.show_death(m); Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
		"spawned":
			if menus: menus.hide_death()


func _unhandled_input(e: InputEvent) -> void:
	if menus == null: return
	if e.is_action_pressed("pause"):
		if menus.top(): menus.close_all(); Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
		else: menus.open_pause(); Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
		get_viewport().set_input_as_handled()
	elif e.is_action_pressed("chat") and hud: hud.open_chat(true); get_viewport().set_input_as_handled()


func _process(dt: float) -> void:
	if player == null or hud == null: return
	var motor = player.get("motor"); var hands = player.get("hands")
	_yaw = float(motor.yaw) if motor != null else 0.0
	var cam := get_viewport().get_camera_3d()
	var target = building.get("use_target") if building != null else null
	var item = hands.item if hands != null else null
	if item == "": item = null
	hud.update_view(dt, {"you": Game.you, "yaw": _yaw, "item": item, "meta": hands.get("meta") if hands != null else {}, "ammo": int(player.get("ammo")),
		"aim": bool(motor.aim) if motor != null else false, "pxPerRad": get_viewport().get_visible_rect().size.y / 2.0 / tan(deg_to_rad((cam.fov if cam else 70.0) / 2.0)),
		"target": target if target is Dictionary and not target.is_empty() else null, "net": "" if Net.joined else "Offline"})
	if has_node("/root/GameAudio") and cam != null:
		var au := get_node("/root/GameAudio")
		au.listener(cam.global_position, cam.global_rotation.y, -cam.global_rotation.x)
		au.update(dt, {"hour": Game.hour, "rain": 0.0, "stamina": float(Game.you.get("stamina", 100)), "hp": float(Game.you.get("hp", 100)), "dead": float(Game.you.get("hp", 100)) <= 0.0, "tension": 0.0, "agit": 0.0, "zeds": []})
