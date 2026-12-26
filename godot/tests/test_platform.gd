extends RefCounted
## Checks for the PC build pieces in godot/platform/: the server file, controller stick shaping, benchmark statistics,
## and the Windows export preset. The whole exported game is tested by  tools/godot/build-windows.sh --smoke.


static func run(t) -> void:
	_config(t)
	_controller(t)
	_stats(t)
	_presets(t)


static func _config(t) -> void:
	var P = load("res://platform/platform.gd")
	t.check(P != null and P.can_instantiate(), "platform/platform.gd loads")
	var path := "user://test_connection.cfg"
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string("; comment\n[connection]\n\nserver=\"ws://192.168.1.20:3000/ws\"\nname=\"Ana\"\n"); f.close()
	var c: Dictionary = P.read_config(path)
	t.check(c.get("server", "") == "ws://192.168.1.20:3000/ws" and c.get("name", "") == "Ana", "server file: address and name are read")
	f = FileAccess.open(path, FileAccess.WRITE); f.store_string("[connection]\nserver=\"192.168.1.20:3000\"\nname=\"\"\n"); f.close()
	t.check(not P.read_config(path).has("server"), "server file: an address without ws:// is refused, not used")
	t.check(P.read_config("user://no_such_file.cfg").is_empty(), "server file: a missing file is no settings")
	t.check(FileAccess.file_exists("res://platform/windows/z1.cfg"), "the game folder's z1.cfg exists")
	var shipped: Dictionary = P.read_config("res://platform/windows/z1.cfg")
	t.check(shipped.get("server", "") == "ws://localhost:3000/ws", "the shipped z1.cfg points at this PC")
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))


static func _controller(t) -> void:
	var C = load("res://platform/controller.gd")
	t.check(C != null and C.can_instantiate(), "platform/controller.gd loads")
	t.check(C.shape(Vector2(0.1, 0.05)) == Vector2.ZERO, "stick: small movement inside the dead zone does nothing")
	t.check(absf(C.shape(Vector2(1, 0)).x - 1.0) < 1e-4, "stick: full right is full speed")
	var half: Vector2 = C.shape(Vector2(0, -0.6))
	t.check(half.y < 0.0 and half.y > -0.6, "stick: partway is slower than linear, for fine aim")
	for a in C.BUTTONS: t.check(C.BUTTONS[a].size() > 0, "pad button for %s" % a)
	t.check(C.AXES.has("move_forward") and C.AXES.has("forward") and C.AXES.has("fire"), "pad sticks and triggers for both action names")


static func _stats(t) -> void:
	var B = load("res://platform/benchmark.gd")
	t.check(B != null and B.can_instantiate(), "platform/benchmark.gd loads")
	var ms := PackedFloat32Array()
	for i in 99: ms.append(10.0)
	ms.append(50.0)
	var s: Dictionary = B.stats(ms)
	t.check(s.frames == 100 and absf(s.p50_ms - 10.0) < 1e-4 and absf(s.max_ms - 50.0) < 1e-4, "benchmark: frame count, median and worst")
	t.check(absf(s.low1_fps - 20.0) < 0.01, "benchmark: 1%% low fps is the slowest 1%% of frames (%.2f)" % s.low1_fps)
	t.check(absf(s.avg_fps - 1000.0 * 100 / 1040.0) < 0.01 and s.over_33ms == 1, "benchmark: average fps and frames over 33 ms")
	t.check(B.stats(PackedFloat32Array()).frames == 0, "benchmark: no frames is not an error")


static func _presets(t) -> void:
	var cf := ConfigFile.new()
	t.check(cf.load("res://export_presets.cfg") == OK, "export_presets.cfg reads")
	var win := ""
	for s in cf.get_sections():
		if cf.get_value(s, "name", "") == "Windows": win = s
	t.check(win != "" and cf.get_value(win, "platform", "") == "Windows Desktop", "a Windows export preset exists")
	t.check(str(cf.get_value(win, "include_filter", "")).contains("data/world/*"), "the Windows build carries the map data")
	t.check(cf.get_value(win + ".options", "binary_format/embed_pck", false) == true, "the Windows build is one z1.exe")
	t.check(cf.get_value(win + ".options", "codesign/enable", true) == false, "no paid code signing is needed")
