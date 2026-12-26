extends SceneTree
## Screenshot helper for terrain work: starts the game offline, stands the player on a chosen spot and lets the
## dev camera save a picture.  godot --path godot --script res://world/tools/terrain_shot.gd -- offline
##   shot=out.png pos=x,y,z look=x,y,z frames=15 stand=x,z

var _stand := Vector2(INF, INF)
var _n := 0


func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("stand="): var p := a.substr(6).split_floats(","); _stand = Vector2(p[0], p[1])
	change_scene_to_file("res://main.tscn")


func _process(_dt: float) -> bool:
	_n += 1
	if _n >= 3 and _n <= 400 and _stand.x != INF:
		var pl = root.get_node("/root/Game").local_player
		var w = root.get_node("/root/World")
		if pl != null:
			var y: float = w.height_at(_stand.x, _stand.y)
			pl.global_position = Vector3(_stand.x, y, _stand.y)
			if pl.get("motor") != null: pl.motor.place(_stand.x, y, _stand.y)
			if pl.has_method("simulate"): pl.simulate(0.1, {mx = 0.0, mz = 0.0})
	return false
