extends Node
## Autoload "Game": session state shared by every module, filled from server messages.
## Modules read it and listen to Net.message for anything else. Only the lead edits core/.

signal joined(welcome: Dictionary)        # after World has applied doors and felled trees
signal you_changed(you: Dictionary)
signal time_changed(hour: float, day: int)

var my_id := -1
var welcome: Dictionary = {}
var you: Dictionary = {}                  # hp, stamina, food, water, infection, bleed, inv, slot, ammo, reserve, weight, loudness
var hour := 9.0
var day := 1
var server_time := 0.0
var seed_mismatch := false
var cards := {}                           # actor id -> {id, name, npc, faction, look, role}
var local_player: Node3D = null           # set by player/ so others can find the body and camera


func _ready() -> void:
	Net.message.connect(_on_message)


func _on_message(t: String, m: Dictionary) -> void:
	match t:
		"welcome":
			welcome = m; my_id = int(m.id); you = m.get("you", {}); hour = float(m.get("hour", 9.0)); day = int(m.get("day", 1)); server_time = float(m.get("time", 0.0))
			seed_mismatch = int(m.seed) != World.seed
			if seed_mismatch: push_error("Server world seed %d differs from the exported world %d: run  node tools/export-world.mjs %d" % [int(m.seed), World.seed, int(m.seed)])
			for d in m.get("doors", []): World.set_edge(int(d[0]), int(d[1]), int(d[2]))
			for id in m.get("felled", []): World.fell_tree(int(id))
			cards.clear()
			for a in m.get("actors", []): cards[int(a.id)] = a
			joined.emit(m); you_changed.emit(you); time_changed.emit(hour, day)
		"you":
			you.merge(m, true); you_changed.emit(you)
		"spawned":
			you.merge(m.get("you", {}), true); you_changed.emit(you)
		"time":
			hour = float(m.hour); day = int(m.day); server_time = float(m.get("time", server_time)); time_changed.emit(hour, day)
		"edge":
			World.set_edge(int(m.node), int(m.dir), int(m.kind))
		"felled":
			World.fell_tree(int(m.id))
		"actor":
			cards[int(m.id)] = m
		"actorGone":
			cards.erase(int(m.id))
