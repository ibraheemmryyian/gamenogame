extends CanvasLayer
## Performance overlay: frames per second, frame time (average and worst of the last two seconds), CPU time per frame,
## draw calls, triangles, video memory and the graphics card. F3 (the "debug" action) shows and hides it; `perf` on the
## command line starts with it shown.

const WINDOW := 120   # frames kept for the averages
var label: Label
var _ms := PackedFloat32Array()
var _i := 0
var _last_us := 0
var _refresh := 0.0


func _ready() -> void:
	layer = 120; visible = false; process_mode = Node.PROCESS_MODE_ALWAYS
	_ms.resize(WINDOW)
	var bg := PanelContainer.new(); bg.position = Vector2(8, 8); bg.mouse_filter = Control.MOUSE_FILTER_IGNORE
	var sb := StyleBoxFlat.new(); sb.bg_color = Color(0, 0, 0, 0.55); sb.set_content_margin_all(8); sb.set_corner_radius_all(4)
	bg.add_theme_stylebox_override("panel", sb)
	label = Label.new(); label.add_theme_font_size_override("font_size", 14); label.add_theme_constant_override("line_spacing", 1)
	label.mouse_filter = Control.MOUSE_FILTER_IGNORE
	bg.add_child(label); add_child(bg)
	_last_us = Time.get_ticks_usec()


func _unhandled_input(e: InputEvent) -> void:
	if InputMap.has_action("debug") and e.is_action_pressed("debug") and not e.is_echo():
		visible = not visible


func _process(_dt: float) -> void:
	var now := Time.get_ticks_usec()
	_ms[_i % WINDOW] = (now - _last_us) / 1000.0; _i += 1; _last_us = now
	if not visible: return
	_refresh -= _dt
	if _refresh > 0.0: return
	_refresh = 0.25
	label.text = text()


## The overlay's text, one fact per line.
func text() -> String:
	var n := mini(_i, WINDOW)
	var sum := 0.0
	var worst := 0.0
	for k in n:
		sum += _ms[k]; worst = maxf(worst, _ms[k])
	var avg := sum / maxf(1, n)
	var rs := RenderingServer
	var lines := [
		"%d fps   %.2f ms avg   %.1f ms worst" % [Engine.get_frames_per_second(), avg, worst],
		"CPU %.2f ms   physics %.2f ms" % [Performance.get_monitor(Performance.TIME_PROCESS) * 1000.0, Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS) * 1000.0],
		"%d draw calls   %.2fM triangles   %d objects" % [rs.get_rendering_info(rs.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME),
			rs.get_rendering_info(rs.RENDERING_INFO_TOTAL_PRIMITIVES_IN_FRAME) / 1e6, rs.get_rendering_info(rs.RENDERING_INFO_TOTAL_OBJECTS_IN_FRAME)],
		"video memory %d MB" % int(rs.get_rendering_info(rs.RENDERING_INFO_VIDEO_MEM_USED) / 1048576),
		"%s   %s" % [rs.get_video_adapter_name(), _render_size()],
	]
	return "\n".join(lines)


func _render_size() -> String:
	var vp := get_viewport()
	var s := Vector2(vp.get_visible_rect().size) * vp.scaling_3d_scale
	return "%dx%d" % [int(s.x), int(s.y)]
