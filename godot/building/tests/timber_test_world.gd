## The same small test world as tools/godot/timber-fixtures.mjs: gentle analytic hills,
## one building, a pond, three trees and a haven far away.
extends RefCounted

const N := 1536
const HALF := 768

var trees := [{"x": 6.4, "z": -3.2, "s": 1.0}, {"x": -7.5, "z": 5.5, "s": 1.2}, {"x": 12.3, "z": 9.8, "s": 0.9}]
var tree_cells := {}


func _init() -> void:
	for i in trees.size(): tree_cells[ground_cell(trees[i].x, trees[i].z)] = i


func height_at(x: float, z: float) -> float:
	return 20 + 0.035 * x + 0.5 * sin(z * 0.27) + 0.3 * cos(x * 0.19 + z * 0.05)


func ground_cell(x: float, z: float) -> int:
	return clampi(int(floor(z + HALF)), 0, N - 1) * N + clampi(int(floor(x + HALF)), 0, N - 1)


func building_of(c: int) -> int:
	var x := c % N - HALF; var z := int(c / N) - HALF
	return 0 if (x >= -20 and x < -12 and z >= -20 and z < -13) else -1


func cell_flags(c: int) -> int:
	var x := c % N - HALF; var z := int(c / N) - HALF; var f := 0
	if tree_cells.has(c): f |= 1
	if x >= 14 and x < 18 and z >= -16 and z < -12: f |= 64
	if x == -3 and z == -14: f |= 1
	return f


func tree_at(c: int) -> int:
	return tree_cells.get(c, -1)


func tree_info(i: int) -> Dictionary:
	return trees[i]


func haven():
	return {"x": HALF + 60, "z": HALF + 60, "r": 10}


func raycast_static(x0: float, y0: float, z0: float, x1: float, y1: float, z1: float) -> float:
	for i in range(1, 257):
		var t := i / 256.0
		if y0 + (y1 - y0) * t < height_at(x0 + (x1 - x0) * t, z0 + (z1 - z0) * t) - 0.05: return t
	return 1.0


## edges: all open; the rules' own changes are recorded like the server's world would
var edges_set := {}


func edge(_n: int, _d: int) -> int:
	return 0


func set_edge(n: int, d: int, kind: int) -> void:
	edges_set[n * 4 + d] = kind


func world_x(n: int) -> float:
	return n % N + 0.5 - HALF


func world_z(n: int) -> float:
	return int(n / N) + 0.5 - HALF
