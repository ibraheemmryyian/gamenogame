class_name PlayerCrosshair
extends Control
## The crosshair, opened up by the weapon's spread, and the hit marker the server confirms:
## a white cross for a hit, larger and red for a headshot, a heavier mark for a kill.
## The HUD module can draw its own instead; it only needs the controller's hit_marker signal and crosshair_gap().

var gap := 6.0
var show_cross := true
var _mark_t := 9.0
var _head := false
var _kill := false


func _ready() -> void:
	set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	mouse_filter = Control.MOUSE_FILTER_IGNORE


func mark(head: bool, kill: bool) -> void:
	_mark_t = 0.0; _head = head; _kill = kill; queue_redraw()


func set_gap(px: float, visible_cross: bool) -> void:
	if absf(px - gap) > 0.25 or visible_cross != show_cross:
		gap = px; show_cross = visible_cross; queue_redraw()


func _process(dt: float) -> void:
	if _mark_t < 0.5:
		_mark_t += dt; queue_redraw()


func _draw() -> void:
	var c := size * 0.5
	if show_cross:
		var col := Color(1, 1, 1, 0.75); var L := 7.0; var g := gap + 3.0
		for d in [Vector2.RIGHT, Vector2.LEFT, Vector2.UP, Vector2.DOWN]:
			draw_line(c + d * g, c + d * (g + L), Color(0, 0, 0, 0.5), 3.0)
			draw_line(c + d * g, c + d * (g + L), col, 1.5)
		draw_circle(c, 1.2, col)
	if _mark_t < 0.35:
		var a := 1.0 - _mark_t / 0.35
		var col := Color(1.0, 0.25, 0.2, a) if _head else Color(1, 1, 1, a)
		var r0 := 8.0 if not _kill else 7.0
		var r1 := (15.0 if _head else 12.0) + (4.0 if _kill else 0.0)
		var w := 3.0 if _kill else 2.0
		for d in [Vector2(1, 1), Vector2(-1, 1), Vector2(1, -1), Vector2(-1, -1)]:
			var n: Vector2 = (d as Vector2).normalized()
			draw_line(c + n * r0, c + n * r1, col, w)
