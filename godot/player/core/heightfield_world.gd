class_name HeightfieldPlayerWorld
extends PlayerWorld
## The exported z1 terrain (godot/world/height.bin from tools/export-world.mjs), the same bilinear lookup the game
## uses, plus solid boxes. Buildings are boxes here, so you can't go inside them: a stand-in until the world module
## gives the player doors, windows and storeys.

var H := PackedFloat32Array()
var tn := 0
var grid := 4.0
var half := 768.0
var water_y := 0.0
## solid boxes: {min: Vector3, max: Vector3}
var boxes: Array[Dictionary] = []


static func from_export(dir := "res://world/") -> HeightfieldPlayerWorld:
	var w := HeightfieldPlayerWorld.new()
	var txt := FileAccess.get_file_as_string(dir + "world.json")
	var meta = JSON.parse_string(txt) if txt != "" else null
	if not (meta is Dictionary):
		push_warning("[player] no exported world in %s, using a flat plain" % dir)
		return w
	w.H = FileAccess.get_file_as_bytes(dir + "height.bin").to_float32_array()
	w.tn = int(meta.verts); w.grid = float(meta.grid); w.half = float(meta.half); w.water_y = float(meta.get("water", 0.0))
	for b in meta.get("buildings", []):
		var x0 := float(b.x); var z0 := float(b.z)
		var top := float(b.y) + float(b.floors) * float(meta.get("floorHeight", 3.2))
		w.boxes.append({"min": Vector3(x0, -100.0, z0), "max": Vector3(x0 + float(b.w), top, z0 + float(b.d))})
	return w


func height_at(x: float, z: float) -> float:
	if tn < 2:
		return 0.0
	var gx := clampf((x + half) / grid, 0.0, tn - 1.001)
	var gz := clampf((z + half) / grid, 0.0, tn - 1.001)
	var i := int(gx); var j := int(gz); var u := gx - i; var v := gz - j; var q := j * tn + i
	return lerpf(lerpf(H[q], H[q + 1], u), lerpf(H[q + tn], H[q + tn + 1], u), v)


func ground_at(x: float, z: float, y: float) -> float:
	var g := height_at(x, z)
	# a box roof counts as floor when the feet are on or just above it
	for b in boxes:
		var mn: Vector3 = b.min; var mx: Vector3 = b.max
		if x > mn.x and x < mx.x and z > mn.z and z < mx.z and y > mx.y - 0.6:
			g = maxf(g, mx.y)
	return g


func is_water(x: float, z: float) -> bool:
	return height_at(x, z) < water_y - 0.2


func move(pos: Vector3, dx: float, dz: float, r: float) -> Vector2:
	var p := Vector2(pos.x + dx, pos.z + dz)
	p.x = clampf(p.x, -half + r, half - r); p.y = clampf(p.y, -half + r, half - r)
	for b in boxes:
		var mn: Vector3 = b.min; var mx: Vector3 = b.max
		if pos.y >= mx.y - 0.05 or pos.y + 1.7 < mn.y:
			continue
		# circle against box: push out along the shortest way
		var cx := clampf(p.x, mn.x, mx.x); var cz := clampf(p.y, mn.z, mx.z)
		var ox := p.x - cx; var oz := p.y - cz; var d2 := ox * ox + oz * oz
		if d2 >= r * r:
			continue
		if d2 > 1e-8:
			var d := sqrt(d2)
			p += Vector2(ox, oz) / d * (r - d)
		else: # centre inside: leave by the nearest face
			var e := [p.x - mn.x, mx.x - p.x, p.y - mn.z, mx.z - p.y]
			var k := 0
			for i in 4:
				if e[i] < e[k]: k = i
			match k:
				0: p.x = mn.x - r
				1: p.x = mx.x + r
				2: p.y = mn.z - r
				3: p.y = mx.z + r
	return p


func raycast(a: Vector3, b: Vector3) -> float:
	var best := 1.0
	var d := b - a
	for bx in boxes:
		var t := _ray_box(a, d, bx.min, bx.max)
		if t >= 0.0 and t < best:
			best = t
	# terrain: march, then refine the crossing
	var L := d.length()
	if L > 0.0 and tn >= 2:
		var steps := int(clampf(L / 1.5, 1, 400))
		var prev := 0.0
		for s in range(1, steps + 1):
			var t := float(s) / steps
			if t > best:
				break
			var p := a + d * t
			if p.y < height_at(p.x, p.z):
				var lo := prev; var hi := t
				for _i in 8:
					var m := (lo + hi) * 0.5
					var q := a + d * m
					if q.y < height_at(q.x, q.z): hi = m
					else: lo = m
				return minf(best, lo)
			prev = t
	return best


static func _ray_box(o: Vector3, d: Vector3, mn: Vector3, mx: Vector3) -> float:
	var t0 := 0.0; var t1 := 1.0
	for i in 3:
		if absf(d[i]) < 1e-9:
			if o[i] < mn[i] or o[i] > mx[i]: return -1.0
		else:
			var a := (mn[i] - o[i]) / d[i]; var b := (mx[i] - o[i]) / d[i]
			if a > b: var s := a; a = b; b = s
			t0 = maxf(t0, a); t1 = minf(t1, b)
			if t0 > t1: return -1.0
	return t0
