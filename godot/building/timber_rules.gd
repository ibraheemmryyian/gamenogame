## Freeform timber rules: a line-for-line GDScript port of shared/timber.js.
## The server stays the judge. The client runs these rules so the ghost, the
## prompt and "why not" show the server's answer before the round trip.
## Left out on purpose (server only): the dead's targeting and wall-holding. `push` treats broken windows as solid (the web client's
## lenient window case needs the nav edges).
##
## A piece is a Dictionary {id, k, q, a:[x,y,z], b:[x,y,z], hp, u?, sp?, h?, open?, own?}.
## The world is any object with:
##   height_at(x, z) -> float
##   ground_cell(x, z) -> int            (cz * N + cx)
##   building_of(cell) -> int            (-1 = outside)
##   cell_flags(cell) -> int             (NF bits)
##   tree_at(cell) -> int                (-1 = none)
##   tree_info(id) -> {x, z, s}
##   haven() -> {x, z, r} in cell coords, or null
##   raycast_static(x0, y0, z0, x1, y1, z1) -> float  (fraction, 1 = clear)
## and, for the cell edges the wood closes (so blueprints see log walls, as on the web client):
##   building_of(cell), edge(cell, dir) -> int, set_edge(cell, dir, kind), world_x(cell), world_z(cell)
extends RefCounted

const V := preload("res://building/v3.gd")

const N := 1536
const HALF := 768.0
const NF_BLOCKED := 1
const NF_WATER := 64
const EDGE_OPEN := 0
const EDGE_WINDOW_BROKEN := 6
const EDGE_STRUCT := 8
const DX := [0, 1, 0, -1]
const DZ := [-1, 0, 1, 0]
const EXT := 0.2

const R := 0.175
const D := R * 2.0
const QL := 0.8
const SINK := 0.4
const PW := 0.3
const PT := 0.06
const CARRY := {"log": 2, "plank": 8}
const REACH := 5.6
const STEP := 0.46
const SPAN := QL * 4.0 - 0.4
const HP := {"log": 480.0, "plank": 90.0, "door": 460.0}
const BLOWS := {"cross": 3, "split": 3, "spike": 3, "open": 2}
const TOL := 0.07
const GTOL := 0.26
const B := 2.0
const BN := 768
const NOTCH := 0.2

var world
var pieces := {}      # id -> piece
var grid := {}        # cell key -> {id: piece}, in the order pieces arrived
var stamp := 0
var box = null        # [x0, z0, x1, z1, ytop]
var owned := {}       # cell*4+dir -> the closed edge {kind, g, h, wall, segs, px, pz, main}
var low := {}         # cell -> a floor low enough for the dead to walk onto
var raster_on := false
var stood = null
var last_cands: Array = []

# propose() working state
var _A: Array
var _ray: Array
var _want: Array
var _cands: Array
var _hk: Dictionary
var _len := 0.0
var _rp := 0.0


func _init(w = null) -> void:
	world = w
	raster_on = w != null and w.has_method("set_edge")


func clear() -> void:
	for k in owned:
		if owned[k].main and raster_on: world.set_edge(k >> 2, k & 3, EDGE_OPEN)
	pieces.clear(); grid.clear(); owned.clear(); low.clear(); box = null


# --- small things -----------------------------------------------------------

static func mass(p: Dictionary) -> float:
	if p.k == "log": return p.q * 4.0
	if p.k == "plank": return float(p.q)
	if p.k == "door": return 16.0
	return NAN


static func length_of(p: Dictionary) -> float:
	if p.k == "door": return V.hyp2(p.b[0] - p.a[0], p.b[2] - p.a[2])
	return p.q * QL


static func size_word(p: Dictionary) -> String:
	if p.k == "plank": return "plank" if p.q == 4 else "short plank"
	return ["", "quarter log", "half log", "long log", "log"][int(p.q)]


## the fields that travel and are saved
static func view(p: Dictionary) -> Dictionary:
	var v := {"id": p.id, "k": p.k, "q": p.q, "a": p.a, "b": p.b, "hp": V.jround(p.get("hp", 0.0))}
	if p.has("u") and p.u != null: v.u = p.u
	if p.get("sp", false): v.sp = 1
	if p.k == "door": v.h = p.h; v.open = bool(p.get("open", false))
	if p.get("own", 0): v.own = p.own
	return v


## the piece as the client sends it in tplace: no derived fields
static func wire(p: Dictionary) -> Dictionary:
	var v := {"k": p.k, "q": p.q, "a": V.r3a(p.a), "b": V.r3a(p.b)}
	if p.k == "plank" and p.has("u"): v.u = p.u
	if p.k == "door": v.h = p.h
	if p.get("sp", false): v.sp = 1
	return v


static func _clamp(v: float, a: float, b: float) -> float:
	return a if v < a else (b if v > b else v)


static func _or1(v: float) -> float:
	return v if v != 0.0 else 1.0


## closest approach of two segments: {d, s, t, x, y}
static func seg_seg(p1: Array, q1: Array, p2: Array, q2: Array) -> Dictionary:
	var d1 := V.sub(q1, p1); var d2 := V.sub(q2, p2); var r := V.sub(p1, p2)
	var a := V.dot(d1, d1); var e := V.dot(d2, d2); var f := V.dot(d2, r); var c := V.dot(d1, r); var b := V.dot(d1, d2)
	var den := a * e - b * b
	var s := _clamp((b * f - c * e) / den, 0, 1) if den > 1e-9 * a * e else 0.5
	var t := (b * s + f) / e
	if t < 0: t = 0; s = _clamp(-c / a, 0, 1)
	elif t > 1: t = 1; s = _clamp((b - c) / a, 0, 1)
	var x := V.add(p1, d1, s); var y := V.add(p2, d2, t)
	return {"d": V.length(V.sub(x, y)), "s": s, "t": t, "x": x, "y": y}


## derived fields: len, dir, up, flat, r, w (planks). Uprights point up.
static func shape(p: Dictionary) -> Dictionary:
	p.len = length_of(p); p.dir = V.norm(V.sub(p.b, p.a))
	p.up = absf(p.dir[1]) > 0.97 and p.k != "door"
	p.flat = absf(p.dir[1]) < 0.26 and p.k != "door"
	p.r = R if p.k == "log" else PT / 2.0
	if p.k == "plank":
		if not p.has("u") or p.u == null: p.u = [0.0, 1.0, 0.0]
		p.w = V.norm(V.cross(p.dir, p.u))
	if p.up and p.b[1] < p.a[1]:
		var a = p.a; p.a = p.b; p.b = a; p.dir = V.neg(p.dir)
	return p


## distance from a point to the surface of a piece (negative inside)
static func surf(S: Dictionary, x: Array) -> float:
	var m := V.sub(x, S.a); var s := V.dot(m, S.dir)
	if S.k == "plank":
		var n: Array = S.u
		var a := maxf(0, maxf(-s, s - S.len)); var b := maxf(0, absf(V.dot(m, S.w)) - PW / 2.0); var c := absf(V.dot(m, n)) - PT / 2.0
		return V.hyp3(a, b, maxf(0, c)) if (a != 0.0 or b != 0.0) else c
	var cc := V.add(S.a, S.dir, _clamp(s, 0, S.len))
	return V.length(V.sub(x, cc)) - S.r


# --- index ------------------------------------------------------------------

func _cells(p: Dictionary, pad: float) -> Array:
	var out := []
	var x0: float = minf(p.a[0], p.b[0]) - pad + HALF; var x1: float = maxf(p.a[0], p.b[0]) + pad + HALF
	var z0: float = minf(p.a[2], p.b[2]) - pad + HALF; var z1: float = maxf(p.a[2], p.b[2]) + pad + HALF
	for j in range(int(floor(z0 / B)), int(floor(z1 / B)) + 1):
		for i in range(int(floor(x0 / B)), int(floor(x1 / B)) + 1):
			out.append(j * BN + i)
	return out


## pieces whose footprint comes within the box, in the order the JS rules see them
func near(x0: float, z0: float, x1: float, z1: float) -> Array:
	stamp += 1; var st := stamp; var out := []
	for j in range(int(floor((z0 + HALF) / B)), int(floor((z1 + HALF) / B)) + 1):
		for i in range(int(floor((x0 + HALF) / B)), int(floor((x1 + HALF) / B)) + 1):
			var g = grid.get(j * BN + i)
			if g == null: continue
			for p in g.values():
				if p.get("stamp", -1) != st: p.stamp = st; out.append(p)
	return out


func around(p: Dictionary, pad := 0.5) -> Array:
	var out := []
	for q in near(minf(p.a[0], p.b[0]) - pad, minf(p.a[2], p.b[2]) - pad, maxf(p.a[0], p.b[0]) + pad, maxf(p.a[2], p.b[2]) + pad):
		if not is_same(q, p): out.append(q)
	return out


## put a piece in, link its contacts and close the cell edges it walls off. Returns the cells whose edges changed.
func add(p: Dictionary) -> Array:
	p.id = int(p.id); p.q = int(p.q); shape(p); pieces[p.id] = p; p.on = {}; p.under = {}; p.ok = true
	for k in _cells(p, 0.25):
		if not grid.has(k): grid[k] = {}
		grid[k][p.id] = p
	p.earth = _earth(p)
	if box == null: box = [1e9, 1e9, -1e9, -1e9, -1e9]
	box[0] = minf(box[0], minf(p.a[0], p.b[0])); box[1] = minf(box[1], minf(p.a[2], p.b[2]))
	box[2] = maxf(box[2], maxf(p.a[0], p.b[0])); box[3] = maxf(box[3], maxf(p.a[2], p.b[2]))
	box[4] = maxf(box[4], maxf(maxf(p.a[1], p.b[1]), p.a[1] + p.h if p.k == "door" else -1e9))
	for S in around(p):
		var c = contact(p, S)
		if c != null: p.on[S.id] = c; S.under[p.id] = true
		var e = contact(S, p)
		if e != null: S.on[p.id] = e; p.under[S.id] = true
	return raster(p) if raster_on else []


func remove(p: Dictionary) -> Array:
	pieces.erase(p.id)
	for k in _cells(p, 0.25):
		var g = grid.get(k)
		if g == null: continue
		g.erase(p.id)
		if g.is_empty(): grid.erase(k)
	for id in p.on.keys():
		var q = pieces.get(id)
		if q != null: q.under.erase(p.id)
	for id in p.under.keys():
		var q = pieces.get(id)
		if q != null: q.on.erase(p.id)
	return raster(p) if raster_on else []


# --- nav: which cell edges the timber closes ----------------------------------

func owns(n: int, d: int) -> bool:
	return owned.has(n * 4 + d)


func raster(p: Dictionary) -> Array:
	var w = world; var pad = 1.6
	var x0 = int(floor(minf(p.a[0], p.b[0]) - pad + HALF)); var x1 = int(floor(maxf(p.a[0], p.b[0]) + pad + HALF))
	var z0 = int(floor(minf(p.a[2], p.b[2]) - pad + HALF)); var z1 = int(floor(maxf(p.a[2], p.b[2]) + pad + HALF))
	var list = near(x0 - HALF, z0 - HALF, x1 + 1 - HALF, z1 + 1 - HALF); var changed = []
	var lines = _lines(list)
	for z in range(z0, z1 + 1):
		for x in range(x0, x1 + 1): _low_floor(z * N + x, list)
	for z in range(z0, z1 + 1):
		for x in range(x0, x1 + 1):
			for d in [1, 2]:
				var n = z * N + x; var m = n + (1 if d == 1 else N)
				if x < 1 or z < 1 or x >= N - 2 or z >= N - 2 or w.building_of(n) >= 0 or w.building_of(m) >= 0: continue
				var k = n * 4 + d; var was = owned.get(k)
				if was == null and w.edge(n, d) != EDGE_OPEN: continue
				var e = _edge(n, d, lines); var kind: int = e.kind if e != null else EDGE_OPEN
				if e != null:
					e.main = true; owned[k] = e; var back: Dictionary = e.duplicate(); back.main = false; owned[m * 4 + (d + 2) % 4] = back
				elif was != null:
					owned.erase(k); owned.erase(m * 4 + (d + 2) % 4)
				if (was.kind if was != null else EDGE_OPEN) != kind: w.set_edge(n, d, kind); changed.append(n)
	return changed


## ground plan of a set of pieces as segments; uprights a body cannot pass between are joined
func _lines(list: Array) -> Array:
	var out = []; var ups = []
	for p in list:
		if p.up: ups.append(p)
		elif p.k != "door" or not p.get("open", false):
			var door: bool = p.k == "door"
			out.append({"ax": p.a[0], "az": p.a[2], "bx": p.b[0], "bz": p.b[2], "ay": p.a[1], "by": p.b[1], "lo": 0.0 if door else -p.r, "hi": p.h if door else p.r, "ids": [p.id], "ext": 0.05 if door else EXT})
	for i in ups.size():
		for j in range(i + 1, ups.size()):
			var a: Dictionary = ups[i]; var b: Dictionary = ups[j]; var d = V.hyp2(a.a[0] - b.a[0], a.a[2] - b.a[2])
			if d < 0.05 or d > 0.78 or minf(a.b[1], b.b[1]) < maxf(a.a[1], b.a[1]): continue
			var lo = maxf(a.a[1], b.a[1]); var hi = minf(a.b[1], b.b[1])
			out.append({"ax": a.a[0], "az": a.a[2], "bx": b.a[0], "bz": b.a[2], "ay": lo, "by": lo, "lo": 0.0, "hi": hi - lo, "ids": [a.id, b.id], "ext": EXT, "up": true})
	return out


func _edge(n: int, d: int, lines: Array):
	var w = world; var x0: float = w.world_x(n); var z0: float = w.world_z(n); var x1 = x0 + DX[d]; var z1 = z0 + DZ[d]; var iv = []
	for l in lines:
		var ux: float = l.bx - l.ax; var uz: float = l.bz - l.az; var L = V.hyp2(ux, uz)
		if L < 0.05: continue
		var s0 = (ux * (z0 - l.az) - uz * (x0 - l.ax)) / L; var s1 = (ux * (z1 - l.az) - uz * (x1 - l.ax)) / L
		if (s0 >= 0) == (s1 >= 0): continue
		var k = s0 / (s0 - s1); var px = x0 + (x1 - x0) * k; var pz = z0 + (z1 - z0) * k
		var t = ((px - l.ax) * ux + (pz - l.az) * uz) / (L * L)
		if t < -l.ext / L or t > 1 + l.ext / L: continue
		var y: float = l.ay + (l.by - l.ay) * _clamp(t, 0, 1)
		iv.append({"lo": y + l.lo, "hi": y + l.hi, "l": l, "px": px, "pz": pz, "i": iv.size()})
	if iv.is_empty(): return null
	iv.sort_custom(func(a, b): return a.lo < b.lo or (a.lo == b.lo and a.i < b.i))
	var m = n + (1 if d == 1 else N)
	var g = maxf(ground(iv[0].px, iv[0].pz), minf(low.get(n, -1e9), low.get(m, -1e9)))
	var at = g; var st = {"best": EDGE_STRUCT}; var top = g; var wall = []
	var gap = func(lo: float, hi: float) -> void:
		var h = hi - lo; var b = lo - g
		if b <= 0.55 and h >= 1.35: st.best = EDGE_OPEN
		elif b <= 1.25 and h >= 0.65 and st.best != EDGE_OPEN: st.best = EDGE_WINDOW_BROKEN
	for q in iv:
		if q.hi <= at:
			if q.hi > g + 0.1: wall.append(q)
			continue
		if q.lo > at:
			gap.call(at, q.lo)
			if q.lo - at > 0.65 and at > g: break
		wall.append(q); at = q.hi; top = at
		if at > g + 6: break
	gap.call(at, at + 9)
	if st.best == EDGE_OPEN: return null
	var segs = []
	for q in wall:
		if q.lo - g < 1.7 and segs.size() < 4: segs.append([q.l.ax, q.l.az, q.l.bx, q.l.bz])
	return {"kind": st.best, "g": g, "h": maxf(0.6, top - g), "wall": wall.map(func(q): return {"y0": q.lo - g, "y1": q.hi - g, "ids": q.l.ids}), "segs": segs, "px": iv[0].px, "pz": iv[0].pz}


## a floor low enough for the dead to walk on lifts them
func _low_floor(n: int, list: Array) -> void:
	if n < 0 or n >= N * N: return
	var x: float = world.world_x(n); var z: float = world.world_z(n); var g = ground(x, z); var y = -1e9
	for p in list:
		if p.flat:
			var t = _top(p, x, z, 0)
			if t != null and t < g + 0.75 and t > g + 0.12: y = maxf(y, t)
	if y > g: low[n] = y
	else: low.erase(n)


# --- support ----------------------------------------------------------------

func ground(x: float, z: float) -> float:
	return world.height_at(x, z)


## where a piece touches the soil: true = planted, otherwise [s0, s1] or null
func _earth(p: Dictionary):
	if p.up: return true if p.a[1] < ground(p.a[0], p.a[2]) - 0.12 else null
	if p.k == "door": return null
	var lo := 2.0; var hi := -1.0; var n := maxi(2, int(ceil(p.len / 0.4)))
	for i in n + 1:
		var s := float(i) / n; var q := V.mix(p.a, p.b, s)
		var lim := GTOL if (i == 0 or i == n or p.flat) else 0.05
		if q[1] - p.r - ground(q[0], q[2]) < lim: lo = minf(lo, s); hi = maxf(hi, s)
	return null if hi < 0 else [lo, hi]


## does P rest on or hang from S? -> {s:[s0, s1], peg?, lash?} or null
func contact(P: Dictionary, S: Dictionary):
	if S.k == "door": return null
	if P.k == "door":
		for e in [P.a, P.b]:
			if surf(S, [e[0], e[1] + 0.5, e[2]]) < 0.3 or surf(S, [e[0], e[1] + 0.16, e[2]]) < 0.22: return {"s": [0.0, 1.0]}
		return null
	var co := absf(V.dot(P.dir, S.dir))
	if P.up:
		var f: Array = P.a; var g := surf(S, f)
		if S.up:
			if S.get("sp", false): return null
			return {"s": [0.0, 0.0]} if V.hyp2(f[0] - S.b[0], f[2] - S.b[2]) < 0.2 and absf(f[1] - S.b[1]) < 0.12 else null
		var under: float = S.a[1] + (S.b[1] - S.a[1]) * _clamp(V.dot(V.sub(f, S.a), S.dir) / S.len, 0, 1) - 0.02
		return {"s": [0.0, 0.0]} if g < TOL + 0.02 and f[1] > under else null
	if not S.up and co > 0.97: # side by side along their length
		var s0 := V.dot(V.sub(S.a, P.a), P.dir); var s1 := V.dot(V.sub(S.b, P.a), P.dir)
		var lo := maxf(0, minf(s0, s1)); var hi := minf(P.len, maxf(s0, s1))
		if hi - lo < 0.12: return null
		var m := V.add(P.a, P.dir, (lo + hi) / 2.0); var t := _clamp(V.dot(V.sub(m, S.a), S.dir), 0, S.len); var c := V.add(S.a, S.dir, t)
		return {"s": [lo / P.len, hi / P.len]} if surf(S, m) < P.r + TOL and m[1] - c[1] > 0.25 * (P.r + S.r) else null
	var c := seg_seg(P.a, P.b, S.a, S.b)
	if surf(S, c.x) > P.r + TOL: return null
	var dy: float = c.x[1] - c.y[1]
	if S.up:
		if not P.flat and (c.s * P.len < 0.3 or (1 - c.s) * P.len < 0.3): return {"s": [c.s, c.s], "peg": true}
		return {"s": [c.s, c.s], "lash": true}
	return {"s": [c.s, c.s]} if dy > (0.25 * (P.r + S.r) if (P.flat and S.flat) else 0.02) else null


## would these spans hold a piece level?
func _held(P: Dictionary, spans: Array) -> bool:
	if typeof(P.earth) == TYPE_BOOL and P.earth: return true
	if P.k == "door": return spans.size() > 0
	if P.up: return spans.size() > 0
	if not P.flat:
		for c in spans:
			if c.get("peg", false): return true
	var lo := 2.0; var hi := -1.0; var mid := false
	var ranges := []
	if P.earth != null: ranges.append(P.earth)
	for c in spans: ranges.append(c.s)
	for r in ranges:
		var a: float = r[0]; var b: float = r[1]
		lo = minf(lo, a); hi = maxf(hi, b)
		if a <= 0.62 and b >= 0.38: mid = true
	return lo <= 0.55 and hi >= 0.45 and (hi - lo > 0.22 or mid)


func stands(P: Dictionary) -> bool:
	var l := []
	for id in P.on:
		var q = pieces.get(id)
		if q != null and q.ok: l.append(P.on[id])
	return _held(P, l)


## could this new piece stand where it is? It is not added.
func would_stand(P: Dictionary) -> bool:
	shape(P); P.earth = _earth(P); var l := []
	for S in around(P):
		if S.ok:
			var c = contact(P, S)
			if c != null: l.append(c)
	return _held(P, l)


## everything that leans on these pieces, directly or not
func dependents(ids: Array) -> Dictionary:
	var set := {}; var q := ids.duplicate()
	while q.size():
		var p = pieces.get(q.pop_back())
		if p == null: continue
		for id in p.under:
			if not set.has(id): set[id] = true; q.append(id)
	return set


## settle the pieces that depended on ids from the ground up; returns those nothing holds any more
func settle(ids: Array) -> Array:
	var C := {}; for id in ids: C[id] = true
	var q := ids.duplicate()
	while q.size():
		var p = pieces.get(q.pop_back())
		if p == null: continue
		for id in p.under:
			if not C.has(id): C[id] = true; q.append(id)
	var L := []
	for id in C:
		var p = pieces.get(id)
		if p != null: L.append(p)
	for p in L: p.ok = false
	var work := L.duplicate()
	while work.size():
		var p = work.pop_back()
		if p.ok or not stands(p): continue
		p.ok = true
		for id in p.under:
			var u = pieces.get(id)
			if u != null and not u.ok: work.append(u)
	return L.filter(func(p): return not p.ok)


func braced(p: Dictionary) -> bool:
	for id in p.under:
		var q = pieces.get(id)
		if q != null:
			var c = q.on.get(p.id)
			if c != null and c.get("peg", false): return true
	return false


# --- bodies -----------------------------------------------------------------

## height of the top of a piece under x,z or null
func _top(p: Dictionary, x: float, z: float, slack := 0.1):
	if p.k == "door": return null
	if p.up: return p.b[1] if (not p.get("sp", false) and V.hyp2(x - p.b[0], z - p.b[2]) < R + slack) else null
	var ux: float = p.b[0] - p.a[0]; var uz: float = p.b[2] - p.a[2]; var L2 := ux * ux + uz * uz; var L := sqrt(L2)
	if L < 0.05: return null
	var s: float = ((x - p.a[0]) * ux + (z - p.a[2]) * uz) / L2; var off := absf((x - p.a[0]) * uz - (z - p.a[2]) * ux) / L
	var half: float = (PW / 2.0 * absf(p.u[1])) if p.k == "plank" else (R if p.flat else 0.4)
	if off > half + slack or s < -slack / L or s > 1 + slack / L: return null
	var c := _clamp(s, 0, 1)
	return p.a[1] + (p.b[1] - p.a[1]) * c + p.r / maxf(0.35, absf(V.hyp2(p.dir[0], p.dir[2])))


## highest wood a person at x,z can stand on without it being above max; -INF if none. Sets stood.
func surface(x: float, z: float, mx: float) -> float:
	var y := -INF; stood = null
	if pieces.is_empty(): return y
	for p in near(x - 0.45, z - 0.45, x + 0.45, z + 0.45):
		var t = _top(p, x, z)
		if t != null and t <= mx and t > y: y = t; stood = p
	return y


## push a living body (feet at y) out of solid wood. e = {x, z, crouch?}; true if it moved
func push(e: Dictionary, r: float, y: float, lenient := false) -> bool:
	if pieces.is_empty(): return false
	var moved := false; var lo := y + (0.95 if lenient else STEP); var hi := y + (1.15 if e.get("crouch", false) else 1.62)
	for it in 3:
		var any := false
		for p in near(e.x - 0.6, e.z - 0.6, e.x + 0.6, e.z + 0.6):
			if p.k == "door" and p.get("open", false): continue
			var ux: float = p.b[0] - p.a[0]; var uz: float = p.b[2] - p.a[2]; var L2 := 0.0 if p.up else ux * ux + uz * uz
			var t := _clamp(((e.x - p.a[0]) * ux + (e.z - p.a[2]) * uz) / L2, 0, 1) if L2 > 0.0025 else 0.0
			var cy: float = p.a[1] + (p.b[1] - p.a[1]) * t
			var y0: float = p.a[1] if (p.up or p.k == "door") else cy - p.r
			var y1: float = p.b[1] if p.up else (p.a[1] + p.h if p.k == "door" else cy + p.r)
			if y1 <= lo or y0 >= hi: continue
			if lenient and not p.up and p.k != "door" and _window(e.x, e.z): continue
			var dx: float = e.x - (p.a[0] + ux * t); var dz: float = e.z - (p.a[2] + uz * t); var d := V.hyp2(dx, dz)
			var need := r + (R if p.k == "log" else (0.1 if p.k == "plank" else 0.06))
			if d >= need: continue
			any = true; moved = true
			if d < 1e-4:
				var l := _or1(V.hyp2(ux, uz)); e.x += -uz / l * need; e.z += ux / l * need; continue
			e.x += dx / d * (need - d); e.z += dz / d * (need - d)
		if not any: break
	return moved


func _window(x: float, z: float) -> bool:
	var n: int = world.ground_cell(x, z)
	for d in 4:
		var e = owned.get(n * 4 + d)
		if e != null and e.kind == EDGE_WINDOW_BROKEN and V.hyp2(e.px - x, e.pz - z) < 0.85: return true
	return false


## nearest wood on a segment -> {f, id, p, s} or null
func hit(x0: float, y0: float, z0: float, x1: float, y1: float, z1: float, skip = null):
	var b = box
	if pieces.is_empty() or b == null or maxf(x0, x1) < b[0] - 0.3 or minf(x0, x1) > b[2] + 0.3 or maxf(z0, z1) < b[1] - 0.3 or minf(z0, z1) > b[3] + 0.3 or minf(y0, y1) > b[4] + 0.3: return null
	var o := [x0, y0, z0]; var d := [x1 - x0, y1 - y0, z1 - z0]; stamp += 1; var st := stamp; var best = null
	var i := int(floor((x0 + HALF) / B)); var j := int(floor((z0 + HALF) / B))
	var I := int(floor((x1 + HALF) / B)); var J := int(floor((z1 + HALF) / B))
	var sx := int(signf(d[0])); var sz := int(signf(d[2]))
	var ix: float = B / absf(d[0]) if d[0] != 0.0 else INF; var iz: float = B / absf(d[2]) if d[2] != 0.0 else INF
	var tx: float = (((i + 1) if sx > 0 else i) * B - HALF - x0) / d[0] if d[0] != 0.0 else INF
	var tz: float = (((j + 1) if sz > 0 else j) * B - HALF - z0) / d[2] if d[2] != 0.0 else INF
	for g in 2000:
		var c = grid.get(j * BN + i)
		if c != null:
			for p in c.values():
				if p.get("stamp", -1) == st or (skip != null and is_same(p, skip)): continue
				p.stamp = st
				var h = ray_log(o, d, p) if p.k == "log" else ray_box(o, d, p)
				if h != null and (best == null or h.f < best.f): best = {"f": h.f, "id": p.id, "p": p, "s": h.s}
		if best != null and best.f <= minf(tx, tz): break
		if i == I and j == J: break
		if tx < tz: i += sx; tx += ix
		else: j += sz; tz += iz
		if minf(tx, tz) > 1 + maxf(0.0 if ix == INF else ix, 0.0 if iz == INF else iz): break
	return best


## solid wood between two bodies at both knee and chest height -> the piece in the way, or null
func between(ax: float, ay: float, az: float, bx: float, by: float, bz: float):
	var lo = hit(ax, ay + 0.55, az, bx, by + 0.55, bz)
	var hi = hit(ax, ay + 1.15, az, bx, by + 1.15, bz) if lo != null else null
	if lo == null or hi == null: return null
	return lo.p if (hi.p.k == "door" or lo.p.hp < hi.p.hp) else hi.p


# --- may this piece go here -------------------------------------------------

func overlap(P: Dictionary, S: Dictionary) -> bool:
	if S.k == "door" or P.k == "door": return false
	var co := absf(V.dot(P.dir, S.dir))
	if co > 0.94:
		var s0 := V.dot(V.sub(S.a, P.a), P.dir); var s1 := V.dot(V.sub(S.b, P.a), P.dir)
		var lo := maxf(0, minf(s0, s1)); var hi := minf(P.len, maxf(s0, s1))
		if hi - lo < 0.12: return false
		var m := V.add(P.a, P.dir, (lo + hi) / 2.0)
		if P.k == "plank" and S.k == "plank":
			var q := V.sub(m, S.a); return absf(V.dot(q, S.u)) < PT * 0.8 and absf(V.dot(q, S.w)) < PW * 0.9
		var c := V.add(S.a, S.dir, _clamp(V.dot(V.sub(m, S.a), S.dir), 0, S.len))
		return V.length(V.sub(m, c)) < 0.84 * (P.r + S.r)
	var c := seg_seg(P.a, P.b, S.a, S.b)
	if P.up != S.up:
		var F: Dictionary = S if P.up else P; var s: float = c.t if P.up else c.s
		if s * F.len < 0.28 or (1 - s) * F.len < 0.28: return false
	return c.d < 0.4 * (P.r + S.r)


static func _finite3(e) -> bool:
	if typeof(e) != TYPE_ARRAY or e.size() != 3: return false
	for v in e:
		if not (typeof(v) == TYPE_FLOAT or typeof(v) == TYPE_INT) or is_nan(float(v)) or is_inf(float(v)): return false
	return true


## null when it may stand there, else the reason to show
func check(P):
	if P == null or not (P.get("k") in ["log", "plank", "door"]): return "Unknown piece"
	for e in [P.get("a"), P.get("b")]:
		if not _finite3(e) or absf(e[0]) > HALF - 6 or absf(e[2]) > HALF - 6: return "Out of bounds"
	if P.k == "door":
		var l := length_of(P); var h: float = P.get("h", 0.0)
		if not (l > 0.7 and l < 2.3 and h > 1.3 and h <= 2.3) or absf(P.a[1] - P.b[1]) > 0.3: return "That opening does not take a door"
	else:
		var q = P.get("q")
		if not (typeof(q) == TYPE_INT or (typeof(q) == TYPE_FLOAT and q == floor(q))) or q < 1 or q > 4 or absf(V.length(V.sub(P.b, P.a)) - q * QL) > 0.02: return "Wrong length"
		P.q = int(q)
	if P.k == "plank":
		var u = P.get("u")
		if not _finite3(u) or absf(V.length(u) - 1) > 0.02 or absf(V.dot(u, V.norm(V.sub(P.b, P.a)))) > 0.03: return "A plank needs a flat side"
	shape(P)
	if not P.up and not P.flat and P.k != "door" and P.dir[1] * P.dir[1] > 0.75 and P.k == "plank": return "Too steep"
	var haven = world.haven(); var n := int(ceil(P.len / 0.4))
	for i in n + 1:
		var pt := V.mix(P.a, P.b, float(i) / n); var x: float = pt[0]; var y: float = pt[1]; var z: float = pt[2]
		var c: int = world.ground_cell(x, z); var g := ground(x, z)
		if world.building_of(c) >= 0: return "Not inside a building"
		if haven != null and absf(c % N - haven.x) < haven.r + 3 and absf(int(c / N) - haven.z) < haven.r + 3: return "Haven keeps this ground clear"
		if y - g < 1.4:
			var fl: int = world.cell_flags(c)
			if fl & NF_WATER: return "Too wet to build"
			if (fl & NF_BLOCKED) and world.tree_at(c) < 0: return "Something is in the way"
		if not P.up and P.k != "door" and y + P.r < g + 0.03: return "It would be buried"
		if y - g < 9:
			for j in range(-1, 2):
				for k in range(-1, 2):
					var t: int = world.tree_at(c + j * N + k)
					if t < 0: continue
					var T: Dictionary = world.tree_info(t)
					if V.hyp2(T.x - x, T.z - z) < 0.24 * T.s + P.r: return "A tree is in the way"
	if P.up:
		var f: Array = P.a
		if f[1] < ground(f[0], f[2]) - SINK - 0.25: return "Too deep"
	if P.k == "door":
		for S in pieces.values():
			if S.k == "door" and V.hyp3(S.a[0] - P.a[0], S.a[2] - P.a[2], S.a[1] - P.a[1]) < 0.8 and V.hyp2(S.b[0] - P.b[0], S.b[2] - P.b[2]) < 0.8: return "A door hangs there already"
	for S in around(P):
		if overlap(P, S): return "Another piece is there"
	return null if would_stand(P) else "Nothing holds it up there"


# --- what would the held piece do here --------------------------------------

func _gy(x: float, z: float, up: float) -> float:
	return ground(x, z) + up


func _follow(s: Array, ux: float, uz: float, up: float) -> Array:
	var e := []; var y := _gy(s[0] + ux * _len, s[2] + uz * _len, up)
	for i in 4:
		var dy := _clamp(y - s[1], -_len * 0.6, _len * 0.6); var h := sqrt(_len * _len - dy * dy)
		e = [s[0] + ux * h, s[1] + dy, s[2] + uz * h]; y = _gy(e[0], e[2], up)
	return e


func _fix(a: Array, b: Array) -> Array:
	return V.add(a, V.norm(V.sub(b, a)), _len)


func _put(a: Array, b: Array, label: String, cost: float, o := {}) -> void:
	var lo: float = o.get("lo", 0.25); var hi: float = o.get("hi", 0.75); var aim = o.get("aim"); var turn_k: float = o.get("turnK", 0.0)
	var d: float; var t := 0.0
	if aim != null: d = V.hyp3(aim[0] - _A[0], (aim[1] - _A[1]) * 0.5, aim[2] - _A[2])
	else:
		var s := seg_seg(V.mix(a, b, lo), V.mix(a, b, hi), _ray[0], _ray[1]); d = s.d; t = s.t
		if is_nan(t): t = 0.0
	var c := cost + d + t * 0.12
	if turn_k != 0.0:
		var l := _or1(V.hyp2(b[0] - a[0], b[2] - a[2]))
		c += turn_k * (1 - absf((b[0] - a[0]) * _want[0] + (b[2] - a[2]) * _want[1]) / l)
	var p := {"k": _hk.k, "q": _hk.q, "a": V.r3a(a), "b": V.r3a(b)}
	var extra: Dictionary = o.get("extra", {})
	for key in extra: p[key] = extra[key]
	_cands.append({"c": c, "label": label, "p": p, "i": _cands.size()})


## held {k, q, n}, mode "lay"|"stand", o eye, d unit view direction, yaw, turn -> {piece, label, why, cost} or null
func propose(held: Dictionary, mode: String, o: Array, d: Array, yaw: float, turn := 0.0, feet = null):
	var far := 7.0; var end := V.add(o, d, far)
	var hitw = hit(o[0], o[1], o[2], end[0], end[1], end[2])
	var f: float = world.raycast_static(o[0], o[1], o[2], end[0], end[1], end[2])
	if f < 0.999: f = _soil(o, d, far, f)
	if hitw != null: f = minf(f, hitw.f)
	var A := V.add(o, d, far * f); var open := f >= 0.999; var px: float = o[0]; var pz: float = o[2]
	var dx: float = A[0] - px; var dz: float = A[2] - pz; var l0 := V.hyp2(dx, dz)
	if l0 > 4.4 or open:
		var k := minf(l0, 4.4) / _or1(l0); A = [px + dx * k, 0.0, pz + dz * k]; A[1] = ground(A[0], A[2])
	_A = A; _ray = [o, V.add(o, d, 6.2)]; _cands = []; _hk = held; _len = held.q * QL; _rp = R if held.k == "log" else PT / 2.0
	var fw := [sin(yaw + turn), cos(yaw + turn)]; _want = [-fw[1], fw[0]]
	var len := _len; var rp := _rp; var ray := _ray; var want := _want; var plank: bool = held.k == "plank"
	var pool := []
	for p in near(A[0] - 3.6, A[2] - 3.6, A[0] + 3.6, A[2] + 3.6):
		if p.ok: pool.append(p)
	var on = hitw if (hitw != null and hitw.f <= f + 1e-6) else null
	var flats := pool.filter(func(p): return p.flat)
	var logs := flats.filter(func(p): return p.k == "log")
	var ups := pool.filter(func(p): return p.up and p.k == "log")

	if mode == "stand" and held.k == "log":
		if on == null or on.p.up: _post(A[0], A[2], _gy(A[0], A[2], -SINK), "Stand it in the ground", 0.42)
		for S in ups:
			var sdx: float = A[0] - S.a[0]; var sdz: float = A[2] - S.a[2]; var l := _or1(V.hyp2(sdx, sdz)); var ux := sdx / l; var uz := sdz / l
			var row = null
			for q in ups:
				if not is_same(q, S) and V.hyp2(q.a[0] - S.a[0], q.a[2] - S.a[2]) < 0.5: row = q; break
			var planted: bool = typeof(S.earth) == TYPE_BOOL and S.earth
			if planted and l < 0.95:
				if row != null:
					var rx: float = S.a[0] - row.a[0]; var rz: float = S.a[2] - row.a[2]; var q := V.hyp2(rx, rz)
					if absf(ux * rx + uz * rz) / q > 0.75:
						var g := signf(ux * rx + uz * rz); ux = rx / q * g; uz = rz / q * g
				_post(S.a[0] + ux * D * 0.985, S.a[2] + uz * D * 0.985, _gy(S.a[0] + ux * D, S.a[2] + uz * D, -SINK), "Stand it tight beside the last", -0.15)
			if planted and absf(l - SPAN) < 0.6:
				var ang = null
				for q in pool:
					var v = null
					if q.up:
						if not is_same(q, S) and typeof(q.earth) == TYPE_BOOL and q.earth and V.hyp2(q.a[0] - S.a[0], q.a[2] - S.a[2]) > 1: v = [q.a[0] - S.a[0], q.a[2] - S.a[2]]
					elif q.flat: v = [q.dir[0], q.dir[2]]
					if v == null: continue
					var bb := atan2(v[0], v[1]); var tt := atan2(ux, uz)
					for k in 4:
						var e := tt - bb - k * PI / 2.0; e = atan2(sin(e), cos(e))
						if absf(e) < 0.3 and (ang == null or absf(e) < absf(ang.e)): ang = {"e": e, "v": tt - e}
				if ang != null: ux = sin(ang.v); uz = cos(ang.v)
				var x: float = S.a[0] + ux * SPAN; var z: float = S.a[2] + uz * SPAN
				_post(x, z, _gy(x, z, -SINK), "Stand it one log away", -0.1)
			if not S.get("sp", false) and S.b[1] > A[1] - 0.3:
				var aim = A if (on != null and is_same(on.p, S) and on.s > S.len - 0.5) else [S.b[0], S.b[1] + 0.4, S.b[2]]
				_put(V.copy(S.b), V.add(S.b, [0, len, 0]), "Stand it on the post", 0.1, {"aim": aim})
		if on != null and not on.p.up and on.p.k != "door":
			var S: Dictionary = on.p; var top_off := PT / 2.0 if S.k == "plank" else R
			var spots := [] if S.k == "plank" else [NOTCH, S.len / 2.0, S.len - NOTCH]
			var s := _clamp(on.s, 0.1, S.len - 0.1); var bd := 0.42
			if S.k == "log":
				for id in S.on:
					var q = pieces.get(id)
					if q != null and q.up: spots.append(V.dot(V.sub(q.b, S.a), S.dir))
			for q in spots:
				if absf(q - on.s) < bd: bd = absf(q - on.s); s = q
			var c := V.add(S.a, S.dir, s); var y: float = S.a[1] + S.dir[1] * s + top_off
			_put([c[0], y, c[2]], [c[0], y + len, c[2]], "Stand it on the floor" if S.k == "plank" else "Stand it on the log", 0, {"aim": A})
		if on != null and on.p.k == "plank":
			var y := surface(A[0], A[2], A[1] + 0.2)
			if y > -1e8: _put([A[0], y, A[2]], [A[0], y + len, A[2]], "Stand it on the floor", -0.05, {"aim": A})
	else:
		var wide := PW if plank else D
		if on == null:
			var h := len / 2.0; var a := [A[0] - want[0] * h, 0.0, A[2] - want[1] * h]; a[1] = _gy(a[0], a[2], rp - 0.03)
			var b := _follow(a, want[0], want[1], rp - 0.03); var up := 0.0
			for i in range(1, 6):
				var q := V.mix(a, b, i / 6.0); up = maxf(up, _gy(q[0], q[2], rp - 0.05) - q[1])
			a[1] += up; b = V.add(b, [0, up, 0])
			var v := V.norm(V.sub(b, a)); var u := V.norm(V.cross(V.cross(v, [0, 1, 0]), v))
			_put(a, b, "Lay it on the ground", 0.62, {"aim": A, "extra": {"u": u} if plank else {}})
		if held.k == "log":
			for S in logs: # course on course, sliding by quarters when the lengths differ
				var ridge := 0.0
				if S.earth == null:
					for id in S.on:
						var q = pieces.get(id)
						if q != null and q.up: ridge = 0.22
				for k in range(mini(0, S.q - held.q), maxi(0, S.q - held.q) + 1):
					var a := V.add(S.a, S.dir, k * QL); var b := V.add(a, S.dir, len); var g := 0
					while true:
						a = V.add(a, [0, D, 0]); b = V.add(b, [0, D, 0]); g += 1
						if g >= 14: break
						var tmp := shape({"k": "log", "q": held.q, "a": a, "b": b}); var hit_any := false
						for q in pool:
							if q.flat and q.k == "log" and overlap(tmp, q): hit_any = true; break
						if not hit_any: break
					var label := "Lay the next course" if (g > 1 or S.under.size() > 0 or S.earth == null) else "Stack it on the log"
					_put(a, b, label, 0.02 + (-0.12 if (on != null and is_same(on.p, S)) else 0.0) + g * 0.015 + ridge, {"lo": 0.05, "hi": 0.95})
				for e in [0, 1]:
					var E: Array = S.b if e else S.a; var out := 1 if e else -1
					var ux: float = S.dir[0] * out; var uz: float = S.dir[2] * out; var l := _or1(V.hyp2(ux, uz))
					var soil: bool = S.earth != null and E[1] - R - ground(E[0], E[2]) < 0.3
					var bb: Array = _follow(E, ux / l, uz / l, R - 0.03) if soil else V.add(E, S.dir, out * len)
					_put(V.copy(E), _fix(E, bb), "Carry the line on", 0.16, {"turnK": 0.15})
					var X := V.add(S.a, S.dir, S.len - NOTCH if e else NOTCH)
					for g in [-1, 1]:
						for lift in [R, -R]: # notched corner, half a course up or down
							var nx: float = -uz / l * g; var nz: float = ux / l * g
							var a := [X[0] - nx * NOTCH, X[1] + lift, X[2] - nz * NOTCH]; var y: float = a[1]
							var fx: float = X[0] + nx * (len - NOTCH); var fz: float = X[2] + nz * (len - NOTCH); var low := _gy(fx, fz, R - 0.03)
							if y < low or (soil and lift < 0): y = low
							var T = null
							for q in logs:
								if is_same(q, S) or absf(q.dir[0] * nx + q.dir[2] * nz) >= 0.35 or absf(q.a[1] - S.a[1]) >= 0.25: continue
								if V.hyp2(q.a[0] - fx, q.a[2] - fz) < 0.5 or V.hyp2(q.b[0] - fx, q.b[2] - fz) < 0.5: T = q; break
							if T != null:
								var s := _clamp((fx - T.a[0]) * T.dir[0] + (fz - T.a[2]) * T.dir[2], 0, T.len); y = T.a[1] + T.dir[1] * s + lift
							if absf(y - a[1]) > 0.7: continue
							_put(a, _fix(a, [fx, y, fz]), "Notch it over the corner", 0.1 + (0.04 if lift < 0 else 0.0) + (-0.08 if T != null else 0.0), {"turnK": 0.1})
			for i in ups.size():
				for j in range(i + 1, ups.size()):
					var S: Dictionary = ups[i]; var T: Dictionary = ups[j]; var tdx: float = T.b[0] - S.b[0]; var tdz: float = T.b[2] - S.b[2]; var l := V.hyp2(tdx, tdz)
					if l < maxf(0.6, len * 0.4) or l > len - 0.1: continue
					var c := V.mix(S.b, T.b, 0.5); var v := V.norm([tdx, T.b[1] - S.b[1], tdz])
					if not S.get("sp", false) and not T.get("sp", false) and absf(S.b[1] - T.b[1]) < 0.55:
						var m := V.add(c, [0, R, 0]); _put(V.add(m, v, -len / 2.0), V.add(m, v, len / 2.0), "Lay it across the posts", -0.05, {"lo": 0.1, "hi": 0.9})
					var g := ground(c[0], c[2]); var y: float = seg_seg(S.a, S.b, ray[0], ray[1]).x[1]
					if on != null and (is_same(on.p, S) or is_same(on.p, T)) and y > g + 0.3 and y < minf(S.b[1], T.b[1]) - 0.15:
						var nx := -tdz / l; var nz := tdx / l; var q := 1.0 if (px - c[0]) * nx + (pz - c[2]) * nz > 0 else -1.0
						var m := [c[0] + nx * q * D * 0.97, y, c[2] + nz * q * D * 0.97]; var hh := [tdx / l, 0.0, tdz / l]
						_put(V.add(m, hh, -len / 2.0), V.add(m, hh, len / 2.0), "Lash it across the posts", 0.2, {"lo": 0.2, "hi": 0.8})
			if held.q <= 2:
				for P in ups: # a brace from the post up to what it carries
					for id in P.under:
						var S = pieces.get(id)
						if S == null or not S.flat or S.k != "log": continue
						var h := len / sqrt(2.0); var s := V.dot(V.sub(P.b, S.a), S.dir)
						for g in [-1, 1]:
							var q: float = s + g * (h + 0.1)
							if q < 0.1 or q > S.len - 0.1: continue
							var top := V.add(S.a, S.dir, q); var b := [top[0], top[1] - R - 0.03, top[2]]; var u := [S.dir[0] * g, 0.0, S.dir[2] * g]
							var a := V.add([b[0], b[1] - h, b[2]], V.norm(u), -h)
							_put(a, _fix(a, b), "Brace the corner", -0.05, {"lo": 0.3, "hi": 0.7})
		var beams := pool.filter(func(p): return p.k == "log" and not p.up and not _topped(p))
		for i in beams.size():
			for j in range(i + 1, beams.size()):
				var S: Dictionary = beams[i]; var T0: Dictionary = beams[j]; var sg := V.dot(S.dir, T0.dir)
				if absf(sg) < 0.97: continue
				var c := seg_seg(S.a, S.b, ray[0], ray[1]); var ta := _clamp(V.dot(V.sub(c.x, T0.a), T0.dir), 0, T0.len)
				var tp := V.add(T0.a, T0.dir, ta); var gap := V.sub(tp, c.x); var hz := V.norm(V.cross(S.dir, [0, 1, 0])); var sep := absf(V.dot(gap, hz))
				if sep < 0.5: continue
				var along := V.scale(S.dir, V.dot(gap, S.dir)); var v := V.norm(V.sub(gap, along)); var span := V.length(V.sub(gap, along))
				if absf(v[1]) < 0.16 and span < len - 0.06 and span > len * 0.28: # across two: floor, joist or roof cover
					var nn := V.norm(V.cross(S.dir, v)); var up: Array = V.neg(nn) if nn[1] < 0 else nn
					var da := V.dot(V.sub(T0.a, S.a), S.dir); var db := V.dot(V.sub(T0.b, S.a), S.dir)
					var s0 := maxf(0, minf(da, db)); var s1 := minf(S.len, maxf(da, db))
					if s1 - s0 >= wide * 0.8:
						var kk := int(floor((s1 - s0 + 0.02) / wide)); var pad := (s1 - s0 - kk * wide) / 2.0
						var mr := seg_seg(V.add(S.a, v, span / 2.0), V.add(S.b, v, span / 2.0), ray[0], ray[1])
						for q in [0, -1, 1]:
							var k := int(_clamp(floor((mr.s * S.len - s0 - pad) / wide) + q, 0, kk - 1))
							var m := V.add(V.add(V.add(S.a, S.dir, s0 + pad + (k + 0.5) * wide), v, span / 2.0), up, R + rp)
							var label := ("Peg it down as floor" if plank else "Lay it across the beams") if S.flat else "Peg it on the rafters"
							_put(V.add(m, v, -len / 2.0), V.add(m, v, len / 2.0), label, 0.12 if q != 0 else 0.03, {"lo": 0.1, "hi": 0.9, "extra": {"u": V.r3a(up)} if plank else {}})
					else:
						continue
				var U: Dictionary = T0 if gap[1] > 0 else S; var VV: Dictionary = S if gap[1] > 0 else T0; var rise := absf(gap[1])
				if held.k == "log" and S.flat and T0.flat and rise > 0.35 and rise < 2.6 and sep < 2.7: # rafter from ridge to plate
					var s := _clamp(V.jround((seg_seg(U.a, U.b, ray[0], ray[1]).s * U.len - NOTCH) / 0.7) * 0.7 + NOTCH, NOTCH, U.len - NOTCH)
					var top := V.add(U.a, U.dir, s); var t := _clamp(V.dot(V.sub(top, VV.a), VV.dir), 0, VV.len); var bot := V.add(VV.a, VV.dir, t); var dn := V.norm(V.sub(bot, top))
					if V.length(V.sub(bot, top)) > len - 0.02 or absf(dn[1]) > 0.9: continue
					var nn := V.cross(U.dir, dn)
					if nn[1] < 0: nn = V.neg(nn)
					nn = V.norm(nn)
					var a := V.add(top, nn, D - 0.02); var b := V.add(a, dn, len)
					_put(a, b, "Lean it as a rafter", -0.02, {"lo": 0.1, "hi": 0.7})
		for S in beams: # climbing log or ramp up to something raised
			if not S.flat: continue
			var c := seg_seg(S.a, S.b, ray[0], ray[1]); var top: Array = c.x; var sx: float = -S.dir[2]; var sz: float = S.dir[0]
			var g := signf((px - top[0]) * sx + (pz - top[2]) * sz)
			if g == 0.0: g = 1.0
			var rise: float = top[1] + R + rp - _gy(top[0] + sx * g * 1.5, top[2] + sz * g * 1.5, 0)
			if rise < 0.75 or rise > len * 0.95: continue
			var run := sqrt(maxf(0.01, len * len - rise * rise)); var b := [top[0] - sx * g * 0.12, top[1] + R + rp, top[2] - sz * g * 0.12]
			var q := [b[0] + sx * g * run, 0.0, b[2] + sz * g * run]; q[1] = _gy(q[0], q[2], rp * 0.4)
			var a := _fix(b, q); var v := V.norm(V.sub(b, a))
			var label := "Lean it as a ramp" if plank else ("Lean it as a climbing log" if rise / run > 1 else "Lean it as a ramp")
			_put(a, b, label, 0.3, {"lo": 0.05, "hi": 0.6, "turnK": -0.12, "extra": {"u": V.r3a(V.norm(V.cross(V.cross(v, [0, 1, 0]), v)))} if plank else {}})
		if plank and held.q == 4 and held.get("n", 0) >= 4:
			for p in openings(A):
				var mid := V.mix(p.a, p.b, 0.5)
				_cands.append({"c": seg_seg(V.add(mid, [0, 0.3, 0]), V.add(mid, [0, p.h - 0.3, 0]), ray[0], ray[1]).d - 0.3, "label": "Hang a door here", "p": p, "i": _cands.size()})

	var cands := _cands
	cands.sort_custom(func(x, y): return x.c < y.c or (x.c == y.c and x.i < y.i))
	last_cands = cands
	var first = null
	for c in cands.slice(0, 24):
		if c.c > 1.05 and first != null: break
		var e = "You are standing there" if (feet != null and blocks_body(c.p, feet)) else check(c.p)
		if e == null: return {"piece": c.p, "label": c.label, "why": null, "cost": c.c}
		if first == null: first = {"piece": c.p, "label": c.label, "why": e, "cost": c.c}
	return first


func _post(x: float, z: float, y: float, label: String, cost: float) -> void:
	_put([x, y, z], [x, y + _len, z], label, cost, {"aim": [x, _A[1], z]})


func _topped(p: Dictionary) -> bool:
	for id in p.under:
		var q = pieces.get(id)
		if q != null and not q.up and q.k == "log" and absf(V.dot(q.dir, p.dir)) > 0.97: return true
	return false


## world rays stop at cell borders; find where this one really enters the ground
func _soil(o: Array, d: Array, far: float, f: float) -> float:
	var lo := maxf(0, f - 1.5 / far); var hi := f
	var under := func(t: float) -> bool:
		var p := V.add(o, d, far * t); return p[1] < ground(p[0], p[2])
	if not under.call(hi) or under.call(lo): return f
	for i in 12:
		var m := (lo + hi) / 2.0
		if under.call(m): hi = m
		else: lo = m
	return hi


## would the piece appear inside someone? a = {x, y, z}
func blocks_body(P: Dictionary, a: Dictionary, r := 0.3) -> bool:
	var lo: float = a.y + STEP; var hi: float = a.y + 1.7
	if P.k == "door":
		var s := seg_seg(P.a, P.b, [a.x, P.a[1], a.z], [a.x, P.a[1] + 0.01, a.z])
		return s.d < r and P.a[1] < hi and P.a[1] + P.h > lo
	var ux: float = P.b[0] - P.a[0]; var uz: float = P.b[2] - P.a[2]; var L2 := ux * ux + uz * uz
	var t := _clamp(((a.x - P.a[0]) * ux + (a.z - P.a[2]) * uz) / L2, 0, 1) if L2 > 0.01 else 0.0
	var rp := R if P.k == "log" else PT / 2.0; var up := L2 <= 0.01; var y: float = P.a[1] + (P.b[1] - P.a[1]) * t
	var y0: float = minf(P.a[1], P.b[1]) if up else y - rp; var y1: float = maxf(P.a[1], P.b[1]) if up else y + rp
	return y1 > lo and y0 < hi and V.hyp2(a.x - P.a[0] - ux * t, a.z - P.a[2] - uz * t) < r + (R if P.k == "log" else PW / 2.0) - 0.04


## gaps between jambs that a door would close, near a point
func openings(A: Array) -> Array:
	var logs := []; var ups := []; var out := []
	for p in near(A[0] - 3, A[2] - 3, A[0] + 3, A[2] + 3):
		if p.k != "log" or not p.ok: continue
		if p.up: ups.append(p)
		elif p.flat: logs.append(p)
	for i in logs.size():
		for j in logs.size():
			var S: Dictionary = logs[i]; var T: Dictionary = logs[j]
			if i == j or absf(V.dot(S.dir, T.dir)) < 0.985 or absf(S.a[1] - T.a[1]) > 0.3 or S.id > T.id: continue
			var v := V.sub(T.a, S.a); var off := absf(v[0] * S.dir[2] - v[2] * S.dir[0])
			if off > 0.15: continue
			var best = null
			for p in [S.a, S.b]:
				for q in [T.a, T.b]:
					var l := V.hyp2(p[0] - q[0], p[2] - q[2])
					if best == null or l < best.l: best = {"l": l, "p": p, "q": q}
			var dup := false
			for o in out:
				if V.hyp2(o.a[0] - best.p[0], o.a[2] - best.p[2]) < 0.2 and V.hyp2(o.b[0] - best.q[0], o.b[2] - best.q[2]) < 0.2: dup = true; break
			if dup: continue
			_try_door(best.p, best.q, out)
	for i in ups.size():
		for j in range(i + 1, ups.size()):
			var S: Array = ups[i].a; var T: Array = ups[j].a; var l := V.hyp2(T[0] - S[0], T[2] - S[2])
			if l < 1.1 or l > 2.6: continue
			var ux: float = (T[0] - S[0]) / l * R; var uz: float = (T[2] - S[2]) / l * R
			_try_door([S[0] + ux, S[1] + 1, S[2] + uz], [T[0] - ux, T[1] + 1, T[2] - uz], out)
	return out


func _try_door(a: Array, b: Array, out: Array) -> void:
	var l := V.hyp2(b[0] - a[0], b[2] - a[2])
	if l < 0.75 or l > 2.2: return
	var mx: float = (a[0] + b[0]) / 2.0; var mz: float = (a[2] + b[2]) / 2.0
	var base := maxf(ground(mx, mz), minf(surface(mx, mz, minf(a[1], b[1]) + 0.3), 1e9))
	var y := base if is_finite(base) else ground(mx, mz)
	if hit(a[0] + (b[0] - a[0]) * 0.1, y + 1, a[2] + (b[2] - a[2]) * 0.1, b[0] - (b[0] - a[0]) * 0.1, y + 1, b[2] - (b[2] - a[2]) * 0.1) != null: return
	var up = hit(mx, y + 0.2, mz, mx, y + 3.2, mz); var h := minf(2.15, (0.2 + up.f * 3 - 0.03) if up != null else 2.15)
	if h < 1.45: return
	out.append({"k": "door", "q": 4, "a": V.r3a([a[0], y + 0.03, a[2]]), "b": V.r3a([b[0], y + 0.03, b[2]]), "h": V.r3(h)})


# --- rays -------------------------------------------------------------------

static func ray_log(o: Array, d: Array, p: Dictionary):
	var u: Array = p.dir; var m := V.sub(o, p.a); var du := V.dot(d, u); var mu := V.dot(m, u)
	var A := V.dot(d, d) - du * du; var C := V.dot(m, m) - mu * mu - R * R
	if C < 0 and mu > 0 and mu < p.len: return null # starts inside
	if A > 1e-9:
		var b := V.dot(d, m) - du * mu; var q := b * b - A * C
		if q >= 0:
			var t := (-b - sqrt(q)) / A; var s := mu + du * t
			if t >= 0 and t <= 1 and s >= 0 and s <= p.len: return {"f": t, "s": s}
	if absf(du) > 1e-9:
		var s: float = 0.0 if du > 0 else p.len
		var t := (s - mu) / du
		if t >= 0 and t <= 1:
			var x := V.add(m, d, t)
			if V.dot(x, x) - s * s <= R * R: return {"f": t, "s": s}
	return null


static func ray_box(o: Array, d: Array, p: Dictionary): # planks and doors
	var ax: Array; var c: Array; var h: Array
	if p.k == "door":
		if p.get("open", false): return null
		var w := V.norm([p.b[0] - p.a[0], 0, p.b[2] - p.a[2]])
		ax = [w, [0.0, 1.0, 0.0], [-w[2], 0.0, w[0]]]; c = V.add(V.mix(p.a, p.b, 0.5), [0, p.h / 2.0, 0]); h = [p.len / 2.0, p.h / 2.0, 0.04]
	else:
		ax = [p.dir, p.u, p.w]; c = V.mix(p.a, p.b, 0.5); h = [p.len / 2.0, PT / 2.0, PW / 2.0]
	var m := V.sub(o, c); var lo := 0.0; var hi := 1.0
	for i in 3:
		var a := V.dot(m, ax[i]); var b := V.dot(d, ax[i])
		if absf(b) < 1e-9:
			if absf(a) > h[i]: return null
			continue
		var t0: float = (-h[i] - a) / b; var t1: float = (h[i] - a) / b
		if t0 > t1: var tt := t0; t0 = t1; t1 = tt
		lo = maxf(lo, t0); hi = minf(hi, t1)
		if lo > hi: return null
	if lo <= 0: return null
	return {"f": lo, "s": V.dot(V.add(m, d, lo), ax[0]) + h[0]}


# --- the axe ----------------------------------------------------------------

## what a blow at s metres along a piece would begin: {m, at, blows}
static func cut_at(p: Dictionary, s: float):
	var len: float = p.q * QL
	if p.k == "door": return null
	var up: bool = p.get("up", false)
	if p.k == "log" and up and not p.get("sp", false) and s > len - 0.75: return {"m": "spike", "at": 0, "blows": BLOWS.spike}
	var end := minf(s, len - s)
	if p.k == "log" and not up and (p.q == 1 or end < 0.3): return {"m": "split", "at": 0, "blows": BLOWS.split}
	if p.q < 2: return null
	return {"m": "cross", "at": int(_clamp(V.jround(s / QL), 1, p.q - 1)), "blows": BLOWS.cross}


## ends after a cut. Mass in = mass out, always.
static func cut_piece(p: Dictionary, m: String, at: int):
	var mk := func(k: String, q: int, a: Array, b: Array, x := {}) -> Dictionary:
		var o := {"k": k, "q": q, "a": V.r3a(a), "b": V.r3a(b)}
		for key in x: o[key] = x[key]
		return o
	if m == "spike":
		var o: Dictionary = mk.call("log", p.q, p.a, p.b); o.sp = 1; return [o]
	if m == "cross":
		var c := V.mix(p.a, p.b, float(at) / p.q); var u := {"u": p.u} if p.has("u") else {}
		var first: Dictionary = mk.call(p.k, at, p.a, c, u); var second: Dictionary = mk.call(p.k, p.q - at, c, p.b, u)
		if p.get("sp", false): second.sp = 1
		return [first, second]
	if m == "split":
		var v := V.norm(V.sub(p.b, p.a)); var w := V.norm(V.cross(v, [1, 0, 0] if absf(v[1]) > 0.9 else [0, 1, 0])); var u := V.norm(V.cross(w, v))
		var out := []
		for i in 4:
			var o := V.add(V.scale(w, (i - 1.5) * 0.3), u, -R + 0.04)
			out.append(mk.call("plank", p.q, V.add(p.a, o), V.add(p.b, o), {"u": V.r3a(u)}))
		return out
	return null


## the courses of a wall that a doorway or window at this spot goes through, top first
func opening_at(p, s: float, kind: String):
	if p == null or p.k != "log" or not p.flat or p.q < 3: return null
	var from := 1; var to: int = p.q - 1
	var c := V.add(p.a, p.dir, (from + to) / 2.0 * QL)
	var g := maxf(ground(c[0], c[2]), minf(1e9, surface(c[0] - p.dir[2] * 0.6, c[2] + p.dir[0] * 0.6, p.a[1] - 3)))
	var base := maxf(g, ground(c[0], c[2])); var col := []
	for q in near(c[0] - 0.1, c[2] - 0.1, c[0] + 0.1, c[2] + 0.1):
		if q.k != "log" or not q.flat or absf(V.dot(q.dir, p.dir)) < 0.985: continue
		var t := V.dot(V.sub(c, q.a), q.dir); var o := V.add(q.a, q.dir, t)
		if t < 0 or t > q.len or V.hyp2(o[0] - c[0], o[2] - c[2]) > 0.15: continue
		col.append({"p": q, "y": o[1] - base, "t": t})
	col.sort_custom(func(x, y): return x.y < y.y)
	if col.size() < 2: return null
	var lo := -1.0 if kind == "door" else 0.75; var hi := 2.02 if kind == "door" else 1.72
	var list := []; var ys := []; var top = col[col.size() - 1]
	for q in col:
		if q.y < lo or q.y > hi or is_same(q, top): continue
		ys.append(q.y)
		var w := (to - from) / 2.0; var a := int(V.jround(q.t / QL - w)); var b := a + (to - from)
		if q.p.q < 3 or a < 1 or b > q.p.q - 1: continue
		list.append({"p": q.p, "from": a, "to": b})
	if list.is_empty(): return null
	list.reverse()
	var h := (to - from) / 2.0 * QL
	return {"list": list, "tall": col.size(), "c": c, "h": h, "dir": p.dir, "y0": base + maxf(0, ys.min() - R), "y1": base + ys.max() + R}


static func cut_out(p: Dictionary, from: int, to: int) -> Dictionary:
	var at := func(i: int) -> Array: return V.r3a(V.mix(p.a, p.b, float(i) / p.q))
	return {"keep": [{"k": "log", "q": from, "a": at.call(0), "b": at.call(from)}, {"k": "log", "q": p.q - to, "a": at.call(to), "b": at.call(p.q)}], "out": {"k": "log", "q": to - from, "a": at.call(from), "b": at.call(to)}}


## a log or plank lying free: its two ends
static func loose_ends(l: Dictionary) -> Array:
	var h: float = l.q * QL / 2.0; var pit: float = l.get("pit", 0.0); var c := cos(pit)
	var v := [sin(l.yaw) * c, sin(pit), cos(l.yaw) * c]
	return [V.add([l.x, l.y, l.z], v, -h), V.add([l.x, l.y, l.z], v, h)]


static func hit_loose(list: Array, o: Array, d: Array, far: float):
	var best = null
	for l in list:
		var ends := loose_ends(l); var c := seg_seg(ends[0], ends[1], o, V.add(o, d, far)); var r := R + 0.06 if l.k == "log" else 0.16
		if c.d < r and (best == null or c.t < best.f): best = {"f": c.t, "l": l, "s": c.s * l.q * QL}
	return best
