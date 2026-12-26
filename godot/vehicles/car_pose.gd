## How a parked car sits on the ground: a port of carPose from client/src/render/scenery.js (PR #3).
## The car rests on its four wheels, pitches and rolls with the ground under the axles (at most 24 degrees),
## and rises where the ground under a bumper or sill would cut into the body.
extends RefCounted

const MAX_TILT_DEG := 24.0


## height: Callable(x, z) -> ground height. size = [width, height, length] in metres.
## Returns {basis: Basis (x = right, y = up, z = forward), origin: Vector3, ground, y, tilt,
##          right, up, forward: Array} (the last three as 64-bit [x, y, z]).
static func pose(height: Callable, x: float, z: float, rot: float, size: Array) -> Dictionary:
	var sx: float = size[0]; var sz: float = size[2]; var s := sin(rot); var k := cos(rot)
	var wx := sx * 0.4; var lz := sz * 0.3; var bz := sz * 0.47
	var at := func(u: float, v: float) -> float: return height.call(x + k * u + s * v, z - s * u + k * v)
	var fl: float = at.call(-wx, lz); var fr: float = at.call(wx, lz); var rl: float = at.call(-wx, -lz); var rr: float = at.call(wx, -lz)
	var F := [s * 2 * lz, (fl + fr - rl - rr) / 2.0, k * 2 * lz]
	var R := [k * 2 * wx, (fr + rr - fl - rl) / 2.0, -s * 2 * wx]
	var up := _norm(_cross(F, R))
	var mx := sin(deg_to_rad(MAX_TILT_DEG)); var h := sqrt(up[0] * up[0] + up[2] * up[2])
	if h > mx:
		var q := mx / h; up = [up[0] * q, sqrt(1 - mx * mx), up[2] * q]
	F = _norm(F); var d: float = F[0] * up[0] + F[1] * up[1] + F[2] * up[2]
	F = _norm([F[0] - up[0] * d, F[1] - up[1] * d, F[2] - up[2] * d]); R = _cross(up, F)
	var mid := (fl + fr + rl + rr) / 4.0
	var lift := 0.0
	for p in [[-wx, bz], [wx, bz], [-wx, -bz], [wx, -bz], [0.0, bz], [0.0, -bz], [-wx, 0.0], [wx, 0.0]]:
		var plane: float = mid + R[1] * p[0] + F[1] * p[1]
		lift = maxf(lift, at.call(p[0], p[1]) - plane - 0.1)
	var y := mid + lift
	var b := Basis(Vector3(R[0], R[1], R[2]), Vector3(up[0], up[1], up[2]), Vector3(F[0], F[1], F[2]))
	return {"basis": b, "origin": Vector3(x, y, z), "ground": height.call(x, z), "y": y, "tilt": acos(minf(1.0, up[1])), "right": R, "up": up, "forward": F}


static func _cross(a: Array, b: Array) -> Array:
	return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


static func _norm(a: Array) -> Array:
	var l := sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])
	if l == 0.0: l = 1.0
	return [a[0] / l, a[1] / l, a[2] / l]
