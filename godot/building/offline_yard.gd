## A small stand-in for the server's building rules, so building can be tried without `npm start`
## (the practice yard, and the game started with `offline`). It answers the same messages with the same
## replies as server/game/timber.js and server/game/structs.js, judged by the same rules, but simpler:
## no materials needed, cuts take their blows, a piece taken away drops what it held at once. The real
## server stays the authority whenever one is connected.
extends RefCounted

const Rules := preload("res://building/timber_rules.gd")
const V := preload("res://building/v3.gd")

signal message(type: String, msg: Dictionary)

var me := 1
var T                       # the yard's own copy of the timber (the client keeps another, as with the server)
var loose := {}
var carry: Array = []
var structs := {}
var defs := {}
var cuts := {}              # piece id -> {m, at, n}
var player := Callable()    # -> {x, y, z, yaw}
var _id := 5000
var _stocked := false


func _init(world, buildables: Dictionary) -> void:
	T = Rules.new(world); T.raster_on = false # the client's copy closes the cell edges; once is enough
	defs = buildables


func next_id() -> int:
	_id += 1; return _id


func _p() -> Dictionary:
	return player.call() if player.is_valid() else {"x": 0.0, "y": 0.0, "z": 0.0, "yaw": 0.0}


func say(m: Dictionary) -> void:
	message.emit("timber", m)


## wood lying around to start with: a few logs and planks in front of (x, z)
func stock(x: float, z: float, yaw := 0.0) -> void:
	var out := []
	for i in 6:
		var a := yaw + 0.25 * (i - 2.5); var d := 3.0 + i * 0.55
		out.append(_lay({"k": "log", "q": 4}, x + sin(a) * d, z + cos(a) * d, yaw + PI / 2 + 0.1 * i))
	for i in 8: out.append(_lay({"k": "plank", "q": 4}, x + sin(yaw - 0.9) * 3 + i * 0.05, z + cos(yaw - 0.9) * 3, yaw))
	for i in 2: out.append(_lay({"k": "log", "q": 2}, x + sin(yaw + 1.0) * 3.2, z + cos(yaw + 1.0) * 3.2 + i * 0.4, yaw))
	if not _stocked: # the first time is the snapshot a server sends on joining
		_stocked = true
		say({"full": true, "pieces": T.pieces.values().map(func(p): return Rules.view(p)), "loose": loose.values().map(func(l): return _view_loose(l)), "carry": {str(me): carry}})
	else: say({"loose": out.map(func(l): return _view_loose(l)), "why": "drop"})


func _lay(w: Dictionary, x: float, z: float, yaw: float) -> Dictionary:
	var l := {"id": next_id(), "k": w.k, "q": int(w.q), "x": x, "z": z, "yaw": yaw, "pit": 0.0}
	if w.get("sp", 0): l.sp = 1
	l.y = T.ground(x, z) + (Rules.R if w.k == "log" else Rules.PT / 2.0) + (0.06 * (loose.size() % 3) if w.k == "plank" else 0.0)
	loose[l.id] = l
	return l


static func _view_loose(l: Dictionary) -> Dictionary:
	var v := {"id": l.id, "k": l.k, "q": l.q, "x": V.r3(l.x), "y": V.r3(l.y), "z": V.r3(l.z), "yaw": V.r3(l.yaw), "pit": V.r3(l.get("pit", 0.0))}
	if l.get("sp", 0): v.sp = 1
	return v


# --- the client's messages ---------------------------------------------------------

## returns true when the yard handled the message
func send(t: String, m: Dictionary) -> bool:
	var why = null
	match t:
		"tpick": why = _pick(int(m.id))
		"tplace": why = _place(m.p)
		"tdrop": why = _drop(m)
		"ttake": why = _take(int(m.id))
		"tdoor": why = _door(int(m.id))
		"tfix": why = _fix(int(m.id))
		"tcut": why = _cut(m)
		"build": why = _build(m)
		"hammer": why = _hammer(int(m.id))
		"demolish": why = _demolish(int(m.id))
		"interact":
			if m.kind == "struct": why = _use(int(m.id))
			elif m.kind == "car": message.emit("toast", {"text": ["Nothing useful", "Found 2 Scrap Metal", "Found 1 Cloth"][randi() % 3], "tone": "good"})
			else: return false
		_: return false
	if why != null: message.emit("toast", {"text": why, "tone": "bad"})
	return true


func _pick(id: int):
	var l = loose.get(id)
	if l == null: return "Nothing to pick up"
	if carry.size() and (carry[0].k != l.k or carry.size() >= Rules.CARRY[l.k]): return "Your arms are full"
	loose.erase(id); var c := {"k": l.k, "q": l.q}
	if l.get("sp", 0): c.sp = 1
	carry.append(c); say({"lgone": [id], "carry": {str(me): carry}, "why": "pick", "by": me})
	return null


func _place(p: Dictionary):
	if carry.is_empty(): return "Nothing on your shoulder"
	var top: Dictionary = carry[carry.size() - 1]
	if p.k != "door" and (p.k != top.k or int(p.q) != int(top.q)): return "That is not what you carry"
	if p.k == "door" and (top.k != "plank" or carry.size() < 4): return "A door takes four planks"
	var q := {"k": p.k, "q": int(p.q), "a": V.r3a(p.a), "b": V.r3a(p.b)}
	for k in ["u", "h"]:
		if p.has(k): q[k] = p[k]
	if top.get("sp", 0) and p.k == "log": q.sp = 1
	var why = T.check(q)
	if why != null: return why
	q.id = next_id(); q.hp = Rules.HP[q.k]; q.own = me
	if p.k == "door":
		for i in 4: carry.pop_back()
	else: carry.pop_back()
	T.add(q)
	say({"pieces": [Rules.view(q)], "carry": {str(me): carry}, "why": "place", "by": me})
	return null


func _drop(m: Dictionary):
	if carry.is_empty(): return null
	var n := mini(carry.size(), int(m.get("n", 1))); var p := _p(); var out := []
	for i in n:
		var c: Dictionary = carry.pop_back(); var a: float = p.yaw + (i - n / 2.0) * 0.2
		var d := 1.2 if not m.has("v") else 3.5
		out.append(_lay(c, p.x + sin(a) * d, p.z + cos(a) * d, p.yaw + PI / 2))
	say({"loose": out.map(func(l): return _view_loose(l)), "carry": {str(me): carry}, "why": "drop", "by": me})
	return null


func _take(id: int):
	var q = T.pieces.get(id)
	if q == null: return "Nothing there"
	if q.get("own", 0) and q.own != me: return "That is not yours to take"
	var room: bool = q.k != "door" and (carry.is_empty() or (carry[0].k == q.k and carry.size() < Rules.CARRY[q.k]))
	var under: Array = q.under.keys(); T.remove(q)
	var gone := [id]; var lay := []
	if room:
		var c := {"k": q.k, "q": q.q}
		if q.get("sp", 0): c.sp = 1
		carry.append(c)
	else:
		var mid := V.mix(q.a, q.b, 0.5); lay.append(_lay({"k": q.k if q.k != "door" else "plank", "q": q.q}, mid[0], mid[2], atan2(q.dir[0], q.dir[2])))
	for f in T.settle(under):
		T.remove(f); gone.append(f.id); var mid := V.mix(f.a, f.b, 0.5)
		lay.append(_lay({"k": f.k if f.k != "door" else "plank", "q": f.q}, mid[0], mid[2], atan2(f.dir[0], f.dir[2])))
	say({"gone": gone, "loose": lay.map(func(l): return _view_loose(l)), "carry": {str(me): carry}, "why": "take", "by": me})
	return null


func _door(id: int):
	var q = T.pieces.get(id)
	if q == null or q.k != "door": return "No door there"
	q.open = not q.get("open", false); say({"pieces": [Rules.view(q)], "why": "door", "by": me})
	return null


func _fix(id: int):
	var q = T.pieces.get(id)
	if q == null: return "Nothing there"
	q.hp = minf(Rules.HP[q.k], q.hp + Rules.HP[q.k] * 0.25); say({"hp": [[id, roundi(q.hp)]], "why": "fix", "by": me})
	return null


func _cut(m: Dictionary):
	var id := int(m.id); var q = T.pieces.get(id); var l = loose.get(id) if q == null else null
	if q == null and l == null: return "Nothing to cut"
	if q != null and q.get("own", 0) and q.own != me: # a stranger's timber: the axe only wears it down (PR #1)
		q.hp -= 60.0; var at := V.mix(q.a, q.b, 0.5)
		message.emit("tcutfx", {"id": id, "m": "hack", "at": 0, "x": at[0], "y": at[1], "z": at[2], "n": 0, "of": 0, "by": me})
		if q.hp <= 0: T.remove(q); say({"gone": [id], "why": "break", "by": me})
		else: say({"hp": [[id, roundi(q.hp)]], "by": me})
		return null
	var mm: String = m.m; var need: int = Rules.BLOWS.get("open" if mm in ["door", "window"] else mm, 3)
	var job: Dictionary = cuts.get(id, {"m": mm, "at": int(m.get("at", 0)), "n": 0})
	if job.m != mm or job.at != int(m.get("at", 0)): job = {"m": mm, "at": int(m.get("at", 0)), "n": 0}
	job.n += 1; cuts[id] = job
	var ends: Array = [q.a, q.b] if q != null else Rules.loose_ends(l)
	var spot := V.mix(ends[0], ends[1], float(job.at) / (q if q != null else l).q if mm == "cross" else 0.5)
	message.emit("tcutfx", {"id": id, "m": mm, "at": job.at, "x": spot[0], "y": spot[1], "z": spot[2], "n": job.n, "of": need, "by": me})
	if job.n < need: return null
	cuts.erase(id)
	var src: Dictionary = q if q != null else {"k": l.k, "q": l.q, "a": ends[0], "b": ends[1], "sp": l.get("sp", 0)}
	if mm in ["door", "window"]:
		var o = T.opening_at(q, q.len / 2.0, mm) if q != null else null
		if o == null: return "That wall cannot be opened there"
		var gone := []; var add := []; var lay := []
		for c in o.list:
			var parts := Rules.cut_out(c.p, c.from, c.to); T.remove(c.p); gone.append(c.p.id)
			for k in parts.keep:
				k.id = next_id(); k.hp = Rules.HP.log; k.own = me; T.add(k); add.append(Rules.view(k))
			var mid := V.mix(parts.out.a, parts.out.b, 0.5); lay.append(_lay({"k": "log", "q": parts.out.q}, mid[0] - c.p.dir[2] * 0.8, mid[2] + c.p.dir[0] * 0.8, atan2(c.p.dir[0], c.p.dir[2])))
		say({"gone": gone, "pieces": add, "loose": lay.map(func(x): return _view_loose(x)), "why": "open", "by": me})
		return null
	var parts = Rules.cut_piece(src, mm, int(job.at))
	if parts == null: return "Bad cut"
	if q != null and mm == "spike":
		q.sp = 1; say({"pieces": [Rules.view(q)], "why": "spike", "by": me}); return null
	if q != null: T.remove(q)
	else: loose.erase(id)
	var lay := []
	for p in parts:
		var mid := V.mix(p.a, p.b, 0.5); var dir := V.norm(V.sub(p.b, p.a))
		lay.append(_lay(p, mid[0], mid[2], atan2(dir[0], dir[2])))
	say({"gone": [id] if q != null else [], "lgone": [id] if q == null else [], "loose": lay.map(func(x): return _view_loose(x)), "why": mm, "by": me})
	return null


# --- blueprints ------------------------------------------------------------------------

func _build(m: Dictionary):
	var d = defs.get(m.id)
	if d == null: return "Unknown structure"
	var need := 0
	for k in d.cost: need += int(d.cost[k])
	var S := {"id": next_id(), "def": m.id, "x": int(m.x), "z": int(m.z), "node": int(m.node), "rot": int(m.rot), "y": null, "done": 0, "need": need, "hp": float(d.hp) * 0.1, "owner": me, "on": false, "open": false}
	structs[S.id] = S; message.emit("struct", S.duplicate())
	return null


func _hammer(id: int):
	var S = structs.get(id)
	if S == null: return "Nothing to hammer"
	if S.done >= S.need: return "It is finished"
	S.done += 1; S.hp = float(defs[S.def].hp) * maxf(0.1, float(S.done) / S.need)
	message.emit("struct", S.duplicate())
	return null


func _demolish(id: int):
	if not structs.has(id): return "Nothing to tear down"
	structs.erase(id); message.emit("structGone", {"id": id})
	return null


func _use(id: int):
	var S = structs.get(id)
	if S == null: return "Nothing there"
	if S.done < S.need: return _hammer(id)
	var d: Dictionary = defs[S.def]
	if d.has("gate"): S.open = not S.open
	elif d.has("cook") or d.has("power"): S.on = not S.on
	else: return null
	message.emit("struct", S.duplicate())
	return null
