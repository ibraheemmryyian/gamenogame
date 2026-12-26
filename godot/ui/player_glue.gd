class_name PlayerGlue
## Connects the player module's signals (godot/player/player_controller.gd on claude/z1-godot-player) to the HUD
## and the sound engine, the way client/src/main.js wires its player to the web HUD and audio:
##   PlayerGlue.connect_player(controller, hud)
## Only signals the controller actually has are connected, so this works before and after the modules meet.

const MOVES := ["", "sneak", "walk", "run"]


static func connect_player(c: Object, hud: Hud = null) -> void:
	var audio: Node = Engine.get_main_loop().root.get_node_or_null("GameAudio") if Engine.get_main_loop() is SceneTree else null
	var noise: Dictionary = UiLogic.data().get("noise", {})
	var mine := func(k: String) -> void:
		if hud: hud.heard({"k": k, "r": float(noise.get(k, 10))}, {}, true)
	_on(c, "fired", func(item: String, origin: Vector3, dir: Vector3, hit: Vector3, what: String) -> void:
		var d := UiLogic.item(item); var k := str(d.get("noise", item))
		var meta = c.get("hands").get("meta") if c.get("hands") != null else null
		if meta is Dictionary and meta.get("sup", false) and k in ["pistol", "rifle"]: k += "_suppressed"
		if audio:
			audio.shot(k)
			if what == "wall": audio.impact(hit, dir)
			audio.shell(item, origin)
		mine.call(k))
	_on(c, "swung", func(item: String) -> void:
		if audio: audio.swing(UiLogic.item(item))
		mine.call("melee"))
	_on(c, "thrown", func(_item: String) -> void:
		if audio: audio.own("swing_mid", 0.4))
	_on(c, "footstep", func(mv: int, at: Vector3) -> void:
		if audio: audio.step(mv, "", at)
		if mv > 0 and mv < 4: mine.call(MOVES[mv]))
	_on(c, "landed", func(_speed: float) -> void:
		if audio: audio.own("land", 0.5)
		mine.call("land"))
	_on(c, "jumped", func(kind: String) -> void:
		if audio and kind != "" and kind != "jump": audio.own("vault", 0.5))
	_on(c, "dry_fire", func(_item: String) -> void:
		if audio: audio.own("dry", 0.5))
	_on(c, "reload_started", func(item: String) -> void:
		if audio: audio.own("bolt" if item == "rifle" else "reload", 0.6))
	_on(c, "hit_marker", func(head: bool, kill: bool, melee: bool) -> void:
		if hud: hud.hitmark(head, kill)
		if audio:
			audio.hit_confirm(kill)
			if melee: audio.own("smack", 0.6))
	_on(c, "hurt", func(dmg: float, from_dir: Vector2) -> void:
		var motor = c.get("motor"); var yaw := float(motor.get("yaw")) if motor != null else 0.0
		if hud: hud.hurt(yaw, from_dir.x, from_dir.y, dmg)
		if audio: audio.own("hurt", 0.55))
	_on(c, "notice", func(text: String) -> void:
		if hud: hud.toast(text))
	_on(c, "view_changed", func(view: String) -> void:
		var gs: Node = Engine.get_main_loop().root.get_node_or_null("GameSettings")
		if gs: gs.set_value("view", view))


static func _on(c: Object, sig: String, f: Callable) -> void:
	if c.has_signal(sig) and not c.is_connected(sig, f): c.connect(sig, f)
