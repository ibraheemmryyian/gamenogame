## Runs the building module's tests (godot/building/tests/test_*.gd) inside the lead's runner.
## Each test file is a class with func test_*() methods that call runner.check(ok, what) -> bool.
## A script error inside a test fails it, so a broken port can't pass quietly.
extends RefCounted


static func run(t) -> void:
	_run_dir(t, "res://building/tests/")


static func _run_dir(t, dir: String) -> void:
	var shim := Shim.new(); shim.t = t
	var counter := ErrorCounter.new(); OS.add_logger(counter)
	var files := Array(DirAccess.get_files_at(dir)).filter(func(f): return f.begins_with("test_") and f.ends_with(".gd"))
	files.sort()
	for f in files:
		var errs := counter.errors
		var script = load(dir + f)
		if script == null or not script.can_instantiate() or counter.errors > errs:
			t.check(false, "%s loads" % f); continue
		var inst = script.new(); inst.set("runner", shim)
		for m in script.get_script_method_list():
			if not String(m.name).begins_with("test_"): continue
			shim.where = "%s %s" % [f.get_basename(), m.name]; var e0 := counter.errors
			inst.call(m.name)
			t.check(counter.errors == e0, "%s ran without script errors" % shim.where)
	OS.remove_logger(counter)


class Shim:
	var t
	var where := ""
	func check(ok: bool, what := "") -> bool:
		t.check(ok, "%s: %s" % [where, what]); return ok
	func near(a: float, b: float, tol := 1e-4) -> bool:
		return absf(a - b) <= tol


class ErrorCounter extends Logger:
	var errors := 0
	func _log_error(_function: String, file: String, line: int, _code: String, rationale: String, _editor_notify: bool, _type: int, _backtrace: Array) -> void:
		errors += 1; printerr("    error in %s:%d %s" % [file.get_file(), line, rationale])
	func _log_message(_message: String, _error: bool) -> void:
		pass
