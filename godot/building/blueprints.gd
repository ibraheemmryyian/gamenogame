## Blueprint building (the B menu): a port of client/src/build.js for the ground storey.
## The server places, hammers and judges (server/game/structs.js); this keeps the structures it
## announces, lays them over the world's cell edges, and tells the player early why a blueprint does
## not fit, in the web client's words. Messages: build {id, x, z, node, rot}, hammer {id}, demolish {id},
## interact {kind: "struct", id}; the server answers struct {S} and structGone {id}.
## Storeys above the ground (boards on an upstairs window) are left to the server for now: the
## client lets you try, and the server says yes or no.
extends RefCounted

const N := 1536
const HALF := 768
const DX := [0, 1, 0, -1]
const DZ := [-1, 0, 1, 0]
const BUILD_REACH := 6.0
const HAND_MADE := ["campfire", "bed", "tin_alarm", "spikes"] # no hammer needed

var data: Dictionary        # building/data/buildables.json
var defs: Dictionary        # id -> blueprint
var E: Dictionary           # EDGE kinds
var NF: Dictionary          # node flags
var world                   # building_world.gd (or anything with the same methods)
var structs := {}           # id -> S as the server sent it
var _over := {}             # edge key -> {id, base, node, dir}
var _cells := {}            # cell -> {id, was}
var blocked_extra := {}     # cell -> true: cells our structures block

# build mode
var def = null              # the blueprint in hand, or null
var turn := 0
var at = null               # {x, z, node, rot}
var reason = null           # why it does not fit, or null


func _init(w = null, path := "res://building/data/buildables.json") -> void:
	world = w
	data = JSON.parse_string(FileAccess.get_file_as_string(path))
	defs = data.buildables; E = {}; NF = {}
	for k in data.edge: E[k] = int(data.edge[k])
	for k in data.nf: NF[k] = int(data.nf[k])
	for id in defs: # JSON numbers are floats; the rules count cells
		for k in ["len", "w", "d", "blocks", "hp"]:
			if defs[id].has(k): defs[id][k] = int(defs[id][k]) if k != "hp" else float(defs[id][k])


static func is_built(S: Dictionary) -> bool:
	return S.get("done", 0) >= S.get("need", 1)


## cells covered by a 'cell' blueprint; x,z = min corner cell
static func footprint(d: Dictionary, x: int, z: int, rot: int) -> Array:
	var w: int = d.d if rot & 1 else d.w; var dd: int = d.w if rot & 1 else d.d; var out := []
	for j in dd:
		for i in w: out.append([x + i, z + j])
	return out


## edges covered by an 'edge' blueprint: [cellX, cellZ, dir]
static func edge_run(d: Dictionary, x: int, z: int, rot: int) -> Array:
	var out := []
	for i in d.len: out.append([x, z + i, rot] if rot & 1 else [x + i, z, rot])
	return out


## nodes and edges a structure occupies on the ground storey; null = it is upstairs or has no floor
func placed(d: Dictionary, S: Dictionary):
	var n0: int = int(S.node) if S.get("node") != null else int(S.z) * N + int(S.x)
	if n0 >= N * N: return null
	var edges := []; var cells := []
	if d.place == "open": edges = [[n0, int(S.rot)]]
	elif d.place == "edge": edges = edge_run(d, int(S.x), int(S.z), int(S.rot)).map(func(e): return [e[1] * N + e[0], e[2]])
	else: cells = footprint(d, int(S.x), int(S.z), int(S.rot)).map(func(c): return c[1] * N + c[0])
	return {"edges": edges, "cells": cells}


# --- what the server says ----------------------------------------------------

func on_message(t: String, m: Dictionary) -> bool:
	match t:
		"struct": set_struct(m); return true
		"structGone": remove_struct(int(m.id)); return true
		"edge": on_edge(int(m.node), int(m.dir), int(m.kind)); return false # the world module may also want it
	return false


func _key(n: int, d: int) -> int:
	var m: int = world.neighbor(n, d)
	if m < 0: return n * 4 + d
	return mini(n * 4 + d, m * 4 + (d + 2) % 4)


## an edge changed under a structure: remember what is underneath; otherwise just set it
func on_edge(n: int, d: int, kind: int) -> void:
	var o = _over.get(_key(n, d))
	if o != null:
		var S = structs.get(o.id)
		if kind != E.STRUCT and not (S != null and defs[S.def].get("gate", 0) and kind == E.DOOR_OPEN): o.base = kind
		return
	world.set_edge(n, d, kind)


func set_struct(S: Dictionary) -> void:
	S.id = int(S.id)
	for k in ["x", "z", "rot", "done", "need"]:
		if S.has(k) and S[k] != null: S[k] = int(S[k])
	if S.has("node") and S.node != null: S.node = int(S.node)
	_undo(S.id); structs[S.id] = S
	var d = defs.get(S.def)
	if d == null or not is_built(S): return
	var g = placed(d, S)
	if g == null: return
	for e in g.edges:
		var key := _key(e[0], e[1])
		if not _over.has(key): _over[key] = {"id": S.id, "base": world.edge(e[0], e[1]), "node": e[0], "dir": e[1]}
		world.set_edge(e[0], e[1], E.DOOR_OPEN if (d.get("gate", 0) and S.get("open", false)) else E.STRUCT)
	if d.get("blocks", 0):
		for c in g.cells:
			if not _cells.has(c): _cells[c] = {"id": S.id}
			blocked_extra[c] = true


func remove_struct(id: int) -> void:
	_undo(id); structs.erase(id)


func _undo(id: int) -> void:
	for k in _over.keys():
		var o: Dictionary = _over[k]
		if o.id == id: _over.erase(k); world.set_edge(o.node, o.dir, o.base)
	for c in _cells.keys():
		if _cells[c].id == id: _cells.erase(c); blocked_extra.erase(c)


func flags_at(n: int) -> int:
	return world.cell_flags(n) | (NF.BLOCKED if blocked_extra.has(n) else 0)


# --- where and whether --------------------------------------------------------

## centre of a structure in world metres
func centre(S: Dictionary) -> Vector3:
	var d: Dictionary = defs[S.def]; var y: float = S.get("y", 0.0) if S.get("y") != null else 0.0
	if d.place == "cell":
		var w: int = d.d if S.rot & 1 else d.w; var q: int = d.w if S.rot & 1 else d.d
		return Vector3(S.x + w / 2.0 - HALF, y, S.z + q / 2.0 - HALF)
	if d.place == "open":
		var n: int = S.node
		return Vector3(world.world_x(n) + DX[S.rot] * 0.5, y, world.world_z(n) + DZ[S.rot] * 0.5)
	var along: float = d.len / 2.0
	var x: float = (S.x + (1 if S.rot == 1 else 0)) if S.rot & 1 else S.x + along
	var z: float = S.z + along if S.rot & 1 else S.z + (1 if S.rot == 2 else 0)
	return Vector3(x - HALF, y, z - HALF)


## wall runs across the view: the edge direction facing away from someone looking along yaw
static func rot_from_yaw(yaw: float) -> int:
	var s := sin(yaw); var c := cos(yaw)
	if absf(s) > absf(c): return 1 if s > 0 else 3
	return 2 if c > 0 else 0


## snap a point (world metres) to cells or edges: {x, z, node, rot} in cell coords, or null (no opening near)
func snap(d: Dictionary, px: float, pz: float, rot: int, player_node: int):
	var cx := px + HALF; var cz := pz + HALF
	if d.place == "cell":
		var w: int = d.d if rot & 1 else d.w; var dd: int = d.w if rot & 1 else d.d
		var x := int(floor(cx - w / 2.0 + 0.5)); var z := int(floor(cz - dd / 2.0 + 0.5))
		return {"x": x, "z": z, "node": z * N + x, "rot": rot}
	if d.place == "edge":
		var x: int = (int(floor(cx + 0.5)) - (1 if rot == 1 else 0)) if rot & 1 else int(floor(cx - d.len / 2.0 + 0.5))
		var z: int = int(floor(cz - d.len / 2.0 + 0.5)) if rot & 1 else (int(floor(cz + 0.5)) - (1 if rot == 2 else 0))
		return {"x": x, "z": z, "node": z * N + x, "rot": rot}
	# openings: walk out from the player over passable or openable edges, take the opening nearest the point
	var opening := [E.DOOR, E.DOOR_OPEN, E.WINDOW, E.WINDOW_BROKEN]; var walk := [E.OPEN, E.DOORWAY, E.DOOR_OPEN]
	var best = null; var bd := 1.6; var seen := {player_node: true}; var q := [[player_node, 0]]; var head := 0
	while head < q.size():
		var n: int = q[head][0]; var g: int = q[head][1]; head += 1
		for dd in 4:
			var k: int = world.edge(n, dd)
			if k in opening:
				var dist := Vector2(world.world_x(n) + DX[dd] * 0.5 - px, world.world_z(n) + DZ[dd] * 0.5 - pz).length()
				if dist < bd: bd = dist; best = {"x": n % N, "z": n / N, "node": n, "rot": dd}
			var m: int = world.neighbor(n, dd)
			if g < BUILD_REACH and m >= 0 and not seen.has(m) and k in walk: seen[m] = true; q.append([m, g + 1])
	return best


## null when the blueprint fits, else the reason the web client shows. player = {x, z, node} or null
func why_not(d: Dictionary, p, player = null):
	if p == null: return "Look at a door or window"
	if d.place == "open":
		for S in structs.values():
			var sd = defs.get(S.def)
			if sd != null and sd.place == "open" and ((S.node == p.node and S.rot == p.rot) or (world.neighbor(p.node, p.rot) == S.node and (S.rot + 2) % 4 == p.rot)): return "Already boarded up"
		return null
	if p.x < 2 or p.z < 2 or p.x > N - 5 or p.z > N - 5: return "Too close to the edge of the valley"
	var g = placed(d, p)
	if g == null: return "There is no floor there"
	var nodes: Array = g.cells if d.place == "cell" else g.edges.map(func(e): return e[0])
	var lo := 1e9; var hi := -1e9
	for n in nodes:
		var x: int = n % N; var z: int = n / N
		if x < 2 or z < 2 or x > N - 3 or z > N - 3: return "Too close to the edge of the valley"
		var f := flags_at(n)
		if f & NF.WATER: return "The ground is under water"
		if f & (NF.RAMP | NF.HOLE): return "Not on the stairs"
		var y: float = world.node_y(n); lo = minf(lo, y); hi = maxf(hi, y)
	if d.place == "edge":
		var used := {}
		for S in structs.values():
			var sd = defs.get(S.def)
			if sd == null or sd.place == "cell": continue
			var o = placed(sd, S)
			if o != null:
				for e in o.edges: used[_key(e[0], e[1])] = true
		for e in g.edges:
			var n: int = e[0]; var dd: int = e[1]
			if used.has(_key(n, dd)): return "Something is already here"
			if world.edge(n, dd) != E.OPEN: return "A wall is there already"
			if player != null and player.node == n:
				var off: float = (player.x - world.world_x(n) - DX[dd] * 0.5) if dd & 1 else (player.z - world.world_z(n) - DZ[dd] * 0.5)
				if absf(off) < 0.3: return "You are standing here"
	else:
		var used := {}
		for S in structs.values():
			var sd = defs.get(S.def)
			if sd == null or sd.place != "cell": continue
			var o = placed(sd, S)
			if o != null:
				for c in o.cells: used[c] = true
		for n in g.cells:
			if flags_at(n) & NF.BLOCKED: return "A tree is in the way" if world.tree_at(n) >= 0 else "Something is in the way"
			if used.has(n): return "Something is already here"
			if d.get("blocks", 0) and player != null and absf(player.x - world.world_x(n)) < 0.82 and absf(player.z - world.world_z(n)) < 0.82: return "You are standing here"
			for dd in 4:
				if g.cells.has(world.neighbor(n, dd)) and world.edge(n, dd) != E.OPEN: return "A wall is in the way"
	return "The ground is too steep" if hi - lo > 1.4 else null


# --- build mode ---------------------------------------------------------------

func start(id: String) -> void:
	def = defs.get(id); turn = 0; at = null; reason = null


func stop() -> void:
	def = null; at = null; reason = null


func rotate() -> void:
	turn = (turn + 1) % 4


## aim = world point under the crosshair (Vector3); player = {x, z, yaw, node}. Returns {x, z, node, rot, ok, y} or null
func update(aim: Vector3, player: Dictionary):
	if def == null: return null
	var dx: float = aim.x - player.x; var dz: float = aim.z - player.z; var dist := Vector2(dx, dz).length()
	var k := BUILD_REACH / dist if dist > BUILD_REACH else 1.0
	var rot := (rot_from_yaw(player.yaw) + turn) % 4
	at = snap(def, player.x + dx * k, player.z + dz * k, rot, player.node)
	reason = why_not(def, at, player)
	if at == null: return null
	var out: Dictionary = at.duplicate(); out.ok = reason == null; out.y = world.node_y(at.node) if at.node < N * N else 0.0
	return out


## the message that places the blueprint in hand, or the reason it can't be placed
func place_message():
	if def == null or at == null or reason != null: return {"why": reason if reason != null else "It does not fit here"}
	return {"t": "build", "body": {"id": def.id, "x": at.x, "z": at.z, "node": at.node, "rot": at.rot}}


# --- what using a structure would do (client/src/player.js structAction) -------

func action(S: Dictionary, player := {}) -> Dictionary:
	var d: Dictionary = defs[S.def]; var noise: Dictionary = data.noise
	var base := {"kind": "struct", "id": S.id, "name": d.name, "hold": 0}
	if not is_built(S):
		var hand: bool = S.def in HAND_MADE
		base.name = "%s (plan)" % d.name; base.verb = "Put together" if hand else "Hammer in"; base.act = "hammer"; base.repeat = 0.45
		base.detail = "%d of %d pieces in place. %s" % [S.done, S.need, "Quiet work" if hand else "Each blow carries %d m" % noise.hammer]
		return base
	var hp: float = S.get("hp", d.hp); var hurt := "%d%% intact" % maxi(1, roundi(hp / d.hp * 100)) if hp < d.hp * 0.98 else ""
	if d.has("store"): base.verb = "Open"; base.detail = hurt
	elif d.has("gate"): base.verb = "Close" if S.get("open", false) else "Open"; base.detail = hurt
	elif d.has("climb"): base.verb = "Climb down" if player.get("deck") == S.id else "Climb"; base.detail = hurt
	elif d.has("power"):
		var fuel: float = S.get("fuel", 0.0)
		base.verb = "Shut off" if S.get("on", false) else "Start"
		base.detail = "%s. Running, it carries %d m" % ["Fuel for %d min" % maxi(1, roundi(fuel / 60.0)) if fuel > 0 else "Out of fuel", noise[d.noise]]
	elif d.has("converts"): base.verb = "Feed and empty"; base.detail = "%s. Cutting carries %d m" % [("Cutting" if S.get("queue", 0) else "Ready") if S.get("on", false) else "No power", noise[d.noise]]
	elif d.has("needs"): base.verb = null; base.detail = "Powered" if S.get("on", false) else "No power. It needs a running generator within 30 m"
	elif d.has("cook"): base.verb = "Put out" if S.get("on", false) else "Light"; base.detail = hurt
	elif d.has("grows") or d.has("gives"):
		var stock: int = S.get("stock", 0)
		base.verb = ("Dig up" if d.has("grows") else "Collect") if stock else null
		base.detail = "%d ready" % stock if stock else ("Still growing" if d.has("grows") else "Waiting for rain")
	elif d.has("bench"): base.verb = "Work at"; base.act = "bench"; base.detail = hurt
	elif d.has("spawn"): base.verb = null; base.detail = "You can wake up here if you die"
	else: base.verb = null; base.detail = hurt if hurt else "Undamaged"
	return base


## the structure the crosshair offers, scored as findTarget does (lower is better); {} for none
func target(eye: Vector3, cam: Vector3, dir: Vector3, player: Dictionary) -> Dictionary:
	var best := {}
	for S in structs.values():
		var d = defs.get(S.def)
		if d == null: continue
		var c := centre(S)
		if Vector2(c.x - player.x, c.z - player.z).length() > 5: continue
		var px := c.x; var pz := c.z
		if d.place == "cell":
			var cells := footprint(d, S.x, S.z, S.rot).map(func(q): return Vector2(q[0] + 0.5 - HALF, q[1] + 0.5 - HALF))
			cells.sort_custom(func(a, b): return a.distance_to(Vector2(player.x, player.z)) < b.distance_to(Vector2(player.x, player.z)))
			px = cells[0].x; pz = cells[0].y
		var h := (0.7 if d.get("blocks", 0) else 0.3) if d.place == "cell" else 1.2
		var on_deck: bool = player.get("deck") == S.id
		var lift: float = player.get("y", 0.0) - c.y if on_deck else 0.0
		var at := Vector3(px, c.y + h + lift, pz)
		var s := _score(eye, cam, dir, at, 3.6, 9.0 if on_deck else 1.25)
		if s < 0 or (not best.is_empty() and s >= best.score): continue
		best = action(S, player); best.point = at; best.score = s
	return best


static func _score(eye: Vector3, cam: Vector3, dir: Vector3, at: Vector3, reach: float, slack: float) -> float:
	var v := at - eye
	if Vector2(v.x, v.z).length() > reach or absf(v.y) > 2.6: return -1.0
	var c := at - cam; var along := c.dot(dir)
	if along <= 0: return -1.0
	var off := sqrt(maxf(0.0, c.length_squared() - along * along))
	if off > slack: return -1.0
	return off / slack + v.length() * 0.12


## what to send when the player uses the target: [type, body]
func use_message(t: Dictionary) -> Array:
	if t.get("act") == "hammer": return ["hammer", {"id": t.id}]
	return ["interact", {"kind": "struct", "id": t.id}]


## cost lines for the menu: [{id, name, need, have, ok}]; inv = [[itemId, n, meta] or null, ...]
func cost_lines(id: String, inv: Array) -> Array:
	var out := []
	for item in defs[id].cost:
		var have := 0
		for q in inv:
			if q != null and q[0] == item: have += int(q[1])
		var need := int(defs[id].cost[item])
		out.append({"id": item, "name": data.items.get(item, {}).get("name", item), "need": need, "have": have, "ok": have >= need})
	return out


## how loud a blueprint is while hammered (blows of NOISE.hammer) and once it runs
func noise_of(id: String) -> Dictionary:
	var d: Dictionary = defs[id]; var units := 0
	for k in d.cost: units += int(d.cost[k])
	return {"hammer": data.noise.hammer, "blows": units, "running": data.noise[d.noise] if d.has("noise") else 0, "name": d.get("noise")}
