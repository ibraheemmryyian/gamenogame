class_name CorePlayerWorld
extends PlayerWorld
## Plugs the shared World (exact port of shared/world.js) into the player module's PlayerWorld interface,
## so the local player collides with walls, doors, windows, storeys, stairs and trees the way the server does.

func _node(p: Vector3) -> int: return World.node_at(p.x, p.z, p.y)


func ground_at(x: float, z: float, y: float) -> float:
	return World.ground_at(World.node_at(x, z, y), x, z, y)


func move(pos: Vector3, dx: float, dz: float, r: float) -> Vector2:
	var e := {x = pos.x, z = pos.z, node = _node(pos), y = pos.y}
	World.move(e, dx, dz, r)
	return Vector2(e.x, e.z)


func raycast(a: Vector3, b: Vector3) -> float:
	return World.raycast(a.x, a.y, a.z, b.x, b.y, b.z)


func is_water(x: float, z: float) -> bool:
	return (World.flags[World.ground_cell(x, z)] & World.NF.WATER) != 0


## a window the player faces within 0.7 m, in the cell they stand in
func window_ahead(pos: Vector3, yaw: float) -> Dictionary:
	var n := _node(pos); var fx := pos.x + World.HALF - World.cell_x(n); var fz := pos.z + World.HALF - World.cell_z(n)
	var sx := sin(yaw); var sz := cos(yaw); var dir := 0; var gap := 0.0
	if absf(sx) > absf(sz):
		dir = 1 if sx > 0 else 3; gap = (1.0 - fx) if sx > 0 else fx
	else:
		dir = 2 if sz > 0 else 0; gap = (1.0 - fz) if sz > 0 else fz
	var k := World.edge(n, dir)
	if gap > 0.7 or (k != World.EDGE.WINDOW and k != World.EDGE.WINDOW_BROKEN): return {}
	return {dir = Vector2(World.DX[dir], World.DZ[dir]), at = Vector2(World.world_x(n) + World.DX[dir] * 0.5, World.world_z(n) + World.DZ[dir] * 0.5), broken = k == World.EDGE.WINDOW_BROKEN}


## climbing through a broken window: the opening is the way, so nothing in it stops the body
func move_vault(pos: Vector3, dx: float, dz: float, _r: float) -> Vector2:
	return Vector2(pos.x + dx, pos.z + dz)
