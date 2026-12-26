class_name HudCompass
extends Control
## The compass strip with heard-sound marks (port of Compass in client/src/ui/strip.js). A gunshot to the south-west
## leaves a chalk chevron at its bearing with "Gunshot, 150 m" under it; loud ones are red and stay longer.

const POINTS := [["N", 0], ["E", 90], ["S", 180], ["W", 270]]

var heading := 0.0  # degrees, 0 = north
var span := 150.0
var marks: Array = []
var t := 0.0
var q := 1.0


func _init() -> void:
	mouse_filter = MOUSE_FILTER_IGNORE


## something heard. key merges repeats (a car alarm is one mark, not fifty)
func heard(key: String, kind: String, deg: float, dist: float, strong: bool) -> void:
	var m = null
	for e in marks:
		if e.key == key: m = e; break
	if m == null:
		m = {"key": key}; marks.append(m)
	m.merge({"kind": kind, "deg": deg, "dist": dist, "t": t, "strong": strong}, true)
	if marks.size() > 14: marks.pop_front()


func step(dt: float, heading_deg: float) -> void:
	t += dt; heading = heading_deg
	marks = marks.filter(func(m): return t - m.t < (9.0 if m.strong else 5.0))
	queue_redraw()


func _x(deg: float) -> float:
	return size.x / 2 + UiLogic.turn(heading, deg) / span * size.x


func _draw() -> void:
	var W := size.x; var H := size.y
	if W <= 0: return
	var u := H / 58.0; var y := 28 * u
	var edge := func(x: float) -> float: return clampf(minf(x, W - x) / (W * 0.16), 0.0, 1.0)
	for d in range(0, 360, 15):
		if d % 90 == 0: continue
		var x := _x(d)
		if x < 0 or x > W: continue
		var a: float = edge.call(x) * 0.85; var l := (9 if d % 45 == 0 else 5) * u
		draw_rect(Rect2(x - 1.5 * q, y - l, 3 * q, l), Color(UiStyle.SHADE, UiStyle.SHADE.a * a))
		draw_rect(Rect2(x - 0.5 * q, y - l, q, l), Color(UiStyle.CHALK, a))
	var big := UiStyle.stencil(); var fs := int(22 * u)
	for p in POINTS:
		var x := _x(p[1])
		if x < 0 or x > W: continue
		var a: float = edge.call(x); var tw := big.get_string_size(p[0], HORIZONTAL_ALIGNMENT_LEFT, -1, fs).x
		draw_string_outline(big, Vector2(x - tw / 2, y), p[0], HORIZONTAL_ALIGNMENT_LEFT, -1, fs, int(4 * q), Color(UiStyle.SHADE, UiStyle.SHADE.a * a))
		draw_string(big, Vector2(x - tw / 2, y), p[0], HORIZONTAL_ALIGNMENT_LEFT, -1, fs, Color(UiStyle.CHALK, a))
	var tri := PackedVector2Array([Vector2(W / 2, 7 * u), Vector2(W / 2 - 4.5 * u, 0), Vector2(W / 2 + 4.5 * u, 0)])
	draw_colored_polygon(tri, UiStyle.CHALK)
	draw_polyline(PackedVector2Array([tri[0], tri[1], tri[2], tri[0]]), UiStyle.SHADE, 2 * q, true)
	var used: Array = []; var small := UiStyle.text(600); var sfs := int(14 * u)
	var rev := marks.duplicate(); rev.reverse()
	for m in rev:
		var age: float = t - m.t; var life := 9.0 if m.strong else 5.0; var a := minf(1.0, (life - age) / 2.0)
		var x := _x(m.deg); var off := -1 if x < W * 0.06 else (1 if x > W * 0.94 else 0); x = clampf(x, W * 0.06, W * 0.94)
		var s := (5 + 9 * exp(-age * 5)) * u; var col: Color = UiStyle.RED if m.strong else UiStyle.CHALK
		var pts: PackedVector2Array
		if off != 0: pts = PackedVector2Array([Vector2(x - off * s * 0.5, y + 7 * u - s * 0.7), Vector2(x + off * s * 0.5, y + 7 * u), Vector2(x - off * s * 0.5, y + 7 * u + s * 0.7)])
		else: pts = PackedVector2Array([Vector2(x - s * 0.7, y + 5 * u), Vector2(x, y + 5 * u + s), Vector2(x + s * 0.7, y + 5 * u)])
		draw_polyline(pts, Color(UiStyle.SHADE, UiStyle.SHADE.a * a), 6 * q, true)
		draw_polyline(pts, Color(col, a), 2.4 * q, true)
		var label := UiLogic.sound_label(m.kind)
		if label == "": label = str(m.kind)
		var txt := "%s, %s" % [label, UiLogic.roughly(m.dist)]
		var w := small.get_string_size(txt, HORIZONTAL_ALIGNMENT_LEFT, -1, sfs).x
		var tx := clampf(x, w / 2 + 4 * q, W - w / 2 - 4 * q)
		var clash := false
		for e in used:
			if absf(e[0] - tx) < (e[1] + w) / 2 + 8 * q: clash = true; break
		if clash: continue
		used.append([tx, w])
		draw_string_outline(small, Vector2(tx - w / 2, H - 3 * u), txt, HORIZONTAL_ALIGNMENT_LEFT, -1, sfs, int(4 * q), Color(UiStyle.SHADE, UiStyle.SHADE.a * a))
		draw_string(small, Vector2(tx - w / 2, H - 3 * u), txt, HORIZONTAL_ALIGNMENT_LEFT, -1, sfs, Color(col, a))
