extends Node3D
## A lit yard to look at the people: survivors doing what players do (standing, walking, running, aiming a rifle and a
## pistol, a blow, crouching, dying) and a horde of zombies shambling, running and attacking. Open
## res://player/characters/demo/people_demo.tscn and press F6. Command line (after --): shot=out.png to save a
## picture after `frames` frames and quit, view=survivors|horde|close|player to pick the camera, horde=N zombies.

var rigs: Array[CharacterRig] = []
var states: Array[Dictionary] = []
var horde: ZombieHorde
var t := 0.0
var frame := 0
var args := {}
var cam: Camera3D


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var kv := a.split("=", true, 1); args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	var env := WorldEnvironment.new(); var e := Environment.new()
	var sky := Sky.new(); var sm := ProceduralSkyMaterial.new(); sm.sky_top_color = Color(0.42, 0.5, 0.6); sm.sky_horizon_color = Color(0.7, 0.72, 0.72); sm.ground_horizon_color = Color(0.4, 0.4, 0.38); sky.sky_material = sm
	e.background_mode = Environment.BG_SKY; e.sky = sky; e.ambient_light_source = Environment.AMBIENT_SOURCE_SKY; e.ambient_light_energy = 0.45
	e.tonemap_mode = Environment.TONE_MAPPER_FILMIC; e.fog_enabled = true; e.fog_density = 0.004; e.fog_light_color = Color(0.66, 0.68, 0.7)
	env.environment = e; add_child(env)
	var sun := DirectionalLight3D.new(); sun.rotation = Vector3(-0.75, -0.6, 0); sun.light_energy = 1.15; sun.shadow_enabled = true; sun.directional_shadow_max_distance = 60.0; add_child(sun)
	var ground := MeshInstance3D.new(); var pm := PlaneMesh.new(); pm.size = Vector2(3000, 3000); var gm := StandardMaterial3D.new(); gm.albedo_color = Color(0.2, 0.21, 0.18); gm.roughness = 1.0; pm.material = gm; ground.mesh = pm; add_child(ground)
	var road := MeshInstance3D.new(); var rm := PlaneMesh.new(); rm.size = Vector2(8, 400); var rmat := StandardMaterial3D.new(); rmat.albedo_color = Color(0.09, 0.09, 0.09); rmat.roughness = 0.9; rm.material = rmat; road.mesh = rm; road.position = Vector3(0, 0.005, 0); add_child(road)
	var poses := [
		{"anim": PlayerMath.ANIM.IDLE, "held": "", "speed": 0.0},
		{"anim": PlayerMath.ANIM.MOVE, "held": "pistol", "speed": 1.5},
		{"anim": PlayerMath.ANIM.MOVE, "held": "rifle", "speed": 4.6},
		{"anim": PlayerMath.ANIM.AIM, "held": "rifle", "speed": 0.0, "aim": true},
		{"anim": PlayerMath.ANIM.AIM, "held": "pistol", "speed": 0.0, "aim": true},
		{"anim": PlayerMath.ANIM.MELEE, "held": "bat", "speed": 0.0},
		{"anim": PlayerMath.ANIM.SNEAK, "held": "knife", "speed": 0.9, "crouch": true},
		{"anim": PlayerMath.ANIM.RELOAD, "held": "rifle", "speed": 0.0},
		{"anim": PlayerMath.ANIM.DEAD, "held": "", "speed": 0.0},
		{"anim": PlayerMath.ANIM.MOVE, "held": "axe", "speed": 1.5, "strafe": true},
	]
	for i in poses.size():
		var r := CharacterRig.new(i * 7 + 3); add_child(r)
		r.position = Vector3(-6.75 + i * 1.5, 0, 0)
		rigs.append(r); states.append(poses[i])
	horde = ZombieHorde.new(); add_child(horde)
	horde.demo(int(args.get("horde", "120")), Vector3(0, 0, 14), args.get("view", "") == "far")
	cam = Camera3D.new(); cam.fov = 55; add_child(cam); cam.current = true
	match args.get("view", "survivors"):
		"horde": cam.position = Vector3(5, 2.2, 3); cam.look_at(Vector3(0, 1.0, 13))
		"close": cam.position = Vector3(float(args.get("cx", "-1.5")), 1.5, -2.6); cam.look_at(Vector3(float(args.get("cx", "-1.5")), 1.1, 0))
		"side": cam.position = Vector3(float(args.get("cx", "-1.5")) + 2.6, 1.4, -1.2); cam.look_at(Vector3(float(args.get("cx", "-1.5")), 1.1, 0))
		"feet": cam.position = Vector3(float(args.get("cx", "-1.5")) + 0.9, 0.5, -0.9); cam.look_at(Vector3(float(args.get("cx", "-1.5")), 0.15, 0))
		"zclose": cam.position = Vector3(1.5, 1.6, 6.5); cam.look_at(Vector3(0, 1.2, 11.5))
		"far": cam.position = Vector3(20, 9, 215); cam.look_at(Vector3(40, 0, 330)); cam.far = 1500.0; e.fog_density = 0.0015
		"player": cam.position = Vector3(-6.0, 2.2, -3.2); cam.look_at(Vector3(-6.75, 1.3, 0))
		_: cam.position = Vector3(0, 1.9, -7.5); cam.look_at(Vector3(0, 1.0, 0))


func _process(dt: float) -> void:
	t += dt; frame += 1
	for i in rigs.size():
		var s: Dictionary = states[i].duplicate()
		var yaw := PI   # face the camera (forward is +z for yaw 0)
		var mv := yaw
		if s.get("strafe", false): mv = yaw + PI / 2
		s.yaw = yaw; s.move_yaw = mv; s.pitch = 0.0
		rigs[i].update_pose(dt, s)
	if args.has("dbg") and frame == 10:
		for i in [3, 4]:
			var r := rigs[i]
			print(i, " barrel world ", r.hand_item().global_transform.basis * Vector3(0, 0, -1), " at ", r.hand_item().global_position, " rig at ", r.global_position, " body basis z ", r.skinned.global_transform.basis.z)
	if args.has("shot") and frame >= int(args.get("frames", "40")):
		var img := get_viewport().get_texture().get_image()
		img.save_png(args.shot)
		get_tree().quit()
