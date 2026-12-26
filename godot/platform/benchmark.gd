extends Node
## The benchmark: a fixed camera flight over the map that is the same on every PC, timing every frame.
## Start the game with `-- offline fly bench` (the "Run benchmark" shortcut in the game folder does this).
## Route: a view over Haven, a full turn on top of the highest hill, down into downtown at street level,
## low through the densest forest, over the lake, and a slow turn high above the whole map.
## Writes z1-benchmark-<date>.txt (a summary to read or send), .json (the same, for tools) and -frames.csv (every frame)
## beside the game's .exe, or in the user folder if that one is read-only, then quits.
## Options after `--`: bench-quick (a short run, for tests), bench-vsync (keep vsync on), bench-out=<folder>, bench-stay (don't quit),
## bench-shots=<folder> (save a picture halfway through each part of the route, to check what it flies through).

signal finished(result: Dictionary)

const WARMUP := 3.0       # seconds before timing starts, while shaders compile and the world streams in
const EYE := 1.7

var keys: Array[Dictionary] = []   # {pos, yaw, pitch, t (seconds from the previous key), seg}
var quick := false
var out_dir := ""
var result: Dictionary = {}
var cam: Camera3D
var _label: Label
var _t := 0.0
var _total := 0.0
var _started := false
var _done := false
var _frame_ms := PackedFloat32Array()
var _frame_seg := PackedInt32Array()
var _frame_calls := PackedInt32Array()
var _frame_prims := PackedInt32Array()
var _segments: Array[String] = []
var _last_us := 0
var _vsync_before := DisplayServer.VSYNC_ENABLED
var _w: Node = null   # the World autoload, looked up at run time so this script also compiles in tests
var _shots_dir := ""
var _shot_at := {}   # part name -> flight time of its picture


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	var args := OS.get_cmdline_user_args()
	quick = args.has("bench-quick")
	for a in args:
		if a.begins_with("bench-out="): out_dir = a.substr(10)
		elif a.begins_with("bench-shots="): _shots_dir = a.substr(12)
	_w = get_node_or_null("/root/World")
	if _w == null or not _w.loaded:
		push_error("Benchmark: the world did not load, so there is nothing to fly over. Run  node tools/export-world.mjs  and build again."); return
	keys = route()
	var span := {}
	for k in keys:
		if not span.has(k.seg): span[k.seg] = [_total, 0.0]
		_total += float(k.t); span[k.seg][1] = _total
	for g in span: _shot_at[g] = (span[g][0] + span[g][1]) * 0.5
	cam = Camera3D.new(); cam.name = "BenchmarkCamera"; cam.far = 8000.0; cam.near = 0.1; cam.fov = 75.0
	var gs := get_node_or_null("/root/GameSettings")
	if gs != null and gs.has_method("get_value") and (gs.get_value("fov") is float or gs.get_value("fov") is int): cam.fov = float(gs.get_value("fov"))
	_place(0.0)
	var ui := CanvasLayer.new(); ui.layer = 121; add_child(ui)
	_label = Label.new(); _label.add_theme_font_size_override("font_size", 18); _label.position = Vector2(8, 0)
	_label.set_anchors_preset(Control.PRESET_BOTTOM_LEFT); _label.position.y = -40; ui.add_child(_label)
	await get_tree().process_frame
	get_tree().root.add_child(cam); cam.current = true
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	_vsync_before = DisplayServer.window_get_vsync_mode()
	if not args.has("bench-vsync"):
		DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED); Engine.max_fps = 0
	var p := get_node_or_null("/root/Platform")
	if p != null and p.get("overlay") != null: p.overlay.visible = true
	_last_us = Time.get_ticks_usec(); _started = true


## The flight as keyframes, computed from the map so a new map gets the same kind of route.
func route() -> Array[Dictionary]:
	var s := 0.2 if quick else 1.0
	var r: Array[Dictionary] = []
	var haven := _site("haven", Vector3(-518, 0, 192))
	var hill := highest_point()
	var town := downtown_line()
	var forest := densest_forest()
	var lake := Vector3(float(_w.meta.get("lake", {}).get("x", -298)), 0, float(_w.meta.get("lake", {}).get("z", 472)))
	# 1. over Haven, looking across the map
	var a := haven + Vector3(-60, 0, -60); a.y = _ground(a) + 45.0
	r.append(_key(a, haven, 0.0, "haven_view"))
	var b := haven + Vector3(40, 0, -20); b.y = _ground(b) + 30.0
	r.append(_key(b, Vector3(0, b.y - 15.0, 0), 8.0 * s, "haven_view"))
	# 2. to the top of the highest hill, then a full slow turn at eye height: the longest view on the map
	var top := hill + Vector3(0, EYE + 0.5, 0)
	r.append(_key(top + Vector3(0, 25, 0), top + Vector3(1, 0, 0), 10.0 * s, "to_hill"))
	for i in range(0, 9):
		var ang := TAU * i / 8.0
		r.append({pos = top, yaw = ang, pitch = -0.04, t = (4.0 if i == 0 else 2.5) * s, seg = "hill_turn"})
	# 3. down into downtown and along its most open street at eye height
	var t0: Vector3 = town[0]; var t1: Vector3 = town[1]
	var above := t0 + (t0 - t1).normalized() * 60.0; above.y = _ground(above) + 70.0
	r.append(_key(above, t0, 10.0 * s, "to_downtown"))
	t0.y = _ground(t0) + EYE + 0.8
	r.append(_key(t0, t1, 6.0 * s, "downtown_street"))
	var steps := 6
	for i in range(1, steps + 1):
		var p := t0.lerp(t1, float(i) / steps); p.y = _ground(p) + EYE + 0.8
		r.append(_key(p, t1 + (t1 - t0).normalized() * 50.0, t0.distance_to(t1) / 9.0 / steps * s, "downtown_street"))
	# 4. low through the densest forest
	var f0 := forest + Vector3(-90, 0, -40); var f1 := forest + Vector3(90, 0, 40)
	var up := t1 + Vector3(0, 60, 0); up.y = _ground(t1) + 60.0
	r.append(_key(up, f0, 6.0 * s, "to_forest"))
	f0.y = _ground(f0) + 3.0
	r.append(_key(f0, f1, 10.0 * s, "to_forest"))
	for i in range(1, 7):
		var p := f0.lerp(f1, i / 6.0); p.y = _ground(p) + 3.0
		r.append(_key(p, f1 + (f1 - f0).normalized() * 40.0, 2.2 * s, "forest"))
	# 5. over the lake
	var l0 := lake + Vector3(-140, 0, -60); l0.y = maxf(_ground(l0), 0.0) + 12.0
	var l1 := lake + Vector3(140, 0, 60); l1.y = maxf(_ground(l1), 0.0) + 12.0
	r.append(_key(l0, lake, 10.0 * s, "lake"))
	r.append(_key(l1, l1 + (l1 - l0), 10.0 * s, "lake"))
	# 6. high above the whole map, turning slowly: everything in view at once
	for i in range(0, 5):
		var ang := TAU * i / 4.0
		var p := Vector3(sin(ang) * 520.0, 360.0, cos(ang) * 520.0)
		r.append({pos = p, yaw = atan2(-(0.0 - p.x), -(0.0 - p.z)), pitch = -0.55, t = (10.0 if i == 0 else 5.0) * s, seg = "whole_map"})
	return r


func _key(p: Vector3, look_at: Vector3, t: float, seg: String) -> Dictionary:
	var d := (look_at - p).normalized()
	return {pos = p, yaw = atan2(-d.x, -d.z), pitch = asin(clampf(d.y, -1.0, 1.0)), t = t, seg = seg}


func _ground(p: Vector3) -> float:
	return _w.height_at(p.x, p.z)


func _site(id: String, fallback: Vector3) -> Vector3:
	for s in _w.meta.get("sites", []):
		if s.get("id", "") == id: return Vector3(float(s.x), 0, float(s.z))
	return fallback


## The highest ground on the map (sampled every 8 m), with its height in y.
func highest_point() -> Vector3:
	var best := Vector3(0, -INF, 0)
	var half := float(_w.HALF) - 16.0
	var x := -half
	while x <= half:
		var z := -half
		while z <= half:
			var h: float = _w.height_at(x, z)
			if h > best.y: best = Vector3(x, h, z)
			z += 8.0
		x += 8.0
	return best


## [start, end] of the straight street across downtown: the line through the town's buildings that runs on road the
## longest, so the camera drives down a street at eye height instead of through walls.
func downtown_line() -> Array:
	var city: Array = []
	for b in _w.buildings:
		if str(b.get("site", "")) == "city": city.append(b)
	if city.is_empty(): city = _w.buildings
	if city.is_empty(): return [Vector3(-60, 0, 0), Vector3(60, 0, 0)]
	var lo := Vector2(INF, INF); var hi := Vector2(-INF, -INF)
	for b in city:
		lo = lo.min(Vector2(float(b.x), float(b.z))); hi = hi.max(Vector2(float(b.x), float(b.z)))
	var best := [Vector3(lo.x, 0, (lo.y + hi.y) * 0.5), Vector3(hi.x, 0, (lo.y + hi.y) * 0.5)]
	var best_score := -1.0
	var mid := (lo + hi) * 0.5
	for along_x in [true, false]:
		var a0 := lo.x if along_x else lo.y
		var a1 := hi.x if along_x else hi.y
		var o := (lo.y if along_x else lo.x)
		var o_end := (hi.y if along_x else hi.x)
		while o <= o_end:
			# road on this line and 3 m to each side, so the camera keeps to the middle of the street
			var road := 1.0
			for side in [-3.0, 0.0, 3.0]:
				road = minf(road, _road_fraction(along_x, o + side, a0, a1))
			var score := road * (a1 - a0) - absf(o - (mid.y if along_x else mid.x)) * 0.01   # long, on road, near the middle
			if score > best_score:
				best_score = score
				best = [Vector3(a0, 0, o), Vector3(a1, 0, o)] if along_x else [Vector3(o, 0, a0), Vector3(o, 0, a1)]
			o += 1.0
	return best


## How much of a straight line (along x or z at offset o, from a0 to a1) runs on road, 0 to 1.
func _road_fraction(along_x: bool, o: float, a0: float, a1: float) -> float:
	var on_road := 0; var n := 0
	var t := a0
	while t <= a1:
		var c: int = _w.ground_cell(t, o) if along_x else _w.ground_cell(o, t)
		if c >= 0 and c < _w.flags.size() and (_w.flags[c] & _w.NF.ROAD) != 0: on_road += 1
		n += 1; t += 2.0
	return float(on_road) / maxf(1, n)


## The centre of the 64 m square with the most standing trees.
func densest_forest() -> Vector3:
	var counts := {}
	var best_k := Vector2i.ZERO; var best_n := -1
	for t in _w.trees:
		var k := Vector2i(floori(float(t.x) / 64.0), floori(float(t.z) / 64.0))
		var n: int = counts.get(k, 0) + 1; counts[k] = n
		if n > best_n: best_n = n; best_k = k
	return Vector3(best_k.x * 64.0 + 32.0, 0, best_k.y * 64.0 + 32.0)


## Moves the camera to time t (seconds from the start of the route).
func _place(t: float) -> String:
	var acc := 0.0
	for i in range(1, keys.size()):
		var k0: Dictionary = keys[i - 1]; var k1: Dictionary = keys[i]
		var d := float(k1.t)
		if t <= acc + d or i == keys.size() - 1:
			var u := smoothstep(0.0, 1.0, clampf((t - acc) / maxf(d, 0.001), 0.0, 1.0))
			var p: Vector3 = (k0.pos as Vector3).lerp(k1.pos, u)
			p.y = maxf(p.y, _w.height_at(p.x, p.z) + 1.0)
			cam.position = p
			cam.rotation = Vector3(lerpf(k0.pitch, k1.pitch, u), lerp_angle(k0.yaw, k1.yaw, u), 0.0)
			return k1.seg
		acc += d
	return keys[-1].seg if not keys.is_empty() else ""


func _process(_dt: float) -> void:
	if not _started or _done: return
	var now := Time.get_ticks_usec()
	var ms := (now - _last_us) / 1000.0; _last_us = now
	_t += ms / 1000.0
	if not cam.current: cam.current = true   # another module made its own camera current
	var flight := _t - WARMUP
	var seg := _place(maxf(flight, 0.0))
	if flight < 0.0:
		_label.text = "Benchmark: getting ready (%d)" % ceili(-flight)
		return
	var si := _segments.find(seg)
	if si < 0: _segments.append(seg); si = _segments.size() - 1
	_frame_ms.append(ms); _frame_seg.append(si)
	_frame_calls.append(RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME))
	_frame_prims.append(RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_PRIMITIVES_IN_FRAME))
	if _shots_dir != "" and _shot_at.has(seg) and flight >= _shot_at[seg]:
		_shot_at.erase(seg); DirAccess.make_dir_recursive_absolute(_shots_dir)
		get_viewport().get_texture().get_image().save_png(_shots_dir.path_join("%02d-%s.png" % [_segments.size(), seg]))
	_label.text = "Benchmark: %s, %d s left. Don't touch the mouse or keys." % [seg.replace("_", " "), ceili(_total - flight)]
	if flight >= _total: _finish()


## frame-time statistics for a list of frame times in ms
static func stats(ms: PackedFloat32Array) -> Dictionary:
	if ms.is_empty(): return {frames = 0}
	var s := ms.duplicate(); s.sort()
	var sum := 0.0
	for v in s: sum += v
	var n := s.size()
	var pct := func(p: float) -> float: return s[clampi(int(ceil(p * n)) - 1, 0, n - 1)]
	# 1% low: the average fps over the slowest 1% of frames
	var worst := s.slice(int(n * 0.99)); var wsum := 0.0
	for v in worst: wsum += v
	return {frames = n, seconds = sum / 1000.0, avg_fps = 1000.0 * n / maxf(sum, 0.001), avg_ms = sum / n,
		p50_ms = pct.call(0.5), p95_ms = pct.call(0.95), p99_ms = pct.call(0.99), max_ms = s[n - 1],
		low1_fps = 1000.0 * worst.size() / maxf(wsum, 0.001), over_33ms = s.size() - s.bsearch(33.4)}


func _finish() -> void:
	_done = true
	DisplayServer.window_set_vsync_mode(_vsync_before)
	result = {when = Time.get_datetime_string_from_system(false, true), system = system_info(), overall = stats(_frame_ms), segments = []}
	for i in _segments.size():
		var ms := PackedFloat32Array(); var calls := 0.0; var prims := 0
		for f in _frame_ms.size():
			if _frame_seg[f] != i: continue
			ms.append(_frame_ms[f]); calls += _frame_calls[f]; prims = maxi(prims, _frame_prims[f])
		var st := stats(ms); st.name = _segments[i]; st.avg_draw_calls = calls / maxf(1, ms.size()); st.max_triangles = prims
		result.segments.append(st)
	var paths := write_results()
	result.files = paths
	var summary := summary_text()
	print(summary)
	finished.emit(result)
	if paths.is_empty(): _label.text = "Benchmark done, but the results could not be saved (see the log)."
	else: _label.text = "Benchmark done: %.0f fps average, %.0f fps 1%% low.\nSaved to %s" % [result.overall.get("avg_fps", 0.0), result.overall.get("low1_fps", 0.0), paths[0]]
	if OS.get_cmdline_user_args().has("bench-stay"): return
	if not quick and DisplayServer.get_name() != "headless" and not paths.is_empty(): OS.shell_show_in_file_manager(paths[0])
	await get_tree().create_timer(0.5 if quick else 6.0, true, false, true).timeout
	get_tree().quit(0 if not paths.is_empty() else 1)


func system_info() -> Dictionary:
	var vp := get_viewport()
	var gs := get_node_or_null("/root/GameSettings")
	var settings := {}
	if gs != null and gs.get("values") is Dictionary: settings = gs.values.duplicate()
	var build := {}
	if FileAccess.file_exists("res://platform/build.json"):
		var b = JSON.parse_string(FileAccess.get_file_as_string("res://platform/build.json"))
		if b is Dictionary: build = b
	var mem := OS.get_memory_info()
	return {
		game_build = build, godot = Engine.get_version_info().string, os = "%s %s" % [OS.get_name(), OS.get_version()],
		cpu = OS.get_processor_name(), cpu_threads = OS.get_processor_count(), ram_gb = snappedf(float(mem.get("physical", 0)) / 1073741824.0, 0.1),
		gpu = RenderingServer.get_video_adapter_name(), gpu_vendor = RenderingServer.get_video_adapter_vendor(),
		graphics_api = "%s %s" % [RenderingServer.get_current_rendering_driver_name(), RenderingServer.get_video_adapter_api_version()],
		gpu_driver = " ".join(OS.get_video_adapter_driver_info()),
		screen = "%dx%d" % [DisplayServer.screen_get_size().x, DisplayServer.screen_get_size().y],
		window = "%dx%d %s" % [vp.get_visible_rect().size.x, vp.get_visible_rect().size.y, ["windowed", "minimized", "maximized", "fullscreen", "exclusive fullscreen"][clampi(DisplayServer.window_get_mode(), 0, 4)]],
		render_scale = vp.scaling_3d_scale, msaa_3d = vp.msaa_3d, vsync = OS.get_cmdline_user_args().has("bench-vsync"),
		settings = settings, quick = quick,
	}


func summary_text() -> String:
	var s: Dictionary = result.system; var o: Dictionary = result.overall
	var lines := ["z1 benchmark, %s" % result.when, "",
		"Average %.1f fps (%.2f ms a frame), 1%% low %.1f fps, worst frame %.1f ms, %d frames over 33 ms" % [o.get("avg_fps", 0.0), o.get("avg_ms", 0.0), o.get("low1_fps", 0.0), o.get("max_ms", 0.0), o.get("over_33ms", 0)],
		"", "%-16s %8s %8s %8s %8s %9s %10s" % ["part", "avg fps", "1% low", "p95 ms", "max ms", "draws", "triangles"]]
	for g in result.segments:
		lines.append("%-16s %8.1f %8.1f %8.2f %8.1f %9.0f %9.2fM" % [g.name, g.get("avg_fps", 0.0), g.get("low1_fps", 0.0), g.get("p95_ms", 0.0), g.get("max_ms", 0.0), g.avg_draw_calls, g.max_triangles / 1e6])
	lines += ["", "PC: %s, %d threads, %.1f GB RAM" % [s.cpu, s.cpu_threads, s.ram_gb], "Graphics: %s (%s), %s, driver %s" % [s.gpu, s.gpu_vendor, s.graphics_api, s.gpu_driver],
		"Screen %s, window %s, render scale %.2f, vsync %s" % [s.screen, s.window, s.render_scale, "on" if s.vsync else "off"],
		"Game build: %s   Godot %s" % [s.game_build.get("commit", "not from a build"), s.godot]]
	if not s.settings.is_empty(): lines.append("Settings: %s" % JSON.stringify(s.settings))
	return "\n".join(lines)


## Writes the three result files. Returns their absolute paths, the summary first, or [] if nothing could be written.
func write_results() -> Array:
	var stamp := Time.get_datetime_string_from_system(false, false).replace(":", "").replace("-", "").replace("T", "-")
	var dirs: Array[String] = []
	if out_dir != "": dirs.append(out_dir)
	dirs.append(preload("res://platform/platform.gd").game_dir())
	dirs.append(ProjectSettings.globalize_path("user://benchmarks"))
	for d in dirs:
		DirAccess.make_dir_recursive_absolute(d)
		var base := d.path_join("z1-benchmark-%s" % stamp)
		var f := FileAccess.open(base + ".txt", FileAccess.WRITE)
		if f == null: continue
		f.store_string(summary_text() + "\n"); f.close()
		var j := FileAccess.open(base + ".json", FileAccess.WRITE)
		if j != null: j.store_string(JSON.stringify(result, "  ") + "\n"); j.close()
		var c := FileAccess.open(base + "-frames.csv", FileAccess.WRITE)
		if c != null:
			c.store_line("frame,part,ms,draw_calls,triangles")
			for i in _frame_ms.size():
				c.store_line("%d,%s,%.3f,%d,%d" % [i, _segments[_frame_seg[i]], _frame_ms[i], _frame_calls[i], _frame_prims[i]])
			c.close()
		return [base + ".txt", base + ".json", base + "-frames.csv"]
	push_error("Benchmark: could not write the results to %s. Check that one of these folders can be written to." % ", ".join(dirs))
	return []
