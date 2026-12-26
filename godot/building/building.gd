extends Node3D
## Player building, the module root: freeform log building (timber), blueprints from the B menu, loot on the
## ground, and the use prompt for all of them. Follows client/src/timber.js, client/src/build.js and the parts of
## client/src/main.js that drive them, and sends the server the same messages.
##
## Plugs into the lead's autoloads: World (the map; World.timber is set to our timber rules so bodies stand on
## and bump into logs), Net (messages), Game (my id, welcome, the local player) and Keys (input actions).
## Without a server (`offline` on the command line, or the practice yard) a stand-in yard answers instead.
##
## For the other modules (see building/README.md):
##   strike() -> bool         call before sending melee with an axe: true = the blow went into timber (send no melee)
##   hammer_blow() -> void    call when a hammer blow lands: hammers the blueprint or pegs the log in view
##   start_blueprint(id)      the B menu picked a blueprint; stop_blueprint() puts it away
##   use_target / carry_prompt / build_plan   what the HUD shows (also on Game as metadata of the same names)

const Rules := preload("res://building/timber_rules.gd")
const Play := preload("res://building/timber_play.gd")
const Blueprints := preload("res://building/blueprints.gd")
const Adapter := preload("res://building/world_adapter.gd")
const TimberView := preload("res://building/timber_view.gd")
const StructsView := preload("res://building/structs_view.gd")
const LootView := preload("res://building/loot_view.gd")
const Yard := preload("res://building/offline_yard.gd")

signal target_changed(t: Dictionary)
signal toast(text: String, tone: String)
signal sound(name: String, at: Vector3, opts: Dictionary)

var adapter
var rules
var bp
var play
var timber_view
var structs_view
var loot_view
var yard = null
var data: Dictionary
## where the player is and looks: -> {x, y, z, yaw, cam: {pos, dir, eye}, hands: {chop?, build?}, node}; {} when there is no player
var player_source: Callable = _from_local_player
var zombies_source: Callable = func() -> Array: return []
## the practice yard has the keys all the time; in the game they count only while the mouse is captured
var always_playing := false

var use_target := {}
var carry_prompt := {}
var build_plan = null
var last_blueprint := "wall_log"
var _hold := 0.0
var _repeat := 0.0
var _find_t := 0.0
var _hooked = null


func _ready() -> void:
	var W = get_node_or_null("/root/World")
	if W == null or not W.loaded:
		push_error("Building needs the World autoload with map data: run  node tools/export-world.mjs  and start the client from godot/project.godot."); return
	data = JSON.parse_string(FileAccess.get_file_as_string("res://building/data/buildables.json"))
	adapter = Adapter.new(W)
	rules = Rules.new(adapter); W.timber = rules
	bp = Blueprints.new(adapter)
	play = Play.new(rules); play.net = self; play.noise = data.noise
	timber_view = TimberView.new(); timber_view.name = "Timber"; timber_view.play = play; add_child(timber_view); play.view = timber_view
	structs_view = StructsView.new(); structs_view.name = "Structures"; structs_view.bp = bp; structs_view.height = W.height_at; add_child(structs_view)
	loot_view = LootView.new(); loot_view.name = "Loot"; loot_view.items = data.items; add_child(loot_view)
	play.toast.connect(func(t, tone): _toast(t, tone))
	play.sound.connect(func(n, at, o): sound.emit(n, at, o))
	play.carried.connect(_carried)
	add_to_group("melee_hooks"); add_to_group("hammer_hooks"); add_to_group("building")
	var net = get_node_or_null("/root/Net")
	if net != null:
		net.message.connect(on_message)
		net.actors.connect(_on_actors)
	var game = get_node_or_null("/root/Game")
	if game != null: game.joined.connect(_joined)
	if OS.get_cmdline_user_args().has("offline"): go_offline()


## answer our own messages with the stand-in yard (no server)
func go_offline() -> void:
	if rules == null: return
	yard = Yard.new(adapter, bp.defs); yard.player = func(): return player_source.call()
	yard.message.connect(on_message); play.me = yard.me
	_stock_later()


func _stock_later() -> void:
	for i in 40:
		var p: Dictionary = player_source.call()
		if not p.is_empty(): yard.stock(p.x, p.z, p.yaw); return
		await get_tree().create_timer(0.25).timeout


## everything we send goes through here: to the yard when offline, else to the server
func send(t: String, body := {}) -> bool:
	if yard != null: return yard.send(t, body)
	var net = get_node_or_null("/root/Net")
	return net != null and net.send(t, body)


func on_message(t: String, m: Dictionary) -> void:
	if rules == null or play.on_message(t, m): return
	match t:
		"struct": bp.set_struct(m); structs_view.set_struct(bp.structs[int(m.id)])
		"structGone": bp.remove_struct(int(m.id)); structs_view.remove_struct(int(m.id))
		"loot", "lootGone": loot_view.on_message(t, m)
		"toast": if yard != null: _toast(str(m.text), str(m.get("tone", "")))


func _joined(w: Dictionary) -> void:
	play.me = int(w.id)
	for id in bp.structs.keys(): bp.remove_struct(id)
	structs_view.clear(); loot_view.clear()
	for S in w.get("structs", []): bp.set_struct(S); structs_view.set_struct(bp.structs[int(S.id)])
	for L in w.get("loot", []): loot_view.set_loot(L)


func _on_actors(snap: Dictionary) -> void:
	var at := {}
	for a in snap.get("list", []): at[int(a.id)] = {"x": a.x, "y": a.y, "z": a.z, "yaw": a.yaw}
	timber_view.actors_at = at


func _toast(text: String, tone := "") -> void:
	toast.emit(text, tone)
	var game = get_node_or_null("/root/Game")
	if game != null: game.set_meta("building_toast", {"text": text, "tone": tone, "t": Time.get_ticks_msec()})


func _carried(load: float, _slow: float) -> void:
	var game = get_node_or_null("/root/Game")
	var lp = game.local_player if game != null else null
	if lp != null and lp.get("motor") != null and "load" in lp.motor: lp.motor.load = load # the camera stands back from a log on the shoulder, as on the web


## the local player as the player module has it
func _from_local_player() -> Dictionary:
	var game = get_node_or_null("/root/Game")
	var lp = game.local_player if game != null else null
	if lp == null or lp.get("motor") == null or lp.get("cam") == null or lp.cam.is_empty(): return {}
	var m = lp.motor; var hands: Dictionary = lp.hands.def() if lp.get("hands") != null else {}
	if _hooked != lp and lp.has_signal("swung"): _hooked = lp; lp.swung.connect(func(_i): _after_swing())
	return {"x": m.x, "y": m.y, "z": m.z, "yaw": m.yaw, "crouch": m.crouch, "cam": lp.cam, "hands": hands, "node": get_node("/root/World").node_at(m.x, m.z, m.y)}


# --- hooks for the player module -------------------------------------------------

## the axe came down: true when it went into timber (then the player sends no melee)
func strike() -> bool:
	var p: Dictionary = player_source.call()
	if p.is_empty() or not p.get("hands", {}).get("chop", 0): return false
	return play.strike(p, zombies_source.call())


## a hammer blow landed: hammer the blueprint in view, or peg a damaged log
func hammer_blow() -> void:
	var t := use_target
	if t.get("kind") == "struct": send("hammer", {"id": t.id})
	else: play.hammer(t)


## until the player module asks strike() first, an axe swing also sends the cut afterwards
func _after_swing() -> void:
	if play.cut != null: strike()


func start_blueprint(id: String) -> void:
	if not bp.defs.has(id): push_error("No blueprint called %s (see building/data/buildables.json)" % id); return
	last_blueprint = id; bp.start(id)


func stop_blueprint() -> void:
	bp.stop(); structs_view.show_ghost(null); build_plan = null


# --- input ---------------------------------------------------------------------------

func _unhandled_input(e: InputEvent) -> void:
	if rules == null or player_source.call().is_empty(): return
	if e.is_action_pressed("build"):
		if bp.def != null: stop_blueprint()
		elif not play.busy(): start_blueprint(last_blueprint); _toast("%s. Wheel for other blueprints, R turns it, left mouse lays out the plan" % bp.def.name)
		return
	var a := ""
	for name in ["fire", "aim", "reload", "drop", "hands", "demolish"]:
		if e.is_action_pressed(name): a = name; break
	if e.is_action_pressed("slot_next") or e.is_action_pressed("slot_prev"): a = "wheel"
	if a == "": return
	var v := 1.0 if e.is_action_pressed("slot_prev") else -1.0
	if bp.def != null:
		match a:
			"fire": _place_blueprint(); get_viewport().set_input_as_handled()
			"aim": stop_blueprint(); get_viewport().set_input_as_handled()
			"reload": bp.rotate(); play.sound.emit("pencil", Vector3.INF, {}); get_viewport().set_input_as_handled()
			"wheel": _cycle_blueprint(int(-v)); get_viewport().set_input_as_handled()
		return
	if play.action(a, v, use_target, false): get_viewport().set_input_as_handled(); return
	if a == "demolish" and use_target.get("kind") == "struct": send("demolish", {"id": use_target.id}); get_viewport().set_input_as_handled()


func _place_blueprint() -> void:
	var m = bp.place_message()
	if m.has("why"): _toast(m.why, "bad"); return
	send(m.t, m.body); play.sound.emit("place", Vector3.INF, {"gain": 0.4})


## without the B menu (the HUD module's), the wheel steps through the blueprints in the menu's order
func _cycle_blueprint(step: int) -> void:
	var order := []
	for c in data.categories: order.append_array(c.items)
	var i := (order.find(bp.def.id) + step + order.size()) % order.size()
	start_blueprint(order[i]); _toast(bp.def.name, "")


# --- every frame ------------------------------------------------------------------------

func _process(dt: float) -> void:
	if rules == null: return
	var p: Dictionary = player_source.call()
	if p.is_empty(): return
	var playing := always_playing or Input.mouse_mode == Input.MOUSE_MODE_CAPTURED
	timber_view.hand_pos = Vector3(p.x, p.y + 1.45, p.z) + Vector3(sin(p.yaw), 0, cos(p.yaw)) * 0.3
	timber_view.actors_at[play.me] = {"x": p.x, "y": p.y, "z": p.z, "yaw": p.yaw}
	play.update(dt, p.cam, p, playing, Input.is_action_pressed("drop"))
	carry_prompt = play.prompt()
	var W = get_node("/root/World")
	if bp.def != null: # the blueprint in hand
		var c: Dictionary = p.cam; var o: Vector3 = c.pos; var d: Vector3 = c.dir; var far := 9.0
		var f: float = W.raycast(o.x, o.y, o.z, o.x + d.x * far, o.y + d.y * far, o.z + d.z * far)
		var at = bp.update(o + d * far * f, {"x": p.x, "z": p.z, "yaw": p.yaw, "node": p.get("node", W.ground_cell(p.x, p.z))})
		structs_view.show_ghost(at)
		build_plan = {"name": bp.def.name, "reason": bp.reason}
	else:
		build_plan = null; structs_view.show_ghost(null)
	_find_t -= dt
	if _find_t <= 0:
		_find_t = 0.08
		var t := _find(p)
		if str(t.get("kind", "")) + str(t.get("id", "")) != str(use_target.get("kind", "")) + str(use_target.get("id", "")): _hold = 0.0
		use_target = t; target_changed.emit(t)
	_use_key(dt)
	var game = get_node_or_null("/root/Game")
	if game != null:
		game.set_meta("use_target", use_target); game.set_meta("carry_prompt", carry_prompt); game.set_meta("build_plan", build_plan)
		game.set_meta("use_hold", _hold / maxf(0.01, float(use_target.get("hold", 0))) if use_target.get("hold", 0) else 0.0)


## the thing the crosshair offers: ours and the other modules' (group "interactables": target(eye, cam, dir, player, clear))
func _find(p: Dictionary) -> Dictionary:
	if bp.def != null or play.busy(): return {}
	var c: Dictionary = p.cam; var eye: Vector3 = c.eye; var cam: Vector3 = c.pos; var dir: Vector3 = c.dir; var me := Vector3(p.x, p.y, p.z)
	var W = get_node("/root/World")
	var clear := func(a: Vector3, b: Vector3) -> float: return W.raycast(a.x, a.y, a.z, b.x, b.y, b.z)
	var best := {}
	for t in [bp.target(eye, cam, dir, p), loot_view.target(eye, cam, dir, p, clear)]:
		if not t.is_empty() and (best.is_empty() or t.score < best.score): best = t
	for n in get_tree().get_nodes_in_group("interactables"):
		if n == self or not n.has_method("target"): continue
		var t: Dictionary = n.target(eye, cam, dir, me, clear)
		if not t.is_empty() and (best.is_empty() or t.score < best.score): t.owner = n; best = t
	var wood: Dictionary = play.target(c, p, p.get("hands", {}), zombies_source.call())
	if not wood.is_empty() and (best.is_empty() or best.kind == "car" or wood.get("cut", false)): best = wood
	return best


func _use_key(dt: float) -> void:
	var t := use_target
	if t.is_empty() or t.get("verb") == null: _hold = 0.0; return
	if Input.is_action_just_pressed("interact"):
		_hold = 0.0; _repeat = 0.0
		if float(t.get("hold", 0)) <= 0: _use(t); _repeat = float(t.get("repeat", 0))
		return
	if not Input.is_action_pressed("interact"): _hold = 0.0; return
	if float(t.get("hold", 0)) > 0:
		_hold += dt
		if _hold >= float(t.hold): _hold = 0.0; _use(t)
	elif t.has("repeat"):
		_repeat -= dt
		if _repeat <= 0: _repeat = float(t.repeat); _use(t)


func _use(t: Dictionary) -> void:
	match t.kind:
		"timber": play.interact(t)
		"struct":
			if t.get("act") == "bench": return # the HUD module opens the pack
			var m: Array = bp.use_message(t); send(m[0], m[1])
		"loot": send("interact", {"kind": "loot", "id": t.id})
		_:
			if t.has("owner") and t.owner.has_method("use"): t.owner.use(t)
