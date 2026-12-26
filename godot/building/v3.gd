## Small 3-vector helpers on plain Arrays [x, y, z] of 64-bit floats.
## The timber rules use these instead of Vector3 (32-bit) so the ghost the
## client shows agrees with the server's JavaScript to the last centimetre.
# use: const V := preload("res://building/v3.gd")


static func add(a: Array, b: Array, k := 1.0) -> Array:
	return [a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k]


static func sub(a: Array, b: Array) -> Array:
	return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]


static func dot(a: Array, b: Array) -> float:
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


static func cross(a: Array, b: Array) -> Array:
	return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


static func length(a: Array) -> float:
	return hyp3(a[0], a[1], a[2])


static func norm(a: Array) -> Array:
	var l := length(a)
	if l == 0.0: l = 1.0
	return [a[0] / l, a[1] / l, a[2] / l]


static func mix(a: Array, b: Array, t: float) -> Array:
	return [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t]


static func scale(a: Array, k: float) -> Array:
	return [a[0] * k, a[1] * k, a[2] * k]


static func neg(a: Array) -> Array:
	return [-a[0], -a[1], -a[2]]


static func copy(a: Array) -> Array:
	return [float(a[0]), float(a[1]), float(a[2])]


static func to_vec(a: Array) -> Vector3:
	return Vector3(a[0], a[1], a[2])


static func from_vec(v: Vector3) -> Array:
	return [float(v.x), float(v.y), float(v.z)]


## JavaScript's Math.round: halves go up, also for negatives (-1.5 -> -1)
static func jround(v: float) -> float:
	return floor(v + 0.5)


## round to a millimetre the way the JavaScript rules do
static func r3(v: float) -> float:
	return jround(v * 1000.0) / 1000.0


static func r3a(a: Array) -> Array:
	return [r3(a[0]), r3(a[1]), r3(a[2])]


## Math.hypot exactly as V8 computes it (scaled, compensated sum), so lengths
## agree with the server to the last bit and borderline rules decide alike
static func hyp2(a: float, b: float) -> float:
	a = absf(a); b = absf(b)
	var m := maxf(a, b)
	if m == 0.0 or is_nan(m): return m
	if is_inf(m): return INF
	var x := a / m; var y := b / m
	var sum := x * x; var comp := 0.0
	var summand := y * y - comp; var pre := sum + summand
	return sqrt(pre) * m


static func hyp3(a: float, b: float, c: float) -> float:
	a = absf(a); b = absf(b); c = absf(c)
	var m := maxf(a, maxf(b, c))
	if m == 0.0 or is_nan(m): return m
	if is_inf(m): return INF
	var sum := 0.0; var comp := 0.0
	for v in [a, b, c]:
		var n: float = v / m; var summand := n * n - comp; var pre := sum + summand
		comp = (pre - sum) - summand; sum = pre
	return sqrt(sum) * m
