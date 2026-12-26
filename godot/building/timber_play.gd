## Building with real logs, the player's side: a port of client/src/timber.js (TimberPlay).
## What you are looking at, what the log on your shoulder would do, and what to send. The rules are
## timber_rules.gd (shared/timber.js), the truth is the server; this shows the truth early.
## Drawing is timber_view.gd; sounds go out through the `sound` signal for the audio module.
##
## Sends:    tpick {id}  tplace {p}  tdrop {n?, v?}  tcut {id, m, at}  ttake {id}  tdoor {id}  tfix {id}
## Receives: timber {full?, pieces, loose, carry, gone, lgone, hp, creak, steady, why, by, fly, fall, tree}, tcutfx
extends RefCounted

const Rules := preload("res://building/timber_rules.gd")
const V := preload("res://building/v3.gd")

const ARM := 3.0
const MODES := ["cut", "door", "window"]
const PROPOSE_EVERY := 0.06 # the web client asks every 0.045 s; GDScript is slower, so a little less often

signal toast(text: String, tone: String)
signal sound(name: String, at: Vector3, opts: Dictionary) # place, hammer, body_fall, splinter, door, chop, vault, pencil
signal carried(load: float, slow: float)                   # how much the shoulder load lifts the camera and slows you

var rules
var view = null            # timber_view.gd, optional
var net = null             # send(type, body) -> bool
var noise := {"chop": 45, "hammer": 30, "place": 12, "door": 14} # shared/noise.js, replaced from buildables.json
var me := -1
var loose := {}            # id -> {id, k, q, x, y, z, yaw, pit, sp?}
var carry := {}            # actor id -> [{k, q, sp?}]
var mode := "lay"
var turn := 0.0
var plan = null            # {piece, label, why, cost}
var cut = null
var cut_mode := 0
var tick := 0.0
var pending = null
var last := -9.0
var t := 0.0
var taught := {}
var blows := {}            # piece id -> {n, of, t}
var job = null             # a doorway or window begun: the logs still to cut
var g_hold := -1.0
var cost_ms := 0.0
var load := 0.0


func _init(r) -> void:
	rules = r


func mine() -> Array: return carry.get(me, [])
func busy() -> bool: return mine().size() > 0


## share of walking speed lost to the load
func slow() -> float:
	var c := mine()
	if c.is_empty(): return 0.0
	if c[0].k == "plank": return 0.1
	var q := 0
	for x in c: q += int(x.q)
	return 0.34 if q > 4 else 0.2


func fits(l: Dictionary) -> bool:
	var c := mine()
	return c.is_empty() or (c[0].k == l.k and c.size() < Rules.CARRY[l.k])


func say(text: String, tone := "") -> void: toast.emit(text, tone)


func once(k: String, text: String) -> void:
	if not taught.has(k): taught[k] = true; say(text)


func send(type: String, body: Dictionary) -> bool:
	return net != null and net.send(type, body)


static func _mid(p: Dictionary) -> Vector3:
	return Vector3((p.a[0] + p.b[0]) / 2.0, (p.a[1] + p.b[1]) / 2.0, (p.a[2] + p.b[2]) / 2.0)


# --- what the server says ------------------------------------------------------

func on_message(type: String, m: Dictionary) -> bool:
	if type == "timber": apply(m); return true
	if type == "tcutfx": chop(m); return true
	return false


func apply(m: Dictionary) -> void:
	var R = rules; var by := int(m.get("by", 0)); var is_mine := by != 0 and by == me; var why: String = str(m.get("why", ""))
	if m.get("full", false):
		R.clear(); loose.clear(); carry.clear(); pending = null
		if view: view.clear()
	var was := {}
	for id in m.get("gone", []):
		var p = R.pieces.get(int(id))
		if p == null: continue
		was[p.id] = p; R.remove(p)
		if view: view.remove_piece(p.id, why)
	var lost := []
	for id in m.get("lgone", []):
		var l = loose.get(int(id))
		if l != null:
			lost.append(l); loose.erase(int(id))
			if view: view.remove_loose(int(id))
	for p in m.get("pieces", []):
		p.id = int(p.id); var old = R.pieces.get(p.id)
		if old != null: R.remove(old)
		R.add(p)
		if view: view.set_piece(p, {"kind": "lay", "from": pending.from if (is_mine and pending != null) else null} if (why == "place" and (old == null or p.k != "door")) else {})
		if why == "place" and is_mine: pending = null
		if why == "place" and (old == null or p.k != "door"): landed(p)
	var fly: Dictionary = m.get("fly", {})
	for l in m.get("loose", []):
		l.id = int(l.id); var old = loose.get(l.id); loose[l.id] = l
		var anim := {}
		if fly.has(str(l.id)): anim = {"kind": "fly", "from": view.in_hand() if (is_mine and view) else null}
		elif old != null and why == "slump": anim = {"kind": "fall", "from_y": old.y}
		elif why == "felled": anim = {"kind": "fall", "from_y": l.y + 0.22}
		elif (why in ["cross", "split", "open"]) and (not was.is_empty() or not lost.is_empty()): anim = {"kind": "fall", "from_y": l.y + 0.1}
		if view: view.set_loose(l, anim)
		if not anim.is_empty(): thud(l)
	if why in ["cross", "split", "open"] and (not was.is_empty() or not lost.is_empty()):
		var src = was.values()[0] if not was.is_empty() else lost[0]
		var c: Vector3 = _mid(src) if src.has("a") else Vector3(src.x, src.y, src.z)
		sound.emit("splinter", c, {"r": 40, "gain": 0.8})
		if view: view.chips(c, 26)
	var cm: Dictionary = m.get("carry", {})
	for id in cm:
		var c: Array = cm[id]
		if c.size(): carry[int(id)] = c
		else: carry.erase(int(id))
		if int(id) == me: loaded(c)
	for e in m.get("hp", []):
		var p = R.pieces.get(int(e[0]))
		if p == null: continue
		var hp := float(e[1])
		if hp < p.hp:
			var c := _mid(p)
			if randf() < 0.5 and view: view.chips(c, 5)
			if hp / Rules.HP[p.k] < 0.45 and p.hp / Rules.HP[p.k] >= 0.45: sound.emit("door", c, {"r": 45, "gain": 0.9, "rate": 0.55})
		p.hp = hp
		if view: view.hurt(p)
	if m.has("creak"):
		if view: view.creak(m.creak.map(func(v): return int(v)))
		for id in m.creak.slice(0, 5):
			var p = R.pieces.get(int(id))
			if p != null: sound.emit("door", V.to_vec(p.a), {"r": 60, "gain": 1.0, "rate": 0.42 + randf() * 0.25, "delay": randf() * 0.4})
	if m.has("steady") and view: view.steady(m.steady.map(func(v): return int(v)))
	if why == "break":
		for p in was.values():
			var c := _mid(p)
			if view: view.chips(c, 40); view.dust(c, 1.4)
			sound.emit("splinter", c, {"r": 70, "gain": 1.0})
	if is_mine and (why == "pick" or why == "take"):
		sound.emit("vault", Vector3.INF, {"gain": 0.3, "rate": 0.8}); sound.emit("place", Vector3.INF, {"gain": 0.22, "rate": 1.25})
		once("carry", "On your shoulder. Look where it should go and click. R stands it up or lays it down, G puts it down")
	tick = 0.0


func loaded(c: Array) -> void:
	if c.is_empty():
		plan = null
		if view: view.show_ghost(null, Vector3.ZERO)
	elif c[c.size() - 1].k == "plank": mode = "lay"


func landed(p: Dictionary) -> void:
	var c := _mid(p)
	sound.emit("place", c, {"r": 30, "gain": 1.0, "rate": 0.74 if p.k == "log" else 1.3})
	if p.k != "log" or (not p.up and not p.flat): sound.emit("hammer", c, {"r": 45, "gain": 0.7, "delay": 0.06})
	else: sound.emit("body_fall", c, {"r": 24, "gain": 0.35, "rate": 0.8})
	if view:
		if p.get("earth") != null: view.dust(V.to_vec(p.a) + Vector3(0, 0.42, 0) if p.up else c, 1.0 if p.k == "log" else 0.4)
		else: view.chips(c, 4)


func thud(l: Dictionary, k := 1.0) -> void:
	var at := Vector3(l.x, l.y, l.z)
	sound.emit("body_fall", at, {"r": 34 * k, "gain": 0.75, "rate": 0.7 if l.k == "log" else 1.2})
	sound.emit("place", at, {"r": 30 * k, "gain": 0.7, "rate": 0.66 if l.k == "log" else 1.15})
	if view: view.dust(at - Vector3(0, 0.1, 0), k)


func chop(m: Dictionary) -> void:
	var id := int(m.id); var n := int(m.get("n", 0)); var of := int(m.get("of", 0))
	if n < of: blows[id] = {"n": n, "of": of, "t": t}
	else: blows.erase(id)
	var at := Vector3(float(m.x), float(m.y) + (Rules.R * 0.7 if m.m == "cross" else 0.0), float(m.z))
	if view: view.chips(at, 10 + n * 5)
	var rate := 0.82 if m.m == "split" else (1.25 if m.m == "spike" else 1.0 + n * 0.04)
	sound.emit("chop", at, {"r": noise.chop, "gain": 0.9, "rate": rate})


# --- keys: true = handled here ------------------------------------------------

## a: fire | aim | reload | wheel (v = +1/-1) | drop | hands | demolish. building = a blueprint is in hand
func action(a: String, v := 0.0, target := {}, building := false) -> bool:
	if building: return false
	if busy():
		match a:
			"fire": put(); return true
			"aim", "reload": flip(); return true
			"wheel": turn += v * PI / 12; tick = 0; sound.emit("pencil", Vector3.INF, {}); return true
			"drop": g_hold = 0.0; return true
			"hands": drop(true); return true
			"demolish": return true
		return false
	if a == "aim" and cut != null and cut.can_open:
		cut_mode = (cut_mode + 1) % MODES.size(); tick = 0; sound.emit("pencil", Vector3.INF, {}); return true
	if a == "demolish" and target.get("kind") == "timber" and target.has("p"):
		send("ttake", {"id": target.id}); return true
	return false


func flip() -> void:
	var c := mine()
	if c[c.size() - 1].k == "plank": turn += PI / 2
	else: mode = "stand" if mode == "lay" else "lay"
	tick = 0; sound.emit("pencil", Vector3.INF, {})


## drawing a weapon with a log on the shoulder: the log goes first
func equip(i: int) -> void:
	if busy() and i >= 0: drop(true)


func drop(all: bool, v = null) -> void:
	var c := mine()
	if c.is_empty(): return
	var body := {}
	if all: body.n = c.size()
	if v != null: body.v = v
	send("tdrop", body); sound.emit("vault", Vector3.INF, {"gain": 0.25})


func put() -> void:
	var g = plan
	if pending != null or t - last < 0.28: return
	if g == null or g.why != null:
		say(g.why if g != null and g.why != null else "Look where it should go", "bad"); return
	var piece: Dictionary = Rules.wire(g.piece)
	pending = {"t": 0.0, "from": view.in_hand() if view else null, "piece": piece} # before sending: a local yard answers at once
	if not send("tplace", {"p": piece}): pending = null; return
	last = t
	sound.emit("vault", Vector3.INF, {"gain": 0.22, "rate": 0.9})
	if view:
		view.show_ghost(null, Vector3.ZERO)
		if pending != null: view.pending(piece)
	plan = null; turn = 0.0


## the axe came down: did it land on timber? zombies = [{x, y, z, state}] near the player
func strike(player: Dictionary, zombies := []) -> bool:
	var c = cut
	if c == null or enemy_near(player, zombies): return false
	if c.get("open") == null: job = null
	elif job == null: job = {"ids": c.open.list.map(func(q): return q.p.id), "c": c.open.c, "h": c.open.h, "y0": c.open.y0, "y1": c.open.y1}
	send("tcut", {"id": c.id, "m": c.m, "at": c.get("at", 0)})
	return true


## a build tool on a damaged piece pegs it tight again
func hammer(target: Dictionary) -> bool:
	if target.get("kind") != "timber" or not target.has("p") or target.p.hp >= Rules.HP[target.p.k]: return false
	send("tfix", {"id": target.id}); return true


func enemy_near(p: Dictionary, zombies: Array) -> bool:
	var s := sin(p.yaw); var c := cos(p.yaw)
	for q in zombies:
		if q.get("state", 0) == 9 or absf(q.y - p.y) > 1.6: continue
		var x: float = q.x - p.x; var z: float = q.z - p.z; var d := Vector2(x, z).length()
		if d < 2.4 and (d < 0.6 or (x * s + z * c) / d > 0.55): return true
	return false


# --- what am I looking at --------------------------------------------------------

## along the crosshair, from level with the eyes. cam = {pos, dir, eye} as the player module's camera gives it
static func ray(cam: Dictionary) -> Dictionary:
	var d: Vector3 = cam.dir; var k: float = (cam.pos - cam.eye).length(); var o: Vector3 = cam.pos + d * k
	return {"o": [float(o.x), float(o.y), float(o.z)], "d": [float(d.x), float(d.y), float(d.z)]}


## timber under the crosshair within an arm's length -> a prompt entry, or {}
## player = {x, y, z, yaw}; hands = the held item's definition ({chop?, build?}); zombies for the axe's caution
func target(cam: Dictionary, player: Dictionary, hands: Dictionary, zombies := []) -> Dictionary:
	var R = rules; var r := ray(cam); var o: Array = r.o; var d: Array = r.d
	var near := []
	for l in loose.values():
		if absf(l.x - player.x) < 5 and absf(l.z - player.z) < 5 and not (view and view.animating(l.id)): near.append(l)
	var end := V.add(o, d, 5.0)
	var hit = R.hit(o[0], o[1], o[2], end[0], end[1], end[2]); var lo = Rules.hit_loose(near, o, d, 5.0)
	var foot := [player.x, player.y + 0.7, player.z]; var head := [player.x, player.y + 1.6, player.z]
	cut = null
	var q = null
	if hit != null and (lo == null or hit.f < lo.f):
		if Rules.seg_seg(hit.p.a, hit.p.b, foot, head).d < ARM: q = {"p": hit.p, "s": hit.s}
	elif lo != null:
		var ends := Rules.loose_ends(lo.l)
		if Rules.seg_seg(ends[0], ends[1], foot, head).d < ARM: q = {"l": lo.l, "s": lo.s}
	if busy() and q != null and (q.p.k != "door" if q.has("p") else not fits(q.l)): q = null # arms full: only a door or one more log is any use
	var axe: bool = hands.get("chop", 0) != 0
	if job != null and not busy() and axe and Vector2(job.c[0] - player.x, job.c[2] - player.z).length() < 3.6: # an opening begun: the next log is still meant
		var c := Rules.seg_seg([job.c[0], job.y0, job.c[2]], [job.c[0], job.y1, job.c[2]], o, V.add(o, d, 6.0))
		if c.d < job.h + 0.1:
			var P = null
			for i in job.ids:
				if R.pieces.has(i): P = R.pieces[i]; break
			if P != null: q = {"p": P, "s": P.len / 2.0, "job": true}
			else: job = null
	else: job = null
	if q == null: # the crosshair slides past a log at your feet: take the nearest one in front
		var b = null
		for l in near:
			var ends := Rules.loose_ends(l); var c := Rules.seg_seg(ends[0], ends[1], o, V.add(o, d, 4.0))
			if c.d < 0.55 and (b == null or c.d < b.d) and Vector2(c.x[0] - player.x, c.x[2] - player.z).length() < 2.3: b = {"d": c.d, "l": l, "s": c.s * l.q * Rules.QL}
		if b != null and not axe and (not busy() or fits(b.l)): q = b
		if q == null: return {}
	var w: Dictionary = q.p if q.has("p") else q.l
	var name: String = Rules.size_word(w) if w.k != "door" else "door"
	if axe and not busy() and not enemy_near(player, zombies):
		var wall = R.opening_at(q.p, q.s, "door") if q.has("p") else null
		if wall != null and wall.tall < 3 and not q.get("job", false): wall = null
		var cmode: String = MODES[cut_mode] if (wall != null or q.get("job", false)) else "cut"
		var c = null
		if cmode != "cut":
			var open = R.opening_at(q.p, q.s, cmode)
			if open != null: c = {"m": cmode, "at": 0, "open": open}
		if c == null:
			var wc: Dictionary = w if q.has("p") else _flat(w)
			c = Rules.cut_at(wc, q.s)
		if c != null:
			var theirs: bool = q.has("p") and not friendly(w)
			cut = c.duplicate(); cut.id = w.id; cut.k = w.k; cut.q = w.q; cut.ends = [w.a, w.b] if q.has("p") else Rules.loose_ends(w); cut.near = q.s > w.q * Rules.QL / 2; cut.can_open = wall != null or q.get("job", false)
			var key: int = c.open.list[0].p.id if c.get("open") != null else w.id
			var b = blows.get(key); var done: int = b.n if b != null else 0
			var left: int = (c.open.list.size() * 2 - done) if c.get("open") != null else (int(c.blows) - done)
			var detail := "%d %s, each carries %d m" % [left, "blow" if left == 1 else "blows", noise.chop]
			if wall != null: detail += ". Right mouse: %s" % ["doorway", "window", "single cut"][cut_mode]
			var e := {"kind": "timber", "id": w.id, "name": _cut_name(cut), "verb": null, "cut": true, "detail": detail}
			if q.has("p"): e.p = q.p
			else: e.l = q.l
			if theirs: e.name = "Hack at it"; e.detail = "Not yours: the axe only breaks it, nothing to carry off. Each blow carries %d m" % noise.chop; e.steal = true
			return e
	if q.has("l"): return {"kind": "timber", "id": w.id, "l": w, "name": name, "verb": "Shoulder", "hold": 0, "detail": "Quiet work. Two at most" if w.k == "log" else "You can carry eight"}
	var hurt := "%d%% intact" % maxi(1, roundi(w.hp / Rules.HP[w.k] * 100)) if w.hp < Rules.HP[w.k] * 0.97 else ""
	if w.k == "door": return {"kind": "timber", "id": w.id, "p": w, "name": "door", "verb": "Close" if w.get("open", false) else "Open", "hold": 0, "detail": hurt if hurt != "" else "Carries %d m" % noise.door}
	var load_n: int = R.dependents([w.id]).size()
	if hands.get("build", 0) and hurt != "": return {"kind": "timber", "id": w.id, "p": w, "name": "Peg the %s tight again" % name, "verb": null, "detail": "%s. Each blow carries %d m" % [hurt, noise.hammer]}
	var parts := []
	if hurt != "": parts.append(hurt)
	if load_n: parts.append("Carries %d %s" % [load_n, "piece" if load_n == 1 else "pieces"])
	return {"kind": "timber", "id": w.id, "p": w, "name": name, "verb": "Take back", "hold": 0.7, "detail": ". ".join(parts)}


## who may cut it into wood: the server's rule (PR #1) is the owner or an ally; we know only the owner
func friendly(p: Dictionary) -> bool:
	var own := int(p.get("own", 0))
	return own == 0 or own == me


static func _flat(l: Dictionary) -> Dictionary:
	var w := l.duplicate(); w.up = false; return w


static func _cut_name(c: Dictionary) -> String:
	match c.m:
		"cross": return "Cut it in half" if (c.q == 4 and c.at == 2) else "Cut off a %s" % Rules.size_word({"k": "log", "q": mini(c.at, c.q - c.at)})
		"split": return "Split it into planks"
		"spike": return "Sharpen the top"
		"door": return "Cut a doorway"
		"window": return "Cut a window"
	return ""


## the player used the thing the prompt offered
func interact(t: Dictionary) -> void:
	if t.has("l"): send("tpick", {"id": t.id})
	elif t.p.k == "door": send("tdoor", {"id": t.id})
	else: send("ttake", {"id": t.id})


# --- every frame ---------------------------------------------------------------------

## cam = {pos, dir, eye}; player = {x, y, z, yaw}; playing = the game has the keys and mouse
## drop_down = the drop key is held this frame
func update(dt: float, cam: Dictionary, player: Dictionary, playing: bool, drop_down := false) -> void:
	t += dt; var c := mine()
	var want := (0.95 if (c.size() and c[0].k == "log") else (0.5 if c.size() else 0.0))
	load += (want - load) * (1.0 - exp(-dt * 5)); carried.emit(load, slow())
	if pending != null:
		pending.t += dt
		if pending.t > 1.2:
			pending = null
			if view: view.pending(null)
	if g_hold >= 0:
		if drop_down: g_hold += dt
		else:
			var far := g_hold > 0.28; g_hold = -1.0
			if far:
				var d: Vector3 = cam.dir; drop(false, [V.r3(d.x), V.r3(d.y + 0.1), V.r3(d.z)])
			else: drop(false)
	if not playing or c.is_empty():
		if plan != null:
			plan = null
			if view: view.show_ghost(null, Vector3.ZERO)
		if view: view.show_cut(cut if playing else null)
		if not playing: cut = null
		return
	cut = null
	if view: view.show_cut(null)
	tick -= dt
	if tick <= 0 and pending == null:
		tick = PROPOSE_EVERY
		var top: Dictionary = c[c.size() - 1]; var n := 0
		for q in c:
			if q.k == top.k and int(q.q) == int(top.q): n += 1
		var r := ray(cam); var t0 := Time.get_ticks_usec()
		var g = rules.propose({"k": top.k, "q": int(top.q), "n": n}, "lay" if top.k == "plank" else mode, r.o, r.d, player.yaw, turn, {"x": player.x, "y": player.y, "z": player.z})
		cost_ms = (Time.get_ticks_usec() - t0) / 1000.0
		if g != null and g.why == null and Rules.seg_seg(g.piece.a, g.piece.b, [player.x, player.y + 0.8, player.z], [player.x, player.y + 1.6, player.z]).d > Rules.REACH - 0.15: g.why = "Too far away"
		if g != null: g.sp = top.get("sp", 0)
		plan = g
		if view: view.show_ghost(g, Vector3(player.x, player.y + 1.5, player.z))


## what the carry prompt says: {what, note, why: bool, loud: bool, keys: [[action, label]]} or {}
func prompt() -> Dictionary:
	var g = plan; var c := mine()
	if g == null or c.is_empty(): return {}
	var p: Dictionary = g.piece; var lbl: String = g.label
	var loud: int = noise.hammer if (p.k != "log" or lbl.contains("Brace") or lbl.contains("rafter") or lbl.contains("climbing") or lbl.contains("ramp")) else noise.place
	var top: Dictionary = c[c.size() - 1]
	return {"what": g.why if g.why != null else lbl, "note": lbl if g.why != null else "Carries %d m" % loud, "why": g.why != null, "loud": g.why == null and loud > 30,
		"keys": [["fire", "Hang it" if p.k == "door" else "Place"], ["reload", "Turn" if top.k == "plank" else ("Stand it up" if mode == "lay" else "Lay it down")], ["slot_next", "Angle"], ["drop", "Put down, hold to throw"]]}
