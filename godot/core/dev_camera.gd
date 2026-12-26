extends Camera3D
## Free-flying camera for looking at the world before player/ provides a camera, and for automated screenshots.
## WASD, mouse (click to grab), Shift faster, E/Q up and down, Esc frees the mouse.

var yaw := 0.0
var pitch := 0.0
var _shot := ""
var _frames := 0
var _shot_after := 90


func _ready() -> void:
	far = 8000.0; near = 0.1; fov = 70.0; current = true
	var start := Vector3(-560, 0, -540); start.y = World.height_at(start.x, start.z) + 6.0
	position = start; look(Vector3(40, 20, 0))
	for a in OS.get_cmdline_user_args():
		if a.begins_with("shot="): _shot = a.substr(5)
		elif a.begins_with("pos="): var p := a.substr(4).split_floats(","); position = Vector3(p[0], p[1], p[2])
		elif a.begins_with("look="): var l := a.substr(5).split_floats(","); look(Vector3(l[0], l[1], l[2]))
		elif a.begins_with("frames="): _shot_after = int(a.substr(7))


func look(p: Vector3) -> void:
	var d := (p - position).normalized(); yaw = atan2(-d.x, -d.z); pitch = asin(clampf(d.y, -1, 1)); rotation = Vector3(pitch, yaw, 0)


func _unhandled_input(e: InputEvent) -> void:
	if e is InputEventMouseButton and e.pressed: Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
	elif e.is_action_pressed("pause"): Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	elif e is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		yaw -= e.relative.x * 0.0022; pitch = clampf(pitch - e.relative.y * 0.0022, -1.5, 1.5); rotation = Vector3(pitch, yaw, 0)


func _process(dt: float) -> void:
	var f := -global_transform.basis.z; var r := global_transform.basis.x; var mv := Vector3.ZERO
	if Input.is_action_pressed("forward"): mv += f
	if Input.is_action_pressed("back"): mv -= f
	if Input.is_action_pressed("right"): mv += r
	if Input.is_action_pressed("left"): mv -= r
	if Input.is_action_pressed("interact") or Input.is_action_pressed("jump"): mv.y += 1.0
	if Input.is_action_pressed("shoulder"): mv.y -= 1.0
	var speed := 160.0 if Input.is_action_pressed("sprint") else 40.0
	if mv.length() > 0.0: position += mv.normalized() * speed * dt
	position.y = maxf(position.y, World.height_at(position.x, position.z) + 1.0)
	if _shot != "":
		_frames += 1
		if _frames == _shot_after:
			get_viewport().get_texture().get_image().save_png(_shot)
			print("shot saved: %s  %.1f ms/frame  %d draw calls  %.2fM triangles" % [_shot, 1000.0 / maxf(1.0, Engine.get_frames_per_second()),
				RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME), RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_PRIMITIVES_IN_FRAME) / 1e6])
			get_tree().quit()
