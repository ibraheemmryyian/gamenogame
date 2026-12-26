class_name PlayerData
extends RefCounted
## Item table and movement constants, read once from data/player_data.json.
## tools/export-player-data.mjs writes that file from shared/items.js and shared/constants.js,
## so the Godot client and the web client use the very same weapon numbers.

const PATH := "res://player/data/player_data.json"

static var _data: Dictionary = {}


static func data() -> Dictionary:
	if _data.is_empty():
		var txt := FileAccess.get_file_as_string(PATH)
		var parsed = JSON.parse_string(txt) if txt != "" else null
		if parsed is Dictionary:
			_data = parsed
		else:
			push_error("[player] could not read %s; run node tools/export-player-data.mjs" % PATH)
			_data = {"items": {}, "itemOrder": [], "constants": {}, "anim": {}, "actorFlags": {}}
	return _data


## the item's definition, or an empty Dictionary for empty hands / unknown ids
static func item(id: String) -> Dictionary:
	if id == "":
		return {}
	return data().items.get(id, {})


## the actor snapshot's held byte: 0 = nothing, else 1 + index in the shared item order
static func item_index(id: String) -> int:
	return data().itemOrder.find(id) + 1 if id != "" else 0


static func item_from_index(i: int) -> String:
	var order: Array = data().itemOrder
	return order[i - 1] if i > 0 and i <= order.size() else ""


static func speed(kind: String) -> float:
	var s: Dictionary = data().constants.get("SPEED", {})
	return float(s.get(kind, {"sneak": 1.5, "walk": 3.0, "run": 5.6}[kind]))


static func const_f(key: String, fallback: float) -> float:
	return float(data().constants.get(key, fallback))
