extends Node3D
## Loads each module's root scene if it exists, wires modules to the shared autoloads, then connects to the server.
## Command line, after `--`:  server=ws://host:3000/ws  name=Ana  offline  fly  shot=out.png pos=x,y,z look=x,y,z
## Only the lead edits this file.

const MODULES := ["res://graphics/graphics.tscn", "res://world/world.tscn", "res://building/building.tscn", "res://vehicles/vehicles.tscn",
	"res://characters/characters.tscn", "res://player/player.tscn", "res://ui/ui.tscn"]
var remote: Node3D = null
var pnet = null


func _ready() -> void:
	if not World.loaded:
		push_error("No world data. Run  node tools/export-world.mjs  in the repository, then start again."); return
	var args := OS.get_cmdline_user_args()
	var shot := false
	for a in args: shot = shot or a.begins_with("shot=")
	for p in MODULES:
		if not ResourceLoader.exists(p): continue
		var m: Node = load(p).instantiate()
		if p == "res://player/player.tscn": _wire_player(m, args.has("fly") or shot)
		add_child(m)
	var hook: Node = load("res://core/hookup.gd").new(); hook.name = "Hookup"; add_child(hook)
	if pnet != null: pnet.hookup = hook
	await get_tree().process_frame
	if get_viewport().get_camera_3d() == null or args.has("fly") or shot:
		add_child(preload("res://core/dev_camera.gd").new())
	if not args.has("offline"): Net.connect_to()


## the player module talks to the server through Net and collides through World; other people come from ACTORS snapshots
func _wire_player(m: Node, spectate: bool) -> void:
	m.set("world", load("res://core/core_player_world.gd").new())
	pnet = load("res://core/player_net.gd").new(); m.set("net", pnet)
	if spectate: m.set("input_enabled", false)
	Game.local_player = m as Node3D
	var ra = load("res://player/remote_actors.gd")
	if ra == null: return
	remote = ra.new(); remote.name = "RemoteActors"; add_child(remote)
	Net.actors.connect(func(s: Dictionary): remote.apply(s.list, s.time))
	Game.joined.connect(func(_w): remote.local_id = Game.my_id)
	Net.message.connect(_relay)


func _relay(t: String, msg: Dictionary) -> void:
	if remote != null and t in ["shot", "swing", "blood"]: remote.on_message(t, msg)
