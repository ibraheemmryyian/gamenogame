## The questions the building rules ask of the map, answered by the lead's World autoload (core/world.gd,
## an exact port of shared/world.js). timber_rules.gd and blueprints.gd only talk to this, so tests can hand
## them a small made-up world instead.
extends RefCounted

var W  # the World autoload, or any object with the same methods


func _init(world_node) -> void:
	W = world_node


func height_at(x: float, z: float) -> float: return W.height_at(x, z)
func ground_cell(x: float, z: float) -> int: return W.ground_cell(x, z)
func building_of(n: int) -> int: return W.b_of(n)
func cell_flags(n: int) -> int: return W.flags[n]
func tree_at(n: int) -> int: return W.tree_at.get(n, -1)
func tree_info(i: int) -> Dictionary: return W.trees[i]
func neighbor(n: int, d: int) -> int: return W.neighbor(n, d)
func edge(n: int, d: int) -> int: return W.edge(n, d)
func set_edge(n: int, d: int, kind: int) -> void: W.set_edge(n, d, kind)
func world_x(n: int) -> float: return W.world_x(n)
func world_z(n: int) -> float: return W.world_z(n)
func node_y(n: int) -> float: return W.node_y(n, W.world_x(n), W.world_z(n))


## the world's own raycast, without the timber (the rules add the timber themselves)
func raycast_static(x0: float, y0: float, z0: float, x1: float, y1: float, z1: float) -> float:
	return W._raycast(x0, y0, z0, x1, y1, z1)


## sites in world.json are in world metres; the rule that keeps the haven clear counts cells
func haven():
	for s in W.meta.get("sites", []):
		if s.id == "haven": return {"x": float(s.x) + W.HALF, "z": float(s.z) + W.HALF, "r": float(s.r)}
	return null
