extends Node3D
## Loads each module's root scene if it exists, then connects to the server.
## Command line, after `--`:  server=ws://host:3000/ws  name=Ana  offline  shot=out.png pos=x,y,z look=x,y,z
## Only the lead edits this file.

const MODULES := ["res://world/world.tscn", "res://building/building.tscn", "res://vehicles/vehicles.tscn", "res://player/player.tscn", "res://ui/ui.tscn"]


func _ready() -> void:
	if not World.loaded:
		push_error("No world data. Run  node tools/export-world.mjs  in the repository, then start again."); return
	for p in MODULES:
		if ResourceLoader.exists(p): add_child(load(p).instantiate())
	await get_tree().process_frame
	var args := OS.get_cmdline_user_args()
	var shot := false
	for a in args: shot = shot or a.begins_with("shot=")
	if get_viewport().get_camera_3d() == null or args.has("fly") or shot:
		add_child(preload("res://core/dev_camera.gd").new())
	if not args.has("offline"): Net.connect_to()
