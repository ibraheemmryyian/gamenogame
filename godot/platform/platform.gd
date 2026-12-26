extends Node
## Autoload "Platform": what the PC build needs around the game itself. Owned by the Windows packaging task.
## - Which server to join: z1.cfg beside the .exe, then user://connection.cfg, then the default; `server=` on the command line wins.
## - Controller support (controller.gd), the performance overlay on F3 (perf_overlay.gd), and the benchmark flight (`bench`).
## Must be registered after Net in project.godot, so Net has read the command line before this overrides it.

const CONFIG_NAME := "z1.cfg"
const USER_CONFIG := "user://connection.cfg"

var config_source := "default"   # where the server address came from: command line, the file beside the game, user, default
var controller: Node = null
var overlay: CanvasLayer = null
var benchmark: Node = null


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	var args := OS.get_cmdline_user_args()
	apply_connection(args)
	controller = preload("res://platform/controller.gd").new(); controller.name = "Controller"; add_child(controller)
	overlay = preload("res://platform/perf_overlay.gd").new(); overlay.name = "PerfOverlay"; add_child(overlay)
	if args.has("perf"): overlay.visible = true
	if args.has("bench"):
		benchmark = preload("res://platform/benchmark.gd").new(); benchmark.name = "Benchmark"; add_child(benchmark)


## The folder holding the game's .exe when exported; the project folder when run from the editor.
static func game_dir() -> String:
	if OS.has_feature("editor"): return ProjectSettings.globalize_path("res://").trim_suffix("/")
	return OS.get_executable_path().get_base_dir()


## Reads the server address and player name into Net. The command line beats the file beside the game, which beats user://.
func apply_connection(args: PackedStringArray) -> void:
	var net := get_node_or_null("/root/Net")
	if net == null: push_error("Platform: the Net autoload is missing, so there is no server to set. Check [autoload] in project.godot."); return
	var has_server := false
	var has_name := false
	for a in args:
		has_server = has_server or a.begins_with("server=")
		has_name = has_name or a.begins_with("name=")
	if has_server: config_source = "command line"
	for path in [game_dir().path_join(CONFIG_NAME), USER_CONFIG]:
		var c := read_config(path)
		if c.is_empty(): continue
		if not has_server and c.has("server"):
			net.url = c.server; has_server = true; config_source = path
		if not has_name and c.has("name"):
			net.player_name = c.name; has_name = true


## {server, name} from a connection file, or {} if there is none. A broken file is reported, not ignored.
static func read_config(path: String) -> Dictionary:
	if not FileAccess.file_exists(path): return {}
	var cf := ConfigFile.new()
	var err := cf.load(path)
	if err != OK:
		push_error("Platform: could not read %s (%s). Fix or delete it; the format is shown in z1.cfg in the game folder." % [path, error_string(err)])
		return {}
	var out := {}
	var server := str(cf.get_value("connection", "server", "")).strip_edges()
	if server != "":
		if not (server.begins_with("ws://") or server.begins_with("wss://")):
			push_error("Platform: server in %s must start with ws:// or wss://, for example ws://192.168.1.20:3000/ws" % path)
		else: out.server = server
	var nm := str(cf.get_value("connection", "name", "")).strip_edges()
	if nm != "": out.name = nm
	return out


## Saves the server and name for next time (for a menu to call). Returns true if it was written.
func save_connection(server: String, player_name := "") -> bool:
	var cf := ConfigFile.new()
	cf.load(USER_CONFIG)
	cf.set_value("connection", "server", server)
	if player_name != "": cf.set_value("connection", "name", player_name)
	var err := cf.save(USER_CONFIG)
	if err != OK: push_error("Platform: could not save %s (%s)." % [ProjectSettings.globalize_path(USER_CONFIG), error_string(err)]); return false
	return true
