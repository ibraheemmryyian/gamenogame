extends RefCounted
## What the player module sees as its network: Net's messages, and sends that pass through core/hookup.gd first,
## so an axe blow the building code takes is not also sent as melee.

signal message(type: String, msg: Dictionary)
var hookup: Node = null


func _init() -> void:
	Net.message.connect(func(t: String, m: Dictionary): message.emit(t, m))


func send(t: String, body := {}) -> bool:
	return hookup.intercept(t, body) if hookup != null else Net.send(t, body)
