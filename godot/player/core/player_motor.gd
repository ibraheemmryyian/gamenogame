class_name PlayerMotor
extends RefCounted
## The local player's predicted movement and camera, a line-by-line port of Player in client/src/player.js.
## Same speeds, acceleration, gravity, jump, slope and water slowdown, step smoothing, vault, recoil spring,
## shoulder camera and first-person head camera, so the Godot client moves exactly like the web client
## and the server's movement checks accept it. No nodes here: it is tested headless.

const GRAVITY := 18.0
const JUMP_V := 5.4
const VAULT_S := 0.62
const EYE := 1.62
const EYE_CROUCH := 1.12
const MV := PlayerMath.MV

var world: PlayerWorld
var x := 0.0
var y := 0.0
var z := 0.0
var vx := 0.0
var vz := 0.0
var vy := 0.0
var yaw := 0.0
var pitch := 0.0
var grounded := true
var crouch := false
var mv := 0
var speed := 0.0
var aim := false
var light := false
var tired := false
var vault: Dictionary = {}
## render-only smoothing
var off := Vector3.ZERO
var eye := EYE
var step_y := 0.0
var kick := 0.0
var kick_v := 0.0
var shake := 0.0
var shoulder := 1.0
var sh := 1.0
var aim_t := 0.0
var cam_dist := 2.6
var dip := 0.0
var load := 0.0           # extra camera distance (a log on the shoulder)
var view := "third"       # "first" puts the camera in the head
var bob_ph := 0.0         # advances half a turn per footstep
var bob_a := 0.0
var stride := 0.0
var move_yaw := 0.0
var events: Array[Dictionary] = []   # {k: "step"|"land"|"jump"|"vault", ...}; the controller drains them
var clock := 0.0          # seconds, drives the camera wobble

var _r := 0.32


func _init(p_world: PlayerWorld = null) -> void:
	world = p_world if p_world else PlayerWorld.new()
	_r = PlayerData.const_f("PLAYER_R", 0.32)


func pos() -> Vector3:
	return Vector3(x, y, z)


## Put the player somewhere (spawn, or a correction from the server). Small corrections glide, big ones cut.
func place(px: float, py: float, pz: float, hard := true) -> void:
	var r := Vector3(x, y, z) + off
	x = px; y = py; z = pz; vault = {}; vy = 0.0
	var d := r.distance_to(Vector3(px, py, pz))
	if not hard and d < 4.0:
		off = r - Vector3(px, py, pz)
	else:
		off = Vector3.ZERO; vx = 0.0; vz = 0.0
	var g := world.ground_at(px, pz, py)
	if py < g or py - g < 0.35:
		y = g; grounded = true
	else:
		grounded = false


## Mouse look. sens 1 = the web client's default; aiming slows it down.
func look(dx: float, dy: float, sens := 1.0, invert := false) -> void:
	var k := 0.0022 * sens * (1.0 - 0.45 * aim_t)
	yaw = fmod(yaw - dx * k, TAU)
	pitch = clampf(pitch - dy * k * (-1.0 if invert else 1.0), -1.35, 1.3)


## cmd: {mx: right +1, mz: forward +1, sprint: bool, aim: bool, stamina: 0..100, slow: 0..1}
func step(dt: float, cmd: Dictionary) -> void:
	dt = minf(dt, 0.1)
	var cmx: float = cmd.get("mx", 0.0); var cmz: float = cmd.get("mz", 0.0)
	var stamina: float = cmd.get("stamina", 100.0)
	var mag := Vector2(cmx, cmz).length()
	var f := PlayerMath.forward(yaw); var rt := PlayerMath.right_of(yaw)
	if stamina <= 2.0: tired = true
	elif stamina > 18.0: tired = false
	aim = bool(cmd.get("aim", false)) and vault.is_empty()
	var want := MV.IDLE
	if mag >= 0.1:
		if crouch: want = MV.SNEAK
		elif cmd.get("sprint", false) and cmz > 0.1 and not aim and not tired: want = MV.RUN
		else: want = MV.WALK
	var sp: float = [0.0, PlayerData.speed("sneak"), PlayerData.speed("walk"), PlayerData.speed("run")][want]
	if aim and want == MV.WALK: sp *= 0.62
	var tx := 0.0; var tz := 0.0
	if mag > 0.1:
		var ux := (f.x * cmz + rt.x * cmx) / mag; var uz := (f.y * cmz + rt.y * cmx) / mag
		var sl := world.slope_ahead(x, z, ux, uz)
		sp *= clampf(1.0 / (1.0 + maxf(0.0, sl) * 1.1), 0.45, 1.0) * (0.5 if world.is_water(x, z) else 1.0) \
			* (1.0 - float(cmd.get("slow", 0.0))) * (0.8 if cmz < -0.1 else 1.0)
		tx = ux * sp; tz = uz * sp; move_yaw = atan2(ux, uz)
	var a := 1.0 - exp(-dt * (13.0 if grounded else 1.6))
	vx += (tx - vx) * a; vz += (tz - vz) * a
	var x0 := x; var z0 := z; var y0 := y
	if not vault.is_empty():
		_vault(dt)
	else:
		_walk(vx * dt, vz * dt)
		_vertical(dt, y0)
	var moved := Vector2(x - x0, z - z0).length()
	speed = moved / dt if dt > 0.0 else 0.0
	if dt > 0.0 and vault.is_empty(): # sliding along a wall must not keep pushing into it
		var wx := (x - x0) / dt; var wz := (z - z0) / dt
		if absf(wx) < absf(vx): vx = wx
		if absf(wz) < absf(vz): vz = wz
	if speed < 0.25: mv = MV.IDLE
	elif want == MV.IDLE: mv = MV.SNEAK if crouch else MV.WALK
	else: mv = want
	if grounded and mv != MV.IDLE:
		stride += moved
		var len: float = [1.0, 0.75, 0.82, 1.35][mv]
		bob_ph += moved * PI / len
		if stride > len:
			stride = 0.0; events.append({"k": "step", "mv": mv})


func _walk(dx: float, dz: float) -> void:
	var steps := maxi(1, ceili(Vector2(dx, dz).length() / 0.25))
	for _s in steps:
		var p := world.move(Vector3(x, y, z), dx / steps, dz / steps, _r)
		x = p.x; z = p.y


func _vertical(dt: float, _y0: float) -> void:
	var g := ground_y()
	if grounded:
		if y - g > 0.6: # walked off something
			grounded = false; vy = 0.0
		else:
			step_y = clampf(step_y + y - g, -0.7, 0.7); y = g; return
	vy = maxf(-45.0, vy - GRAVITY * dt); y += vy * dt
	if y <= g:
		var v := -vy
		y = g; vy = 0.0; grounded = true; dip = clampf(v * 0.035, 0.0, 0.45)
		if v > 2.5: events.append({"k": "land", "v": v})


func ground_y() -> float:
	return world.ground_at(x, z, y if grounded else y - 0.3)


## Space: climb through a broken window you face, stand up from a crouch, otherwise jump.
func jump() -> String:
	if not grounded or not vault.is_empty():
		return ""
	var w := world.window_ahead(pos(), yaw)
	if not w.is_empty() and w.get("broken", false):
		vault = {"t": 0.0, "dir": w.dir, "at": w.at, "y": y, "travelled": 0.0, "g0": ground_y()}
		events.append({"k": "vault"}); return "vault"
	if crouch:
		crouch = false; return "stand"
	vy = JUMP_V; grounded = false; events.append({"k": "jump"}); return "jump"


func _vault(dt: float) -> void:
	var v := vault
	v.t += dt
	var k: float = v.t / VAULT_S
	var dir: Vector2 = v.dir; var at: Vector2 = v.at
	# line up with the opening first, then go straight through it
	var side_v := Vector2(-dir.y, dir.x)
	var side := (at - Vector2(x, z)).dot(side_v)
	var s := clampf(side, -3.0 * dt, 3.0 * dt)
	var go := 0.0 if absf(side) > 0.1 and v.travelled < 0.05 else 1.75 / VAULT_S * dt
	var m := side_v * s + dir * go
	var p := world.move_vault(Vector3(x, y, z), m.x, m.y, _r * 0.75)
	x = p.x; z = p.y; v.travelled += go
	var g := ground_y()
	var sill := PlayerData.const_f("SILL_H", 0.9)
	if v.travelled < 0.8 or g > v.y - 0.7:
		y = maxf(g, v.y + sin(minf(1.0, k) * PI) * sill * 0.85)
	else:
		y = maxf(g, minf(y, v.y + 0.2))
	if v.travelled > 1.55 or k > 1.7:
		vault = {}; vx = 0.0; vz = 0.0; vy = 0.0; grounded = y - g < 0.5
		if grounded: step_y += y - g; y = g


func recoil(amount: float) -> void:
	kick_v += amount * 14.0


## Smoothing and camera. Returns {pos, yaw, pitch, dir, fov, first_person, view, eye, body}.
## fov: the player's setting; zoom: how much aiming narrows it (rifle 34, else 20 on the web client).
func camera(dt: float, opts := {}) -> Dictionary:
	dt = minf(dt, 0.1); clock += dt
	var fov: float = opts.get("fov", 70.0); var zoom: float = opts.get("zoom", 18.0); var can_aim: bool = opts.get("can_aim", true)
	var k9 := exp(-dt * 9.0)
	off *= k9
	step_y *= exp(-dt * 14.0); dip *= exp(-dt * 7.0); shake *= exp(-dt * 4.0)
	eye += ((EYE_CROUCH if crouch else EYE) - eye) * PlayerMath.damp(10.0, dt)
	aim_t += ((1.0 if aim and can_aim else 0.0) - aim_t) * PlayerMath.damp(12.0, dt)
	sh += (shoulder - sh) * PlayerMath.damp(9.0, dt)
	kick_v -= (kick * 150.0 + kick_v * 18.0) * dt; kick += kick_v * dt
	var t := aim_t
	var px := x + off.x; var pz := z + off.z; var py := y + off.y + step_y
	var wob := func(fr: float) -> float: return sin(clock * fr) * shake
	var cp := clampf(pitch + kick + wob.call(47.0) * 0.02, -1.4, 1.4)
	var cy: float = yaw + wob.call(39.0) * 0.02
	var eye_y := py + eye - dip
	var rt := PlayerMath.right_of(cy); var dir := PlayerMath.look_dir(cy, cp)
	bob_a += ((clampf(speed / 5.5, 0.0, 1.0) if grounded and vault.is_empty() else 0.0) - bob_a) * PlayerMath.damp(8.0, dt)
	var body := Vector3(px, py, pz); var eye_p := Vector3(px, eye_y, pz)
	var out := {"yaw": cy, "pitch": cp, "dir": dir, "fov": fov - zoom * t, "eye": eye_p, "body": body}
	if view == "first":
		# in the head: a little ahead of the neck so the shoulders stay out of the picture, and never into a wall
		var f := PlayerMath.forward(cy)
		var fr := maxf(0.0, world.camera_ray(eye_p, eye_p + Vector3(f.x, 0, f.y) * 0.3) * 0.3 - 0.2)
		var ba := bob_a * (1.0 - 0.8 * t)
		var by := sin(bob_ph * 2.0) * 0.028 * ba; var bx := sin(bob_ph) * 0.018 * ba
		cam_dist = 0.3
		out.pos = Vector3(px + f.x * fr + rt.x * bx, eye_y + by, pz + f.y * fr + rt.y * bx)
		out.first_person = true; out.view = "first"
		return out
	# shoulder first, then back along the view. Both legs stop short of walls.
	var leg := func(a: Vector3, d: Vector3, length: float, pad: float) -> float:
		var L := length + pad
		return maxf(0.0, world.camera_ray(a, a + d * L) * L - pad)
	var side := sh * (0.48 - 0.06 * t)
	var sg := signf(side) if side != 0.0 else 1.0
	var sl: float = leg.call(eye_p, Vector3(rt.x * sg, 0, rt.y * sg), absf(side), 0.16) * sg
	var anchor := Vector3(px + rt.x * sl, eye_y + 0.12, pz + rt.y * sl)
	var want := 2.7 - 1.45 * t + load
	var free: float = leg.call(anchor, -dir, want, 0.22)
	cam_dist = free if free < cam_dist else cam_dist + (free - cam_dist) * PlayerMath.damp(5.0, dt)
	out.pos = anchor - dir * cam_dist
	out.first_person = cam_dist < 0.65; out.view = "third"
	return out
