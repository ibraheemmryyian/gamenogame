class_name NoiseStrip
extends Control
## The loudness strip, drawn as a chalk line (port of Strip in client/src/ui/strip.js). Distance runs outward from the
## middle, so a noise physically travels to the metre mark where it dies. Also used, without marks, on the title screen.

const TRAVEL := 0.5
const LINGER := 1.7
const MARKS := [10, 50, 150, 400]

var marks := true
var max_pulses := 26
var gain := 1.0
var level := 0.0
var pulses: Array = []
var bins := PackedFloat32Array()
var t := 0.0
var phase := 0.0
var q := 1.0  # pixel scale


func _init() -> void:
	bins.resize(26); mouse_filter = MOUSE_FILTER_IGNORE


## a noise of radius r metres. sharp < 1 for soft sounds
func pulse(r: float, sharp := 1.0) -> void:
	pulses.append({"r": r, "t": t, "sharp": sharp})
	if pulses.size() > max_pulses: pulses.pop_front()


## dead: [distance, awake] pairs, drawn as scratches under the line at their distance
func set_dead(list: Array) -> void:
	var b := PackedFloat32Array(); b.resize(bins.size())
	for e in list:
		if e[0] < UiLogic.STRIP_MAX: b[mini(b.size() - 1, int(UiLogic.strip_pos(e[0]) * b.size()))] += float(e[1])
	for i in bins.size(): bins[i] += (b[i] - bins[i]) * 0.35


func step(dt: float, lv := 0.0) -> void:
	t += dt; phase += dt; level = lv
	pulses = pulses.filter(func(p): return t - p.t < TRAVEL + LINGER)
	queue_redraw()


func _amp(u: float) -> float:
	var a := 0.0
	for p in pulses:
		var end := UiLogic.strip_pos(p.r); var age: float = t - p.t
		var front := end * pow(minf(1.0, age / TRAVEL), 0.8)
		if u > front + 0.012 or end <= 0.0: continue
		var fade := 1.0 if age < TRAVEL else 1.0 - (age - TRAVEL) / LINGER
		var die := maxf(0.0, 1.0 - pow(u / end, 2.6))
		var wake := exp(-(front - u) * (5.0 if age < TRAVEL else 1.6))
		a += (0.42 + 0.58 * end) * fade * fade * die * (0.35 + 0.65 * wake) * float(p.sharp)
	return minf(1.0, a)


func _draw() -> void:
	var W := size.x; var H := size.y
	if W <= 0: return
	var mid := W / 2.0; var half := W / 2.0 - 4 * q; var base := H * 0.5 if marks else H * 0.55
	if marks:
		var px := maxf(10 * q, H * 0.155); var font := UiStyle.text(600)
		for m in MARKS:
			for s in [-1, 1]:
				var x: float = mid + s * UiLogic.strip_pos(m) * half
				draw_rect(Rect2(x - q, base - 5 * q, 3 * q, 10 * q), UiStyle.SHADE)
				draw_rect(Rect2(x, base - 4 * q, q, 8 * q), Color(UiStyle.CHALK, 0.55))
				var tw := font.get_string_size(str(m), HORIZONTAL_ALIGNMENT_LEFT, -1, int(px)).x
				draw_string_outline(font, Vector2(x - tw / 2, H - 2 * q), str(m), HORIZONTAL_ALIGNMENT_LEFT, -1, int(px), int(3 * q), UiStyle.SHADE)
				draw_string(font, Vector2(x - tw / 2, H - 2 * q), str(m), HORIZONTAL_ALIGNMENT_LEFT, -1, int(px), Color(UiStyle.CHALK, 0.55))
		var n := bins.size()
		for i in n:
			var k := minf(7.0, bins[i])
			if k < 0.12: continue
			for s in [-1, 1]:
				for j in int(ceil(k)):
					var uu := (i + fmod(j * 0.618 + i * 0.37, 1.0)) / n; var x: float = mid + s * uu * half
					var l := (4 + (i * 7 + j * 5) % 5) * q * minf(1.0, 0.5 + k / 5.0)
					var a := minf(1.0, k - j + 0.15); var dx := float(((j * 3 + i) % 3) - 1) * 2 * q
					draw_line(Vector2(x, base + 6 * q), Vector2(x + dx, base + 6 * q + l), Color(UiStyle.SHADE, UiStyle.SHADE.a * a), 4 * q)
					draw_line(Vector2(x, base + 6 * q), Vector2(x + dx, base + 6 * q + l), Color(UiStyle.RED, a), 1.7 * q)
	var lv := maxf(level, 0.0); var stp := maxf(1.0, 1.5 * q)
	var pts := PackedVector2Array(); var x := -half
	while x <= half:
		var uu := absf(x) / half; var a := _amp(uu); var k := uu * 145
		var wob := sin(k + 1.7 * sin(k * 0.37)) * 0.62 + sin(k * 2.31 + 4) * 0.38
		pts.append(Vector2(mid + x, base + wob * sin(phase * 26 - uu * 60) * a * base * 0.92 * gain + sin(x * 0.021 / q + 3) * 0.7 * q + (randf() - 0.5) * a * 3 * q))
		x += stp
	if pts.size() > 1:
		draw_polyline(pts, UiStyle.SHADE, 4.5 * q, true)
		draw_polyline(pts, UiStyle.RED if lv >= 100 else UiStyle.CHALK, 1.7 * q, true)
	if marks and lv > 1.5:
		for s in [-1, 1]:
			var bx: float = mid + s * UiLogic.strip_pos(lv) * half; var y := base * 0.62
			var curve := PackedVector2Array()
			for i in 9:  # the quadratic bracket at the current loudness
				var tt := i / 8.0; var p0 := Vector2(bx - s * 4 * q, base - y); var p1 := Vector2(bx + s * 3 * q, base); var p2 := Vector2(bx - s * 4 * q, base + y)
				curve.append(p0.lerp(p1, tt).lerp(p1.lerp(p2, tt), tt))
			draw_polyline(curve, UiStyle.SHADE, 5 * q, true)
			draw_polyline(curve, UiStyle.RED if lv >= 100 else UiStyle.CHALK, 2.2 * q, true)
