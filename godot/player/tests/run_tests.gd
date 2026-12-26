extends SceneTree
## Headless tests for the player module. Run from the repository root:
##   godot --headless --path godot -s res://player/tests/run_tests.gd
## Exit code 0 when everything passes. The cases mirror test/client.test.js and test/combat-feel.test.js,
## so the Godot player keeps the web client's numbers.

var failed := 0
var passed := 0
var _name := ""


func _initialize() -> void:
	_run()


func _run() -> void:
	await process_frame
	var cases := [
		"test_speeds", "test_jump", "test_hidden_tab", "test_soft_correction", "test_look", "test_weapons",
		"test_aim_point", "test_first_person_camera", "test_third_person_camera", "test_box_walls",
		"test_heightfield", "test_melee_aim", "test_controller_scene", "test_rig_and_items", "test_offline_server",
	]
	for c in cases:
		_name = c
		call(c)
	print("\nplayer tests: %d passed, %d failed" % [passed, failed])
	quit(1 if failed else 0)


func ok(cond: bool, msg := "") -> void:
	if cond:
		passed += 1
	else:
		failed += 1
		printerr("FAIL %s: %s" % [_name, msg])


func near(a: float, b: float, tol: float, msg := "") -> void:
	ok(absf(a - b) <= tol, "%s (%f vs %f)" % [msg, a, b])


const GO := {"mx": 0.0, "mz": 1.0, "sprint": false, "stamina": 100.0}


func test_speeds() -> void:
	var MV := PlayerMath.MV
	for c in [[GO, false, 3.0, MV.WALK], [GO.merged({"sprint": true}, true), false, 5.6, MV.RUN], [GO, true, 1.5, MV.SNEAK]]:
		var p := PlayerMotor.new()
		p.crouch = c[1]
		var mx := 0.0
		for i in 90:
			p.step(1.0 / 60, c[0]); mx = maxf(mx, p.speed)
		var want: float = c[2]
		ok(absf(p.speed - want) < want * 0.12, "speed %f vs %f" % [p.speed, want])
		ok(mx <= want + 1e-4, "never faster than the table")
		ok(p.mv == c[3], "movement state %d" % p.mv)
	var b := PlayerMotor.new()
	for i in 90: b.step(1.0 / 60, {"mx": 0.0, "mz": -1.0, "stamina": 100.0})
	near(b.speed, 3.0 * 0.8, 0.2, "walking backwards is slower")
	var a := PlayerMotor.new()
	for i in 90: a.step(1.0 / 60, GO.merged({"aim": true, "sprint": true}, true))
	near(a.speed, 3.0 * 0.62, 0.2, "aiming walks slowly and does not sprint")


func test_jump() -> void:
	var p := PlayerMotor.new()
	ok(p.jump() == "jump")
	var top := 0.0
	for i in 60:
		p.step(1.0 / 60, {"mx": 0.0, "mz": 0.0, "stamina": 100.0}); top = maxf(top, p.y)
	ok(top > 0.5 and top < 1.1, "jump height %f" % top)
	ok(p.grounded, "landed")
	p.crouch = true
	ok(p.jump() == "stand" and not p.crouch, "space stands up from a crouch")


func test_hidden_tab() -> void:
	var p := PlayerMotor.new()
	for i in 30: p.step(1.0 / 60, GO)
	var x := p.x; var z := p.z
	p.step(30.0, GO)
	ok(Vector2(p.x - x, p.z - z).length() < 0.7, "a long frame is cut to 0.1 s")


func test_soft_correction() -> void:
	var p := PlayerMotor.new()
	var rx := p.x + p.off.x
	p.place(p.x + 1, p.y, p.z, false)
	near(p.x + p.off.x, rx, 1e-6, "a small correction keeps the drawn position")
	for i in 10: p.camera(0.1)
	ok(absf(p.off.x) < 0.05, "and glides away")
	p.place(p.x + 50, p.y, p.z, false)
	ok(p.off.x == 0.0, "a big one cuts")


func test_look() -> void:
	var p := PlayerMotor.new()
	var y0 := p.yaw
	p.look(100, 0, 1, false)
	ok(PlayerMath.wrap_angle(p.yaw - y0) < 0.0, "mouse right lowers yaw, as on the web client (yaw counts towards +x)")
	var f0 := PlayerMath.forward(y0); var f1 := PlayerMath.forward(p.yaw)
	var r0 := PlayerMath.right_of(y0)
	ok((f1 - f0).dot(r0) > 0.0, "and turns the view to the right")
	var r := PlayerMath.right_of(PI / 2)
	ok(absf(r.x) < 1e-9 and absf(r.y - 1.0) < 1e-9, "facing east, right is south (+z)")
	p.look(0, -10000, 1, false)
	near(p.pitch, 1.3, 1e-6, "pitch is limited")


func test_weapons() -> void:
	var h := Hands.new()
	var inv := [["carbine", 1, {"mag": 30}], ["beans", 1]]
	h.equip(0, inv); h.cool = 0.0
	var o := {"fire": true, "pressed": false, "ammo": 30, "reserve": 30, "stamina": 100.0}
	var shots := 0
	for i in 60:
		for e in h.update(1.0 / 60, o.merged({"pressed": i == 0}, true)):
			if e.k == "shot": shots += 1
	ok(shots >= 10 and shots <= 12, "%d rounds in 1 s at 680 rpm" % shots)
	ok(h.toggle_mode() == "Single shots")
	shots = 0
	for i in 60: shots += h.update(1.0 / 60, o.merged({"pressed": i == 0}, true)).size()
	ok(shots <= 1, "single shots: one per press")
	ok(h.update(1, o.merged({"pressed": true, "ammo": 0}, true))[0].k == "reload", "empty magazine asks for a reload")
	ok(h.reload(0, 30) and not h.reload(0, 30), "one reload at a time")
	h.equip(1, inv); h.cool = 0.0
	var used := 0
	for i in 90:
		for e in h.update(1.0 / 60, o):
			if e.k == "use": used += 1
	ok(used == 1, "eating takes 1.2 s")
	h.equip(-1, inv); h.cool = 0.0
	var m := h.update(1.0 / 60, o)
	ok(m.size() == 1 and m[0].k == "melee" and is_equal_approx(float(m[0].def.reach), 1.4), "bare fists punch")
	h.cool = 0.0
	ok(h.update(1.0 / 60, o.merged({"stamina": 1.0}, true)).is_empty(), "too tired to swing")
	h.equip(0, inv); h.cool = 0.0
	ok(h.update(1.0 / 60, o.merged({"pressed": true, "run": true}, true)).is_empty(), "no shooting while sprinting")


func test_aim_point() -> void:
	var p := PlayerMotor.new()
	for i in 60: p.camera(1.0 / 60)
	var c := p.camera(1.0 / 60)
	var t := 9.0
	var body := {"x": c.pos.x + c.dir.x * t, "z": c.pos.z + c.dir.z * t, "y": p.y, "h": 1.8, "r": 0.4}
	var a := PlayerMath.aim_point(p.world, c, [body])
	ok(a.hit == body, "converges on the body under the crosshair")
	var off := body.duplicate(); off.x += 2.0
	ok(PlayerMath.aim_point(p.world, c, [off]).hit == null, "misses a body to the side")


func test_first_person_camera() -> void:
	var w := HeightfieldPlayerWorld.new()
	w.boxes.append({"min": Vector3(-5, -10, 0.45), "max": Vector3(5, 10, 3)})
	var p := PlayerMotor.new(w)
	p.view = "first"
	for i in 30:
		var c := p.camera(1.0 / 60)
		ok(c.first_person, "first person")
		ok(Vector2(c.pos.x - p.x, c.pos.z - p.z).length() < 0.2, "within the head")
		ok(c.pos.z < 0.45, "never through the wall in front")
	var ys := []
	for i in 90:
		p.step(1.0 / 60, {"mx": 1.0, "mz": 0.0, "stamina": 100.0})
		ys.append(p.camera(1.0 / 60).pos.y - p.y - p.eye)
	ok(ys.max() - ys.min() > 0.01 and ys.max() - ys.min() < 0.1, "the head bobs a little while walking")


func test_third_person_camera() -> void:
	var p := PlayerMotor.new()
	p.yaw = 0.0; p.pitch = 0.0
	var c := {}
	for i in 120: c = p.camera(1.0 / 60)
	ok(c.view == "third" and not c.first_person)
	near(Vector2(c.pos.x, c.pos.z).length(), sqrt(0.48 * 0.48 + 2.7 * 2.7), 0.05, "over the right shoulder, 2.7 m back")
	ok(c.pos.x < 0.0, "right shoulder: facing +z, right is -x")
	p.shoulder = -1.0
	for i in 120: c = p.camera(1.0 / 60)
	ok(c.pos.x > 0.0, "Q swaps the shoulder")
	p.aim = true
	for i in 120: c = p.camera(1.0 / 60, {"fov": 70.0, "zoom": 20.0})
	near(c.fov, 50.0, 0.05, "aiming zooms")
	# a wall behind: the camera comes in front of it
	var w := HeightfieldPlayerWorld.new()
	w.boxes.append({"min": Vector3(-5, -10, -3), "max": Vector3(5, 10, -1.2)})
	var q := PlayerMotor.new(w)
	for i in 120: c = q.camera(1.0 / 60)
	ok(c.pos.z > -1.2, "the camera stops short of a wall behind (%f)" % c.pos.z)


func test_box_walls() -> void:
	var w := HeightfieldPlayerWorld.new()
	w.boxes.append({"min": Vector3(-5, -10, 2), "max": Vector3(5, 3, 6)})
	var p := PlayerMotor.new(w)
	for i in 180: p.step(1.0 / 60, GO.merged({"sprint": true}, true))
	ok(p.z < 2.0 - 0.3 and p.z > 1.0, "stopped at the wall (%f)" % p.z)
	ok(p.speed < 0.05, "and does not push into it")
	p.yaw = 0.3
	var x0 := p.x
	for i in 60: p.step(1.0 / 60, GO)
	ok(p.x > x0 + 0.5, "slides along it at an angle")


func test_heightfield() -> void:
	var w := HeightfieldPlayerWorld.new()
	w.tn = 3; w.grid = 4.0; w.half = 4.0
	w.H = PackedFloat32Array([0, 0, 0, 1, 1, 1, 2, 2, 2]) # rises 1 m per 4 m towards +z
	near(w.height_at(0, 0), 1.0, 1e-5, "bilinear lookup")
	near(w.height_at(0, 2), 1.5, 1e-5)
	var p := PlayerMotor.new(w)
	p.place(0, 0, -2)
	near(p.y, 0.5, 1e-4, "placed on the slope")
	for i in 30:
		p.step(1.0 / 60, GO); ok(p.grounded, "stays on the ground walking uphill")
	near(p.y, w.height_at(p.x, p.z), 1e-4, "feet on the terrain")
	near(w.raycast(Vector3(0, 0.5, -3.9), Vector3(0, 0.5, 3.9)), 0.2436, 0.005, "the ray meets the rising ground")


func test_melee_aim() -> void:
	var c := PlayerController.melee_yaw_for(Vector3.ZERO, 0.0, {"hit": {"x": 1.0, "z": 1.0}}, 1.7)
	near(c, PI / 4, 1e-5, "a blow goes at the body under the crosshair")
	near(PlayerController.melee_yaw_for(Vector3.ZERO, 0.3, {"hit": {"x": 5.0, "z": 5.0}}, 1.7), 0.3, 1e-6, "out of reach: straight ahead")
	near(PlayerController.melee_yaw_for(Vector3.ZERO, 0.3, {"hit": null}, 1.7), 0.3, 1e-6, "nothing there: straight ahead")


func test_controller_scene() -> void:
	var root := Node3D.new()
	get_root().add_child(root)
	var net := OfflineServer.new()
	var pc: PlayerController = load("res://player/player.tscn").instantiate()
	pc.net = net
	root.add_child(pc)
	net.attach(pc)
	pc.set_inventory([["pistol", 1, {"mag": 15}], ["ammo_9mm", 30], ["bat", 1]], 0)
	ok(pc.hands.item == "pistol", "equipped the pistol")
	pc.input_enabled = false
	pc.simulate(0.2, {"mz": 1.0})
	ok(pc.motor.z > 0.1, "walks forward (%f)" % pc.motor.z)
	ok(net.sent.any(func(m): return m.t == "state"), "sends its state")
	var st: Dictionary = net.sent.filter(func(m): return m.t == "state").back()
	for key in ["x", "y", "z", "yaw", "pitch", "mv", "crouch", "aim", "light", "seq"]:
		ok(st.has(key), "state has %s" % key)
	pc.toggle_view()
	ok(pc.motor.view == "first", "T goes into first person")
	pc.toggle_view()
	ok(pc.motor.view == "third", "and back")
	net.sent.clear()
	pc.hands.cool = 0.0
	pc.simulate(0.05, {"pressed": true, "fire": true})
	var fire: Array = net.sent.filter(func(m): return m.t == "fire")
	ok(fire.size() == 1, "a click fires once")
	if fire.size():
		ok(fire[0].o.size() == 3 and fire[0].d.size() == 3 and fire[0].has("seed"), "fire carries origin, direction and seed")
		ok(absf(Vector3(fire[0].d[0], fire[0].d[1], fire[0].d[2]).length() - 1.0) < 1e-3, "unit direction")
	ok(pc.ammo == 14, "used a round")
	ok(pc.motor.kick_v > 0.0, "recoil kicks the view")
	pc.equip(2)
	net.sent.clear()
	pc.simulate(0.4, {"pressed": true, "fire": true})
	var mel: Array = net.sent.filter(func(m): return m.t == "melee")
	ok(mel.size() >= 1 and mel[0].has("yaw") and mel[0].has("pitch"), "a swing sends melee with yaw and pitch")
	var marks := [0]
	pc.hit_marker.connect(func(_h, _k, _m): marks[0] += 1)
	pc.on_message("hitmark", {"t": "hitmark", "head": true, "kill": false, "melee": false})
	ok(marks[0] == 1, "a hitmark from the server shows")
	root.queue_free()


func test_rig_and_items() -> void:
	for id in ["pistol", "rifle", "carbine", "shotgun", "bow", "knife", "machete", "bat", "crowbar", "axe", "sledge", "hammer", "flashlight", "grenade", "molotov", "noisemaker", "beans", "water", "bandage", "log", ""]:
		var m := HeldItems.make(id)
		if id == "":
			ok(m == null, "empty hands hold nothing")
		else:
			ok(m != null, "a model for %s" % id)
			if m: m.free()
	ok(HeldItems.muzzle(PlayerData.item("rifle")).z < -0.6, "a long gun's muzzle is well ahead of the grip")
	var rig := CharacterRig.new()
	get_root().add_child(rig)
	var st := {"speed": 3.0, "yaw": 0.0, "move_yaw": PI / 2, "pitch": 0.3, "anim": PlayerMath.ANIM.MOVE, "held": "carbine", "crouch": false, "aim": false}
	for i in 30: rig.update_pose(1.0 / 30, st)
	ok(absf(rig.twist) > 0.8, "strafing turns the legs towards the travel (%f)" % rig.twist)
	ok(rig.hand_item() != null, "the carbine is in the right hand")
	st.move_yaw = PI; st.speed = 2.4
	for i in 30: rig.update_pose(1.0 / 30, st)
	ok(rig.back, "walking backwards runs the cycle in reverse")
	ok(absf(rig.twist) < 0.2, "and keeps the legs straight (%f)" % rig.twist)
	st.anim = PlayerMath.ANIM.DEAD
	for i in 60: rig.update_pose(1.0 / 30, st)
	ok(rig.rotation.x != 0.0 or rig.body.rotation.x != 0.0, "the dead fall over")
	rig.queue_free()


func test_offline_server() -> void:
	var s := OfflineServer.new()
	var dummy := {"id": 7, "x": 0.0, "y": 0.0, "z": 10.0, "crouch": false}
	s.dummies = [dummy]
	var got := []
	s.message.connect(func(t, m): got.append(m))
	s.send("fire", {"o": [0.0, 1.62, 0.0], "d": [0.0, -0.042, 1.0], "seed": 1})
	ok(got.size() >= 1 and got[0].t == "hitmark" and not got[0].head, "a chest shot marks a hit, not a headshot")
	got.clear()
	var dy := (1.78 - 0.1 - 1.62) / 10.0
	s.send("fire", {"o": [0.0, 1.62, 0.0], "d": [0.0, dy, 1.0], "seed": 1})
	ok(got.size() >= 1 and got[0].head, "the top of the head is a headshot, by the server's rule")
	got.clear()
	s.send("melee", {"yaw": 0.0, "pitch": 0.0})
	ok(got.is_empty(), "out of melee reach")
	dummy.z = 1.2; dummy.hp = 100.0
	s.send("melee", {"yaw": 0.0, "pitch": 0.0})
	ok(got.size() >= 1 and got[0].t == "hitmark" and got[0].melee, "a blow in reach marks a melee hit")
