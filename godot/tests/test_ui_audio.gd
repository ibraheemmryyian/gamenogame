extends SceneTree
## Headless checks for the HUD, menus, settings and audio. Run from the repository root:
##   godot --headless --path godot --script res://tests/test_ui_audio.gd
## Exits 0 when everything passes, 1 otherwise, and prints one line per check.

var failed := 0
var passed := 0


func ok(cond: bool, what: String) -> void:
	if cond: passed += 1
	else: failed += 1; printerr("FAIL: ", what)


func near(a: float, b: float, what: String, eps := 1e-6) -> void:
	ok(absf(a - b) <= eps, "%s: %s vs %s" % [what, a, b])


func _initialize() -> void:
	await process_frame
	await _run()
	print("ui/audio tests: %d passed, %d failed" % [passed, failed])
	quit(1 if failed else 0)


func _autoload(name: String, path: String) -> Node:
	var n := root.get_node_or_null(name)
	if n: return n
	n = load(path).new(); n.name = name; root.add_child(n)
	return n


func _run() -> void:
	_logic_matches_web()
	var gs := _autoload("GameSettings", "res://ui/game_settings.gd")
	var au := _autoload("GameAudio", "res://audio/game_audio.gd")
	await process_frame
	_settings(gs)
	_bank(au.bank)
	await _audio(au)
	await _hud()
	await _menus(gs)


# ---- the port answers exactly what client/src/ui/logic.js answers (cases written by tools/export-ui-data.mjs)
func _logic_matches_web() -> void:
	var c = JSON.parse_string(FileAccess.get_file_as_string("res://tests/logic_cases.json"))
	ok(c is Dictionary, "logic_cases.json loads")
	if not (c is Dictionary): return
	for e in c.bearing: near(UiLogic.bearing(e[0]), e[1], "bearing(%s)" % e[0], 1e-9)
	for e in c.turn: near(UiLogic.turn(e[0], e[1]), e[2], "turn(%s, %s)" % [e[0], e[1]], 1e-9)
	for e in c.bearingTo: near(UiLogic.bearing_to(e[0], e[1], e[2], e[3]), e[4], "bearingTo", 1e-9)
	for e in c.stripPos: near(UiLogic.strip_pos(e[0]), e[1], "stripPos(%s)" % e[0], 1e-12)
	for e in c.roughly: ok(UiLogic.roughly(e[0]) == e[1], "roughly(%s) = %s, got %s" % [e[0], e[1], UiLogic.roughly(e[0])])
	for e in c.clock: ok(UiLogic.clock(e[0]) == e[1], "clock(%s)" % e[0])
	for e in c.compassName: ok(UiLogic.compass_name(e[0]) == e[1], "compassName(%s)" % e[0])
	for e in c.threat:
		var t := UiLogic.threat_level(e[0]); near(t.v, e[1].v, "threat v", 1e-9); ok(t.word == e[1].word and t.i == int(e[1].i), "threat word for %s" % [e[0]])
	for e in c.vitals:
		var ids := UiLogic.vitals(e[0]).map(func(q): return q.id); ok(ids == e[1], "vitals %s -> %s, got %s" % [e[0], e[1], ids])
	for e in c.moves:
		var got = UiLogic.move_item(c.inv, int(e[0]), int(e[1]), e[2])
		ok(_norm(got) == _norm(e[3]), "move %s->%s n=%s: want %s got %s" % [e[0], e[1], e[2], JSON.stringify(e[3]), JSON.stringify(got)])
	near(UiLogic.weight_of(c.inv), c.weight, "weight of the test pack", 1e-9)
	for e in c.prompts: ok(UiLogic.prompt_text(e[0], e[1]) == e[2], "prompt '%s' '%s' -> '%s', got '%s'" % [e[0], e[1], e[2], UiLogic.prompt_text(e[0], e[1])])
	ok(UiLogic.key_label("KeyW") == "W" and UiLogic.key_label("ShiftLeft") == "Shift" and UiLogic.key_label("Digit3") == "3", "key labels")
	ok(UiLogic.item("rifle").get("name") == "Bolt Rifle 7.62", "items table loads")


## numbers compared as numbers: GDScript keeps ints, JSON gives floats
func _norm(v) -> String:
	return JSON.stringify(JSON.parse_string(JSON.stringify(v)))


func _settings(gs: Node) -> void:
	gs.reset_all()
	ok(gs.get_value("fov") == 70.0 and gs.get_value("view") == "third" and gs.get_value("quality") == "high", "web defaults kept")
	gs.set_value("quality", "low")
	ok(gs.get_value("shadows") == "low" and not gs.get_value("ssao") and gs.get_value("render_scale") == 0.75, "low picture preset sets its parts")
	gs.set_value("fov", 85)
	ok(typeof(gs.get_value("fov")) == TYPE_FLOAT and gs.get_value("fov") == 85.0, "ints from sliders stored as floats")
	gs.load_settings()
	ok(gs.get_value("fov") == 85.0 and gs.get_value("quality") == "low", "settings survive a reload from disk")
	for k in UiLogic.data().keys: ok(InputMap.has_action(k.action), "input action %s exists" % k.action)
	ok(gs.key_for("forward") == KEY_W and gs.key_for("pack") == KEY_TAB and gs.key_for("chat") == KEY_ENTER, "default keys match the web build")
	ok(InputMap.has_action("fire") and InputMap.has_action("belt_6") and InputMap.has_action("pause"), "mouse, belt and pause actions")
	for a in ["move_forward", "move_back", "move_left", "move_right", "fire_mode", "empty_hands", "swap_shoulder", "toggle_view", "slot_1", "slot_6", "slot_next", "slot_prev"]:
		ok(InputMap.has_action(a), "player module action %s exists" % a)
	ok(gs.key_for("toggle_view") == KEY_T and gs.key_for("move_left") == KEY_A, "player module names on the same keys")
	var lost: String = gs.rebind("forward", KEY_E)
	ok(gs.key_for("forward") == KEY_E and lost == "interact" and gs.key_for("interact") == KEY_NONE, "rebinding takes the key from the action that had it")
	var ev := InputEventKey.new(); ev.physical_keycode = KEY_E; ev.pressed = true
	ok(InputMap.event_is_action(ev, "forward") and not InputMap.event_is_action(ev, "interact"), "rebound key drives the new action")
	ok(InputMap.event_is_action(ev, "move_forward"), "and the player module's name for it")
	gs.reset_keys()
	ok(gs.key_for("forward") == KEY_W and gs.key_for("interact") == KEY_E, "keys go back to defaults (forward %s, interact %s)" % [OS.get_keycode_string(gs.key_for("forward")), OS.get_keycode_string(gs.key_for("interact"))])
	var g: Dictionary = gs.graphics()
	ok(g.has("shadow_size") and g.has("view_distance"), "graphics() for the renderer")
	gs.reset_all()


func _bank(bank: SoundBank) -> void:
	var m := bank.manifest
	ok(not m.is_empty(), "sound manifest loads")
	var names := 0; var files := 0
	for name in m.get("sounds", {}):
		names += 1; files += m.sounds[name].files.size()
		ok(bank.count(name) == m.sounds[name].files.size(), "every variant of %s loads" % name)
		if m.sounds[name].loop:
			var s := bank.pick(name)
			ok((s is AudioStreamOggVorbis and s.loop) or (s is AudioStreamWAV and s.loop_mode == AudioStreamWAV.LOOP_FORWARD), "%s loops" % name)
	ok(names >= 80 and files >= 200, "the whole web sound set is here (%d names, %d files)" % [names, files])
	for n in ["impact_hard", "impact_wood", "impact_metal", "impact_dirt", "ricochet", "whizz", "brass", "shell_case", "swing_light", "swing_mid", "swing_heavy", "smack", "hit_tick", "hit_kill", "gear"]:
		ok(bank.has(n), "combat sound %s from PR #2 is in the bank" % n)
	var last = null; var repeats := 0
	for i in 200:
		var s := bank.pick("step_grass")
		if s == last: repeats += 1
		last = s
	ok(repeats == 0, "pick never plays the same variant twice running")


func _audio(au: Node) -> void:
	for b in ["World", "Duck", "Sfx", "Sfx_Far", "Sfx_Distant", "Sfx_Muffled", "Sfx_Blocked", "Sfx_Wet", "Horde", "Ambience", "Ambience_Indoor", "Music", "UI"]:
		ok(AudioServer.get_bus_index(b) >= 0, "bus %s" % b)
	au.listener(Vector3(0, 1.6, 0), 0.0, 0.0, "")
	var p1: Dictionary = au.path(Vector3(0, 1.6, 10), 30); var p2: Dictionary = au.path(Vector3(0, 1.6, 30), 30); var p3: Dictionary = au.path(Vector3(0, 1.6, 200), 30)
	ok(p1.g > p2.g and p2.g > p3.g, "sound falls off with distance")
	ok(p3.g == 0.0, "a 30 m sound is silent 200 m away")
	ok(au.path(Vector3(0, 1.6, 100), 150).tier == "_Far" and au.path(Vector3(0, 1.6, 200), 300).tier == "_Distant", "far sounds take the far buses")
	# a wall between the listener and the sound muffles it
	var wall := StaticBody3D.new(); var cs := CollisionShape3D.new(); var box := BoxShape3D.new(); box.size = Vector3(10, 10, 0.5); cs.shape = box; wall.add_child(cs)
	root.add_child(wall); wall.global_position = Vector3(0, 1.6, 5)
	await physics_frame; await physics_frame
	var pw: Dictionary = au.path(Vector3(0, 1.6, 10), 30)
	ok(pw.blocked and pw.tier == "_Muffled" and pw.g < p1.g, "a wall muffles a sound behind it")
	wall.free()
	au.silence()
	var before: int = au.stats.played
	var pl = au.play("pistol", Vector3(3, 1.6, 4), {"r": 150})
	ok(pl is AudioStreamPlayer3D and au.stats.played == before + 1, "play() starts a positional voice")
	ok(au.play("pistol", Vector3(0, 1.6, 900), {"r": 30}) == null, "inaudible sounds are skipped")
	for i in 40: au.play("hit", Vector3(randf() * 4, 1.6, randf() * 4), {"r": 30, "gain": 0.3})
	var live := 0
	for c in au.get_children(): if c is AudioStreamPlayer3D and not c.is_queued_for_deletion(): live += 1
	ok(live <= au.MAX_VOICES + 1, "never more than %d voices (%d)" % [au.MAX_VOICES, live])
	au.sound({"k": "car_alarm", "x": 20, "y": 0, "z": 0, "r": 230}, null)
	ok(au._loops.size() == 1, "a car alarm message starts a loop")
	au.sound({"k": "car_alarm", "x": 20.2, "y": 0, "z": 0.1, "r": 230}, null)
	ok(au._loops.size() == 1, "repeat messages keep the same loop going")
	au.sound({"k": "pistol", "x": 1, "y": 0, "z": 1, "r": 150, "by": 7}, 7)
	var zeds := [{"id": 1, "x": 5, "y": 0, "z": 0, "state": 3, "type": 0}, {"id": 2, "x": 40, "y": 0, "z": 0, "state": 1, "type": 0}]
	var h: Dictionary = au.horde(zeds, Vector3.ZERO)
	ok(h.awake == 1 and h.awakeNear == 1 and h.near > 0.7, "horde summary counts the awake")
	for i in 30: au.update(0.05, {"zeds": zeds, "hour": 12.0, "rain": 0.5, "stamina": 10.0, "hp": 20.0, "tension": 0.5, "agit": 0.3})
	ok(au._beds.has("loop:horde_near") and au._beds.has("loop:wind") and au._beds.has("loop:rain") and au._beds.has("loop:dread0"), "horde, weather and dread beds run")
	au.shot("rifle"); au.swing(UiLogic.item("axe")); au.step(3, "concrete"); au.impact(Vector3(2, 0, 2), Vector3.FORWARD, "metal"); au.shell("pistol", Vector3(1, 0, 1), "concrete"); au.use("water"); au.hit_confirm(true)
	ok(true, "own sounds play without errors")
	au.listener(Vector3(0, 1.6, 0), 0.0, 0.0, "hall")
	ok(au.indoor == 1 and au.room == "hall" and au._space == "hall", "indoors the hall answers")
	au.listener(Vector3(0, 1.6, 0), 0.0, 0.0, "")
	au.sound({"k": "explosion", "x": 3, "y": 0, "z": 0, "r": 420}, null)
	ok(au._deaf() < 10000, "a blast close by muffles the world")
	for i in 120: au.update(0.05, {})
	ok(au._deaf() > 15000, "and the ringing clears")
	au.silence()


func _hud() -> void:
	var hud := Hud.new(); root.add_child(hud)
	await process_frame
	var v := {"you": {"loudness": 0, "stamina": 50, "hp": 40, "food": 8, "water": 90, "bleed": 1, "inv": [["pistol", 1, {"mag": 7}], ["bandage", 3], null, ["knife", 1], null, null, ["ammo_9mm", 30]], "slot": 0, "reserve": 30},
		"yaw": 0.0, "threat": {"awakeNear": 12, "agit": 0.2}, "item": "pistol", "meta": {"sup": true}, "ammo": 7, "reloading": false, "mode": "", "spread": 0.01, "pxPerRad": 700, "aim": false,
		"target": {"verb": "Take", "name": "Body of a walker", "detail": "Hold to search"}, "hold": 0.5, "net": "42 ms", "tags": [{"name": "Marta", "a": 1, "x": 300, "y": 200}]}
	hud.update_view(0.016, v)
	ok(hud.held_name.text == "Service Pistol, suppressed", "held item name")
	ok(hud.ammo_num.text == "7" and hud.ammo_res.text == "30" and hud.ammo_row.visible, "ammo and reserve")
	ok(hud.out_label.text.contains("Swarming") and hud.out_label.text.contains("out there"), "threat word")
	ok(hud.vitals_box.get_child_count() == 3, "bleeding, wounded and starving shown (%d)" % hud.vitals_box.get_child_count())
	ok((hud.vitals_box.get_child(0).get_child(0) as Label).text == "Bleeding", "worst first")
	ok(hud.belt.get_child_count() == 6, "six belt cells")
	ok(hud.p_what.text == "Take the body of a walker" and hud.prompt.visible, "use prompt wording")
	ok(hud.net.text == "42 ms" and hud._tag_pool.size() == 1, "net mark and name tags")
	hud.heard({"k": "rifle", "r": 260, "x": 0, "z": 100}, {"x": 0, "z": 0}, false)
	ok(hud.compass.marks.size() == 1 and hud.compass.marks[0].strong, "a far rifle shot marks the compass in red")
	near(hud.compass.marks[0].deg, 180.0, "south is 180", 1e-6)
	hud.heard({"k": "rifle", "r": 260, "x": 1, "z": 101}, {"x": 0, "z": 0}, false)
	ok(hud.compass.marks.size() == 1, "repeats merge into one mark")
	hud.heard({"k": "run", "r": 16}, {"x": 0, "z": 0}, true)
	hud.update_view(0.016, v)
	ok(hud.metres.text == "16", "your own noise shows its metres")
	hud.hitmark(true, false); hud.hurt(0.0, 1.0, 0.0, 30.0)
	ok(hud.marks.hit_t >= 0 and hud.marks.arcs.size() == 1 and hud.flash_v > 0.5, "hit mark, hurt flash and direction arc")
	hud.toast("Running slowly", "bad"); hud.say("Marta", "over here [b]now[/b]")
	ok(hud.notes.get_child_count() == 1 and hud.chat_lines.get_child_count() == 1, "toast and chat line")
	v.item = null; v.target = null; v.plan = {"name": "Log wall", "reason": ""}
	hud.update_view(0.016, v)
	ok(hud.held_name.text == "Bare hands" and not hud.ammo_row.visible and hud.planbar.visible and not hud.prompt.visible, "bare hands and the building plan bar")
	# the player module's signals reach the HUD and the sound engine
	var fake := FakePlayer.new()
	PlayerGlue.connect_player(fake, hud)
	var played: int = root.get_node("GameAudio").stats.played
	fake.fired.emit("rifle", Vector3.ZERO, Vector3.FORWARD, Vector3(0, 0, -20), "wall")
	fake.hit_marker.emit(false, true, false); fake.notice.emit("No 9mm rounds left"); fake.footstep.emit(3, Vector3.ZERO)
	fake.hurt.emit(20.0, Vector2(1, 0)); fake.view_changed.emit("first")
	ok(root.get_node("GameAudio").stats.played > played + 3, "player signals play sounds")
	ok(hud.strip.pulses.size() >= 2 and hud.loud >= 260, "your rifle shot shows 260 m on the strip")
	ok(hud.marks.hit_kill and hud.notes.get_child_count() >= 2, "hit marker and notice reach the HUD")
	ok(root.get_node("GameSettings").get_value("view") == "first", "view change is saved")
	root.get_node("GameSettings").set_value("view", "third")
	hud.queue_free()


func _menus(gs: Node) -> void:
	var m := Menus.new(); root.add_child(m)
	await process_frame
	ok(m.title.visible, "title screen first")
	m.title_progress(0.42); ok(m.title_go.text == "Loading 42%", "loading progress on Play")
	m.title_ready(); ok(not m.title_go.disabled and m.title_go.text == "Play", "Play once loaded")
	var got := [""]
	m.play_pressed.connect(func(n): got[0] = n)
	m.title_name.text = "Ibby"; m._go()
	ok(got[0] == "Ibby" and gs.get_value("name") == "Ibby", "Play sends the name and keeps it")
	m.show_title(false)
	m.open_pause(); ok(m.top() == m.pause, "pause screen")
	m.open_settings(); ok(m.top() == m.settings, "settings over pause")
	ok(m._rows.size() > 40, "settings rows for picture, camera, controls and sound (%d)" % m._rows.size())
	m._show_page("controls")
	m._rebinding = "jump"
	var ev := InputEventKey.new(); ev.physical_keycode = KEY_J; ev.pressed = true
	m._input(ev)
	ok(gs.key_for("jump") == KEY_J and gs.key_for("journal") == KEY_NONE, "rebinding from the settings screen")
	gs.reset_keys()
	m.close_settings(); ok(m.top() == m.pause, "closing settings goes back to pause")
	m.close_all(); ok(m.top() == null, "back to play")
	m.show_death({"days": 2.25, "by": "the dead", "kills": 14}, [{"id": "b1", "name": "bedroll"}])
	var h: Label = m.death_box.get_child(0)
	ok(h.text == "You lasted 2 days and 6 hours", "death headline: %s" % h.text)
	ok((m.death_box.get_child(1) as Label).text == "Killed by the dead. You put down 14 of them first.", "death line")
	ok(m.death_box.get_child(3).get_child_count() == 2, "respawn choices")
	m.queue_free()


class FakePlayer extends Node:
	signal fired(item: String, origin: Vector3, dir: Vector3, hit: Vector3, what: String)
	signal hit_marker(head: bool, kill: bool, melee: bool)
	signal notice(text: String)
	signal footstep(mv: int, at: Vector3)
	signal hurt(dmg: float, from_dir: Vector2)
	signal view_changed(view: String)
