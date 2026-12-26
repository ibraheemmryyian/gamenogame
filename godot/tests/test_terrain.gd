## Terrain checks: the drawn ground must match the walkable ground (World.height_at, the same bilinear blend the
## server uses) on slopes and ridges, and neighbouring chunks at different detail levels must meet without cracks.

static func run(t) -> void:
	var S = load("res://core/world.gd")
	var W: Node = S.new(); W._ready()
	var T = load("res://world/terrain.gd")
	var nrm: PackedVector3Array = T.grid_normals(W)
	var half := float(W.HALF)
	# the steepest and most twisted 4 m squares on the map, where flat triangles miss the blend the most
	var tn: int = W.tn; var H: PackedFloat32Array = W.H
	var cells: Array = []
	for j in range(1, tn - 2):
		for i in range(1, tn - 2):
			var a := j * tn + i
			var tw := absf(H[a] + H[a + tn + 1] - H[a + 1] - H[a + tn])
			var sl := maxf(absf(H[a + 1] - H[a]), absf(H[a + tn] - H[a])) / float(W.grid)
			cells.append([tw + sl, i, j])
	cells.sort_custom(func(x, y): return x[0] > y[0])
	var worst_near := 0.0; var worst_far := 0.0; var count := 0
	var cache := {}
	for c in cells.slice(0, 300):
		var cx: int = c[1] * int(W.grid); var cz: int = c[2] * int(W.grid)
		var k := Vector2i(cx / T.CHUNK, cz / T.CHUNK)
		if not cache.has(k):
			cache[k] = [T.chunk_arrays(W, nrm, k.x * T.CHUNK, k.y * T.CHUNK, T.NEAR_STEP), T.chunk_arrays(W, nrm, k.x * T.CHUNK, k.y * T.CHUNK, T.FAR_STEP)]
		for s in 6:
			var gs: float = W.grid
			var x: float = cx + fposmod(s * 0.618 + 0.13, 1.0) * gs - half; var z: float = cz + fposmod(s * 0.382 + 0.71, 1.0) * gs - half
			var g: float = W.height_at(x, z)
			var hn: float = T.drawn_height(cache[k][0], k.x * T.CHUNK, k.y * T.CHUNK, T.NEAR_STEP, half, x, z)
			var hf: float = T.drawn_height(cache[k][1], k.x * T.CHUNK, k.y * T.CHUNK, T.FAR_STEP, half, x, z)
			worst_near = maxf(worst_near, absf(hn - g)); worst_far = maxf(worst_far, absf(hf - g)); count += 1
	print("terrain: %d slope points, drawn vs walkable height: near mesh %.3f m worst, 4 m triangles alone %.3f m worst" % [count, worst_near, worst_far])
	t.check(count >= 1500, "sampled many slope points (%d)" % count)
	t.check(worst_near < 0.05, "near ground mesh within 5 cm of the walkable height on the steepest slopes (worst %.3f m)" % worst_near)
	# crack check: the 1 m chunk's edge vertices lie on the neighbouring 4 m chunk's edge
	var a1: Array = T.chunk_arrays(W, nrm, 640, 640, T.NEAR_STEP); var a4: Array = T.chunk_arrays(W, nrm, 704, 640, T.FAR_STEP)
	var v1: PackedVector3Array = a1[Mesh.ARRAY_VERTEX]; var gap := 0.0
	for j in 65:
		var p := v1[j * 65 + 64]
		gap = maxf(gap, absf(p.y - T.drawn_height(a4, 704, 640, T.FAR_STEP, half, p.x + 0.0001, p.z)))
	t.check(gap < 1e-3, "1 m and 4 m chunks meet without a crack (gap %.5f m)" % gap)
	W.free()
