extends Node
## Autoload "World": the generated map and its walkable grid, a GDScript port of shared/world.js.
## Data comes from tools/export-world.mjs (godot/data/world/). Coordinates are the game's: metres, +y up, centred on 0.
## Only the lead edits core/. Behaviour must match shared/world.js, because the server collides with that code.

const DATA := "res://data/world/"
const DX: Array[int] = [0, 1, 0, -1]
const DZ: Array[int] = [-1, 0, 1, 0]
const EDGE := {OPEN = 0, WALL = 1, DOORWAY = 2, DOOR = 3, DOOR_OPEN = 4, WINDOW = 5, WINDOW_BROKEN = 6, RAIL = 7, STRUCT = 8, FENCE = 9}
const NF := {BLOCKED = 1, INDOOR = 2, RAMP = 4, HOLE = 8, LINK = 16, ROAD = 32, WATER = 64, HAZARD = 128}
const FLOOR_H := 3.2
const WALL_T := 0.2
const SILL_H := 0.9
const WIN_TOP := 2.3
const DOOR_H := 2.2
const STAIR_LEN := 5.0
const PLAYER_R := 0.32

var meta: Dictionary = {}
var seed := -1
var N := 1536
var HALF := 768
var grid := 4.0
var tn := 385
var H := PackedFloat32Array()
var trees: Array[Dictionary] = []   # {id, kind, x, y, z, s, rot, felled}
var buildings: Array = []           # dictionaries from world.json, with cx/cz cell origin and nodeBase
var node_count := 0
var edges := PackedByteArray()
var flags := PackedByteArray()
var ramp := PackedByteArray()
var ramp_step := PackedByteArray()
var _bof := PackedByteArray()        # i16 per node, read with b_of()
var links := {}                     # node*4+dir -> node
var tree_at := {}                   # ground cell -> tree id
## player-built timber (owned by building/): an object with surface(x,z,y), push(e,r,y,is_actor), owns(n,dir), hit(x0,y0,z0,x1,y1,z1) -> {f} or null
var timber = null
var loaded := false

var _pass := PackedByteArray()


func _ready() -> void:
	_pass.resize(16)
	for k in [EDGE.OPEN, EDGE.DOORWAY, EDGE.DOOR_OPEN, EDGE.WINDOW_BROKEN]: _pass[k] = 1
	load_world()


func load_world() -> bool:
	if not FileAccess.file_exists(DATA + "world.json"):
		push_error("World data missing: run  node tools/export-world.mjs  from the repository root")
		return false
	meta = JSON.parse_string(FileAccess.get_file_as_string(DATA + "world.json"))
	seed = int(meta.seed); N = int(meta.size); HALF = int(meta.half); grid = float(meta.grid); tn = int(meta.verts)
	H = FileAccess.get_file_as_bytes(DATA + "height.bin").to_float32_array()
	var tr := FileAccess.get_file_as_bytes(DATA + "trees.bin").to_float32_array()
	var kinds: Array = meta.treeKinds
	trees.clear()
	for i in int(meta.treeCount):
		var o := i * 6
		trees.append({id = i, kind = kinds[int(tr[o + 5])], x = tr[o], y = tr[o + 1], z = tr[o + 2], s = tr[o + 3], rot = tr[o + 4], felled = false})
	buildings = meta.buildings
	var nv: Dictionary = meta.nav
	node_count = int(nv.nodes)
	var raw := FileAccess.get_file_as_bytes(DATA + "nav.bin.gz").decompress(int(nv.rawBytes), FileAccess.COMPRESSION_GZIP)
	if raw.size() != int(nv.rawBytes):
		push_error("World nav data is damaged: run  node tools/export-world.mjs  again"); return false
	var n := node_count
	edges = raw.slice(0, n * 4); flags = raw.slice(n * 4, n * 5); ramp = raw.slice(n * 5, n * 6); ramp_step = raw.slice(n * 6, n * 7); _bof = raw.slice(n * 7, n * 9)
	links.clear()
	for l in nv.links: links[int(l[0])] = int(l[1])
	tree_at.clear()
	for t in trees: tree_at[ground_cell(t.x, t.z)] = t.id
	loaded = true
	return true


# --- heights and nodes
func cell_height(x: float, z: float) -> float:
	var gx := clampf(x / grid, 0.0, tn - 1.001); var gz := clampf(z / grid, 0.0, tn - 1.001)
	var i := int(gx); var j := int(gz); var u := gx - i; var v := gz - j; var q := j * tn + i
	return lerpf(lerpf(H[q], H[q + 1], u), lerpf(H[q + tn], H[q + tn + 1], u), v)

func height_at(x: float, z: float) -> float: return cell_height(x + HALF, z + HALF)
func b_of(n: int) -> int: return _bof.decode_s16(n * 2)
func building(n: int): var b := b_of(n); return null if b < 0 else buildings[b]
func ground_cell(x: float, z: float) -> int:
	var cx := clampi(floori(x + HALF), 0, N - 1); var cz := clampi(floori(z + HALF), 0, N - 1)
	return cz * N + cx

func bnode(b: Dictionary, f: int, x: int, z: int) -> int:
	return (int(b.cz) + z) * N + int(b.cx) + x if f == 0 else int(b.nodeBase) + (f - 1) * int(b.w) * int(b.d) + z * int(b.w) + x

func floor_of(n: int) -> int:
	if n < N * N: return 0
	var b: Dictionary = buildings[b_of(n)]
	return 1 + (n - int(b.nodeBase)) / (int(b.w) * int(b.d))

func cell_x(n: int) -> int:
	if n < N * N: return n % N
	var b: Dictionary = buildings[b_of(n)]; var a := int(b.w) * int(b.d)
	return int(b.cx) + ((n - int(b.nodeBase)) % a) % int(b.w)

func cell_z(n: int) -> int:
	if n < N * N: return n / N
	var b: Dictionary = buildings[b_of(n)]; var a := int(b.w) * int(b.d)
	return int(b.cz) + ((n - int(b.nodeBase)) % a) / int(b.w)

func world_x(n: int) -> float: return cell_x(n) + 0.5 - HALF
func world_z(n: int) -> float: return cell_z(n) + 0.5 - HALF

## ground height inside node n at world x,z (floors and stairs)
func node_y(n: int, x: float, z: float) -> float:
	var bi := b_of(n)
	if bi < 0: return height_at(x, z)
	var b: Dictionary = buildings[bi]; var y := float(b.y) + floor_of(n) * FLOOR_H; var r := ramp[n]
	if r == 0: return y
	var fx := x + HALF - cell_x(n); var fz := z + HALF - cell_z(n); var d := r - 1
	var t := (1.0 - fz) if d == 0 else fx if d == 1 else fz if d == 2 else (1.0 - fx)
	return y + (ramp_step[n] + clampf(t, 0.0, 1.0)) * FLOOR_H / STAIR_LEN

## what feet at height y stand on: the floor, or timber no more than a step above them
func ground_at(n: int, x: float, z: float, y: float) -> float:
	var g := node_y(n, x, z)
	return g if timber == null else maxf(g, timber.surface(x, z, maxf(y, g) + 0.46))

## node whose floor supports feet at height y
func node_at(x: float, z: float, y := -1e9) -> int:
	var c := ground_cell(x, z); var bi := b_of(c)
	if bi < 0: return c
	var b: Dictionary = buildings[bi]
	var f := clampi(floori((y - float(b.y) + 0.9) / FLOOR_H), 0, int(b.floors) - 1)
	var lx := c % N - int(b.cx); var lz := c / N - int(b.cz); var n := bnode(b, f, lx, lz)
	while f > 0 and (flags[n] & NF.HOLE):
		f -= 1; n = bnode(b, f, lx, lz)
	return n

## adjacent node ignoring edges; leaving an upper storey lands on the ground cell outside. -1 = none
func neighbor(n: int, dir: int) -> int:
	var key := n * 4 + dir
	if links.has(key) and (ramp[n] != 0 or n >= N * N): return links[key]
	var x := cell_x(n) + DX[dir]; var z := cell_z(n) + DZ[dir]
	if x < 0 or z < 0 or x >= N or z >= N: return -1
	if n < N * N: return z * N + x
	var b: Dictionary = buildings[b_of(n)]
	if x >= int(b.cx) and z >= int(b.cz) and x < int(b.cx) + int(b.w) and z < int(b.cz) + int(b.d): return n + DX[dir] + DZ[dir] * int(b.w)
	return z * N + x

func edge(n: int, dir: int) -> int: return edges[n * 4 + dir]
func passable(kind: int) -> bool: return _pass[kind] == 1

## set both sides of an edge (upper-storey exterior edges have only one side). Call on the server's `edge` message.
func set_edge(n: int, dir: int, kind: int) -> void:
	edges[n * 4 + dir] = kind
	if links.has(n * 4 + dir): return
	var m := neighbor(n, dir)
	if m >= 0 and not (n >= N * N and m < N * N): edges[m * 4 + (dir + 2) % 4] = kind

func can_pass(n: int, dir: int) -> bool:
	if _pass[edges[n * 4 + dir]] == 0: return false
	var m := neighbor(n, dir)
	return m >= 0 and not (flags[m] & NF.BLOCKED)

## call on the server's `felled` message and for every id in welcome.felled
func fell_tree(id: int) -> bool:
	if id < 0 or id >= trees.size() or trees[id].felled: return false
	trees[id].felled = true; var c := ground_cell(trees[id].x, trees[id].z); tree_at.erase(c); flags[c] &= ~NF.BLOCKED
	return true


# --- movement: e = {x, z, node, y?, vault?, kind?}; mutates x, z, node. Vertical motion is the caller's job.
func move(e: Dictionary, dx: float, dz: float, r := PLAYER_R) -> Dictionary:
	var steps := maxi(1, ceili(sqrt(dx * dx + dz * dz) / 0.3))
	for s in steps:
		e.x += dx / steps; e.z += dz / steps
		if timber != null and e.has("y") and not e.get("vault", false): timber.push(e, r, e.y, e.has("kind"))
		_resolve(e, r)
	return e

func _resolve(e: Dictionary, r: float) -> void:
	var rr := r + WALL_T / 2.0
	for it in 2:
		var cx := float(cell_x(e.node) - HALF); var cz := float(cell_z(e.node) - HALF)
		var fx: float = e.x - cx; var fz: float = e.z - cz
		var n: int = e.node
		var open := [_open(n, 0), _open(n, 1), _open(n, 2), _open(n, 3)]
		if not open[3] and fx < rr: fx = rr
		if not open[1] and fx > 1.0 - rr: fx = 1.0 - rr
		if not open[0] and fz < rr: fz = rr
		if not open[2] and fz > 1.0 - rr: fz = 1.0 - rr
		for c in [[0, 3, 0, 0], [0, 1, 1, 0], [2, 3, 0, 1], [2, 1, 1, 1]]:  # wall ends poking into this cell's corners
			if not open[c[0]] or not open[c[1]]: continue
			var na := neighbor(n, c[0]); var nb := neighbor(n, c[1])
			if _open(na, c[1]) and _open(nb, c[0]): continue
			var ox: float = fx - c[2]; var oz: float = fz - c[3]; var d := sqrt(ox * ox + oz * oz)
			if d < rr and d > 1e-5: fx = c[2] + ox / d * rr; fz = c[3] + oz / d * rr
		if n < N * N:  # trees are round
			for j in range(-1, 2):
				for i in range(-1, 2):
					var t = tree_at.get(n + j * N + i)
					if t == null: continue
					var T: Dictionary = trees[t]; var ox: float = cx + fx - T.x; var oz: float = cz + fz - T.z; var d := sqrt(ox * ox + oz * oz); var R: float = r + 0.28 * T.s
					if d < R and d > 1e-5: fx += ox / d * (R - d); fz += oz / d * (R - d)
		e.x = cx + fx; e.z = cz + fz
		var dir := -1
		if fx < 0: dir = 3
		elif fx >= 1: dir = 1
		elif fz < 0: dir = 0
		elif fz >= 1: dir = 2
		if dir < 0: return
		if open[dir]: e.node = neighbor(n, dir)
		else:
			e.x = cx + minf(1.0 - rr, maxf(rr, fx)); e.z = cz + minf(1.0 - rr, maxf(rr, fz)); return

func _open(n: int, dir: int) -> bool:
	if n < 0 or not (_pass[edges[n * 4 + dir]] == 1 or (timber != null and timber.owns(n, dir))): return false
	var m := neighbor(n, dir)
	if m < 0: return false
	return not (flags[m] & NF.BLOCKED) or (m < N * N and tree_at.has(m))


# --- sight: 3D line test against walls, floors and terrain. Fraction travelled in [0,1]; 1 = clear.
func raycast(x0: float, y0: float, z0: float, x1: float, y1: float, z1: float) -> float:
	var f := _raycast(x0, y0, z0, x1, y1, z1)
	if timber != null:
		var h = timber.hit(x0, y0, z0, x1, y1, z1)
		if h != null and h.f < f: return h.f
	return f

func _node_at_air(cx: int, cz: int, y: float) -> int:
	if cx < 0 or cz < 0 or cx >= N or cz >= N: return -2
	var c := cz * N + cx; var bi := b_of(c)
	if bi < 0: return c
	var b: Dictionary = buildings[bi]; var f := floori((y - float(b.y)) / FLOOR_H)
	return -1 if f >= int(b.floors) else bnode(b, maxi(0, f), cx - int(b.cx), cz - int(b.cz))

func _see_edge(n: int, dir: int, y: float) -> bool:
	var k := edges[n * 4 + dir]
	if k == EDGE.OPEN or k == EDGE.RAIL or (timber != null and timber.owns(n, dir)): return true
	var h := y - (height_at(world_x(n), world_z(n)) if b_of(n) < 0 else float(buildings[b_of(n)].y) + floor_of(n) * FLOOR_H)
	if k == EDGE.WINDOW or k == EDGE.WINDOW_BROKEN: return h > SILL_H and h < WIN_TOP
	if k == EDGE.DOORWAY or k == EDGE.DOOR_OPEN: return h < DOOR_H
	if k == EDGE.FENCE or k == EDGE.STRUCT: return h > 2.6
	return false

func _raycast(x0: float, y0: float, z0: float, x1: float, y1: float, z1: float) -> float:
	var dx := x1 - x0; var dz := z1 - z0; var dy := y1 - y0
	var cx := floori(x0 + HALF); var cz := floori(z0 + HALF)
	var sx := signf(dx); var sz := signf(dz)
	var ix := absf(1.0 / dx) if dx != 0.0 else INF; var iz := absf(1.0 / dz) if dz != 0.0 else INF
	var tx := ((cx + 1 - (x0 + HALF)) if sx > 0 else (x0 + HALF - cx)) * ix if dx != 0.0 else INF
	var tz := ((cz + 1 - (z0 + HALF)) if sz > 0 else (z0 + HALF - cz)) * iz if dz != 0.0 else INF
	var cur := _node_at_air(cx, cz, y0); var last := 0.0
	for g in 4000:
		var t := minf(tx, tz); var y := y0 + dy * minf(1.0, t)
		if cur >= 0 and b_of(cur) >= 0:
			var n2 := _node_at_air(cx, cz, y)
			if n2 != cur:
				var upper := -1 if n2 == -1 else maxi(cur, n2)
				if upper == -1 or not (flags[upper] & NF.HOLE): return (last + minf(1.0, t)) / 2.0
				cur = n2
		elif cur >= 0:
			var m := minf(1.0, t)
			if y < height_at(x0 + dx * m, z0 + dz * m) - 0.05: return m
		elif cur == -1:
			if _node_at_air(cx, cz, y) >= 0: return minf(1.0, t)
		if t >= 1.0: return 1.0
		var dir := ((1 if sx > 0 else 3) if tx < tz else (2 if sz > 0 else 0))
		cx += DX[dir]; cz += DZ[dir]
		if tx < tz: tx += ix
		else: tz += iz
		var nx := _node_at_air(cx, cz, y)
		if nx == -2: return t
		if cur >= 0 and b_of(cur) >= 0:
			if not _see_edge(cur, dir, y): return t
		elif nx >= 0 and b_of(nx) >= 0:
			if not _see_edge(nx, (dir + 2) % 4, y): return t
		elif cur >= 0 and not _see_edge(cur, dir, y): return t
		cur = nx; last = t
	return 1.0
