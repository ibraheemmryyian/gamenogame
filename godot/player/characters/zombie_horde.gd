class_name ZombieHorde
extends Node3D
## Every zombie the server sends, drawn the way the web client draws them (client/src/render/horde.js): positions
## played 0.12 s behind the newest snapshot and blended between snapshots, a clip chosen from the zombie's state, type and
## ground speed (idle, three shambles, jog, sprint, crawl, two attacks, stagger, fall, get up, climb, two deaths), clips
## advanced in step with the speed so feet don't skate, and a short crossfade between clips. Corpses stay where they fell.
##
## Cheap in crowds: all zombies of one look and one level of detail are a single MultiMesh draw, skinned on the GPU from
## the shared clip texture (skin.gdshader), so a horde of hundreds costs a handful of draw calls. Levels of detail by
## distance (about 14k, 3k, 900 and 260 triangles), shadows only from the near ones, off-screen ones skipped.
##
## The far horde: beyond the 260 m zombie radius the server sends the outdoor horde as 8 m cells once a second (the
## SWARM frame, BIN 3: bodies, awake, mean velocity). Each cell is drawn as a crowd of that many bodies (up to a budget)
## scattered in the cell, at the lowest detail, drifting with the cell's flow and animated in the shader, so the whole
## crowd costs one buffer upload per look a few times a second. Nearer than that, zombies arrive one by one in ZOMBIES.
## A zombie whose flags carry 8 lunges (z_lunge, half a second) and the `lunged` signal tells audio to snarl.

signal lunged(id: int, at: Vector3)

const DELAY := 0.12
const SN := 4
const LOD_DIST := [0.0, 14.0, 40.0, 95.0]
const MAX_D := 330.0
const SHADOW_D := 45.0
const ZS := Protocol.ZS
const ZT := Protocol.ZT
const LUNGE := 8
const MASS_BUDGET := 6000
const MASS_REFRESH := 0.4
const FALLBACK := {"z_lunge": "z_attack1", "z_idle2": "z_idle", "z_walk1": "z_idle", "z_walk2": "z_walk1", "z_limp": "z_walk1", "z_jog": "z_walk1", "z_run": "z_jog",
	"z_crawl": "z_walk1", "z_attack1": "z_idle", "z_attack2": "z_attack1", "z_fall": "z_idle", "z_getup": "z_idle", "z_stagger": "z_idle",
	"z_climb": "z_idle", "z_die1": "z_idle", "z_die2": "z_die1"}

var H: Humans
var ok := false
var live := {}        # id -> zombie
var corpses := {}     # id -> zombie
var max_corpses := 60
var lod_scale := 1.0
var shown := 0
var _clock_off := 0.0
var _have_clock := false
var _gen := 0
var _vars: Array[Dictionary] = []   # {vi, scale, batches: [MultiMeshInstance3D x lods], shadow: MultiMeshInstance3D, buf: [PackedFloat32Array], n: [int]}
var _clip := {}
var _mass := PackedVector3Array()
var _mass_yaw := PackedFloat32Array()
var _cells: Array = []   # [x, z, bodies, awake, vx, vz] from the newest SWARM frame
var _cells_t := 0.0
var _mass_t := 0.0
var _mass_batches: Array[MultiMeshInstance3D] = []
var _world: Node
var _demo := []
var _demo_t := -1.0
var _demo_far := false


func _ready() -> void:
	H = Humans.shared()
	if H == null:
		push_error("ZombieHorde: no people library, zombies are invisible")
		return
	for n in FALLBACK.keys() + ["z_idle"]:
		var c: Dictionary = H.clips.get(n, {})
		var alt: String = FALLBACK.get(n, "")
		while c.is_empty() and alt != "":
			c = H.clips.get(alt, {}); alt = FALLBACK.get(alt, "")
		_clip[n] = c if not c.is_empty() else H.clips.values()[0]
	for vi in H.of_kind("zombie"):
		var lods: Array = H.meshes(vi)
		var mat: ShaderMaterial = H.material(vi).duplicate()
		mat.set_shader_parameter("bones", H.bone_tex); mat.set_shader_parameter("crowd", true)
		var V := {"vi": vi, "scale": float(H.variants[vi].scale), "batches": [], "buf": [], "n": []}
		for l in lods.size():
			V.batches.append(_batch(lods[l], mat, false)); V.buf.append(PackedFloat32Array()); V.n.append(0)
		V.shadow = _batch(lods[mini(2, lods.size() - 1)], mat, true); V.sbuf = PackedFloat32Array(); V.sn = 0
		_mass_batches.append(_batch(lods[lods.size() - 1], mat, false))
		_vars.append(V)
	ok = not _vars.is_empty()
	var net := get_node_or_null("/root/Net")
	if net:
		net.zombies.connect(apply)
		net.message.connect(func(t: String, m: Dictionary): if t == "zdead": dead(m))
		# the far horde, once Net hands SWARM frames on (raw bytes or decoded by decode_swarm)
		if net.has_signal("swarm"): net.swarm.connect(apply_swarm)
	_world = get_node_or_null("/root/World")


func _batch(mesh: Mesh, mat: Material, shadow: bool) -> MultiMeshInstance3D:
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D; mm.use_colors = true; mm.use_custom_data = true
	mm.mesh = mesh; mm.instance_count = 0
	mm.custom_aabb = AABB(Vector3(-2000, -200, -2000), Vector3(4000, 600, 4000))
	var mi := MultiMeshInstance3D.new(); mi.multimesh = mm; mi.material_override = mat
	mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_SHADOWS_ONLY if shadow else GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(mi)
	return mi


func _new(id: int) -> Dictionary:
	var h := hash(id * 7919 + 4242) & 0x7fffffff
	return {"id": id, "h": h, "v": h % maxi(1, _vars.size()), "seed": float((h >> 8) & 1023) / 1023.0, "sc": 0.95 + float((h >> 18) & 63) / 63.0 * 0.11,
		"t": PackedFloat64Array([0, 0, 0, 0]), "p": PackedVector4Array([Vector4(), Vector4(), Vector4(), Vector4()]), "n": 0,
		"st": 0, "nst": -1, "nst_t": 0.0, "ty": 0, "sp": 0.0, "x": 0.0, "y": 0.0, "z": 0.0, "yaw": 0.0, "vsp": -1.0,
		"c": {}, "cn": "", "f": float(h & 255), "r0": 0.0, "r1": 0.0, "rt": 0.0, "rp": 0.0, "bl": 0.0, "pst": -1, "an": 0, "gen": 0, "dead": false}


## a ZOMBIES snapshot from Net (Protocol.decode_zombies)
func apply(s: Dictionary) -> void:
	if not ok: return
	_gen += 1
	var now := Time.get_ticks_msec() / 1000.0
	var time: float = s.time
	var off := time - now
	if not _have_clock or absf(off - _clock_off) > 2.0: _clock_off = off
	else: _clock_off += (0.25 if off > _clock_off else 0.02) * (off - _clock_off)
	_have_clock = true
	var ids: PackedInt32Array = s.id
	for i in int(s.count):
		var id := ids[i]; var st: int = s.state[i]
		var o: Dictionary = live.get(id, {})
		if o.is_empty():
			if st == ZS.DEAD and corpses.has(id): continue
			o = _new(id); live[id] = o
		if o.dead: continue
		var p: Vector3 = s.pos[i]
		if o.n > 0 and Vector2(p.x - o.lx, p.z - o.lz).length() > 12.0: o.n = 0
		var k: int = o.n % SN if o.n > 0 else 0
		o.t[k] = time; o.p[k] = Vector4(p.x, p.y, p.z, s.yaw[i]); o.n = o.n + 1
		o.lx = p.x; o.lz = p.z; o.gen = _gen; o.sp = s.speed[i]; o.ty = s.type[i]; o.nst = st; o.nst_t = time; o.fl = s.flags[i]
		if o.n == 1:
			o.x = p.x; o.y = p.y; o.z = p.z; o.yaw = s.yaw[i]; o.st = st
	if s.full:
		for id in live.keys():
			if live[id].gen != _gen: live.erase(id)


## the server's "zdead" message: the zombie falls (or already lies) there
func dead(m: Dictionary) -> void:
	var id := int(m.get("id", -1))
	if corpses.has(id): return
	var o: Dictionary = live.get(id, {})
	var at := Vector3(float(m.get("x", 0)), float(m.get("y", 0)), float(m.get("z", 0)))
	if o.is_empty():
		o = _new(id); o.x = at.x; o.y = at.y; o.z = at.z; o.yaw = float(m.get("yaw", 0.0)); o.settled = true
	else:
		o.tgt = at
	o.dead = true; o.st = ZS.DEAD; live.erase(id); corpses[id] = o
	_set_clip(o, "z_die1" if o.h & 512 else "z_die2", true)
	if o.get("settled", false): o.f = float(o.c.frames) - 1.0; o.bl = 0.0


## distant hordes as explicit points (one per body), for callers that have their own crowd data
func set_mass(points: PackedVector3Array, yaws := PackedFloat32Array()) -> void:
	_mass = points; _mass_yaw = yaws; _mass_t = 0.0


## a SWARM frame (shared/protocol.js encodeSwarm): u8 kind | u8 cell size | u16 count | f64 time, then per cell
## u8 gx | u8 gz | u8 bodies | u8 awake | i8 vx*16 | i8 vz*16. Cell centre = (g + 0.5) * size - half.
static func decode_swarm(buf: PackedByteArray, half := 768.0) -> Dictionary:
	var size := float(buf[1]); var n := buf.decode_u16(2); var cells := []
	for i in n:
		var o := 12 + i * 6
		cells.append([(buf[o] + 0.5) * size - half, (buf[o + 1] + 0.5) * size - half, buf[o + 2], buf[o + 3], buf.decode_s8(o + 4) / 16.0, buf.decode_s8(o + 5) / 16.0])
	return {"time": buf.decode_double(4), "size": size, "cells": cells}


## the far horde: a SWARM frame, raw or already decoded. Complete every time: a cell that is absent is empty.
func apply_swarm(frame) -> void:
	var f: Dictionary = decode_swarm(frame, float(_world.get("HALF")) if _world else 768.0) if frame is PackedByteArray else frame
	_cells = f.get("cells", []); _cells_t = Time.get_ticks_msec() / 1000.0; _mass_t = 0.0


## crowds for the far cells: bodies scattered in each cell by a fixed hash, drifting with the flow and wrapping inside the
## cell, walking (awake, moving) or standing; the shader advances the clip from TIME so this runs a few times a second
func _draw_mass(cam: Camera3D) -> void:
	var cp := cam.global_position
	var per: Array[PackedFloat32Array] = []; var cnt: Array[int] = []
	for V in _vars: per.append(PackedFloat32Array()); cnt.append(0)
	var total := 0
	for c in _cells: total += int(c[2])
	var keep := minf(1.0, float(MASS_BUDGET) / maxf(1.0, total))
	var age := Time.get_ticks_msec() / 1000.0 - _cells_t
	var walk: Dictionary = _clip["z_walk1"]; var idle: Dictionary = _clip["z_idle"]
	for c in _cells:
		var cx: float = c[0]; var cz: float = c[1]; var vx: float = c[4]; var vz: float = c[5]
		var d := Vector2(cx - cp.x, cz - cp.z).length()
		if d > 1400.0: continue
		var n := int(round(float(c[2]) * keep * clampf((d - 255.0) / 25.0, 0.0, 1.0)))   # fades in past the individuals' radius
		if n <= 0: continue
		var moving := Vector2(vx, vz).length() > 0.15
		var yaw := atan2(vx, vz) if moving else 0.0
		for k in n:
			var h := hash(Vector3i(int(cx), int(cz), k))
			var jx := float(h & 1023) / 1023.0 - 0.5; var jz := float((h >> 10) & 1023) / 1023.0 - 0.5
			var x := cx + fposmod(jx * 8.0 + vx * age + 4.0, 8.0) - 4.0; var z := cz + fposmod(jz * 8.0 + vz * age + 4.0, 8.0) - 4.0
			var at := Vector3(x, _world.call("height_at", x, z) if _world else 0.0, z)
			if not cam.is_position_in_frustum(at + Vector3(0, 0.9, 0)): continue
			var vi := (h >> 20) % _vars.size(); var V: Dictionary = _vars[vi]
			var clip := walk if moving else idle
			var rate := 30.0 * (Vector2(vx, vz).length() / maxf(0.1, float(walk.speed)) if moving else 1.0)
			# shader-driven loop: (first row, frames, phase, -rate)
			var o := {"bl": 0.0, "seed": float((h >> 8) & 1023) / 1023.0, "r0": float(clip.row), "r1": float(clip.frames), "rt": float(h % 997), "rp": -maxf(rate, 0.01)}
			per[vi] = _put(per[vi], cnt[vi], at, yaw + (float((h >> 4) & 255) / 255.0 - 0.5) * 0.6, V.scale * (0.95 + float((h >> 14) & 63) / 600.0), o); cnt[vi] += 1
	# explicit points from set_mass()
	for i in _mass.size():
		var at := _mass[i]
		if not cam.is_position_in_frustum(at + Vector3(0, 0.9, 0)): continue
		var vi := i % _vars.size()
		var o := {"bl": 0.0, "seed": fmod(i * 0.618, 1.0), "r0": float(walk.row), "r1": float(walk.frames), "rt": float(i * 7 % 97), "rp": -21.0}
		per[vi] = _put(per[vi], cnt[vi], at, _mass_yaw[i] if i < _mass_yaw.size() else float(i), _vars[vi].scale, o); cnt[vi] += 1
	for vi in _vars.size(): _flush(_mass_batches[vi], per[vi], cnt[vi])


func _set_clip(o: Dictionary, name_: String, restart: bool) -> void:
	var c: Dictionary = _clip.get(name_, {})
	if c.is_empty() or (o.cn == name_ and not restart): return
	o.rp = o.r0 if o.rt < 0.5 else o.r1; o.bl = 1.0 if not (o.c as Dictionary).is_empty() else 0.0
	var was: String = o.cn
	o.c = c; o.cn = name_
	if restart or not c.loop: o.f = 0.0
	elif was != "": o.f = fmod(o.f / 60.0, 1.0) * float(c.frames)
	else: o.f = float((o.h >> 4) % int(c.frames))


func _choose(o: Dictionary) -> void:
	var h: int = o.h; var s: float = o.vsp; var st: int = o.st
	if st != o.pst:
		var ps: int = o.pst; o.pst = st
		var one: String = {ZS.FALL: "z_fall", ZS.GETUP: "z_getup", ZS.STAGGER: "z_stagger"}.get(st, "")
		if one != "": _set_clip(o, one, ps != -1); return
		if st == ZS.CLIMB: _set_clip(o, "z_climb", false); return
	if st == ZS.FALL or st == ZS.GETUP or st == ZS.STAGGER or st == ZS.CLIMB: return
	var cur: String = o.cn
	# the lunge: once per rising flag, played to the end
	if int(o.get("fl", 0)) & LUNGE and o.ty != ZT.CRAWLER:
		if not o.get("lunging", false):
			o.lunging = true; _set_clip(o, "z_lunge", true); lunged.emit(o.id, Vector3(o.x, o.y, o.z))
		return
	o.lunging = false
	if cur == "z_lunge" and o.f < float(o.c.frames) - 1.0: return
	if st == ZS.ATTACK and o.ty != ZT.CRAWLER:
		var done: bool = cur.begins_with("z_attack") and not o.c.loop and o.f >= float(o.c.frames) - 1.0
		if not cur.begins_with("z_attack") or done:
			o.an += 1; _set_clip(o, "z_attack1" if ((h >> 6) + o.an) & 1 else "z_attack2", true)
		return
	if o.ty == ZT.CRAWLER: _set_clip(o, "z_crawl", false); return
	var moving := s > (0.28 if cur == "z_idle" or cur == "z_idle2" else 0.14)
	if not moving: _set_clip(o, "z_idle" if h & 32 else "z_idle2", false); return
	if s > (4.1 if cur == "z_run" else 4.6): _set_clip(o, "z_run", false); return
	if s > (1.6 if cur == "z_jog" or cur == "z_run" else 1.8): _set_clip(o, "z_jog", false); return
	# slow gaits only at speeds their stride can cover, otherwise the feet skate or flicker
	var w := (h >> 6) % 3
	if w == 2 and s > (1.1 if cur == "z_limp" else 1.0): w = 1
	if w == 1 and s > (1.4 if cur == "z_walk2" else 1.28): w = 0
	_set_clip(o, ["z_walk1", "z_walk2", "z_limp"][w], false)


func _advance(o: Dictionary, dt: float) -> void:
	var c: Dictionary = o.c
	if c.is_empty(): return
	var rate := float(c.fps)
	if float(c.speed) > 0.05 and c.loop:
		rate = minf(float(c.fps) * o.vsp / (float(c.speed) * o.sc * _vars[o.v].scale), float(c.fps) * 3.2)
		if o.cn == "z_crawl" and o.vsp < 0.05: rate = 0.0
	o.f += rate * dt
	var frames := int(c.frames); var row := int(c.row)
	if c.loop:
		o.f = fposmod(o.f, frames); var a := int(floor(o.f))
		o.r0 = row + a; o.r1 = row + (a + 1) % frames; o.rt = o.f - a
	else:
		var f := minf(o.f, frames - 1); var a := int(floor(f))
		o.r0 = row + a; o.r1 = row + mini(frames - 1, a + 1); o.rt = f - a
	if o.bl > 0.0: o.bl = maxf(0.0, o.bl - dt / 0.22)


func _process(dt: float) -> void:
	if not ok: return
	_tick_demo(dt)
	var cam := get_viewport().get_camera_3d()
	if cam == null: return
	var cp := cam.global_position
	var T := Time.get_ticks_msec() / 1000.0 + _clock_off - DELAY
	var list := []
	for o in live.values():
		var n := mini(o.n, SN); var a := -1; var b := -1
		for k in n:
			var i: int = (o.n - 1 - k) % SN
			if o.t[i] <= T: a = i; break
			b = i
		var px: float = o.x; var pz: float = o.z
		if a < 0: a = b
		if a < 0: continue
		var P: PackedVector4Array = o.p
		if b < 0:
			b = a
			if n > 1:
				var pi: int = (o.n - 2) % SN
				var e := minf(0.1, T - o.t[a]); var kk := e / maxf(0.05, o.t[a] - o.t[pi])
				o.x = P[a].x + (P[a].x - P[pi].x) * kk; o.y = P[a].y; o.z = P[a].z + (P[a].z - P[pi].z) * kk
			o.yaw = lerp_angle(o.yaw, P[a].w, minf(1.0, dt * 10.0))
		else:
			var kk := 0.0 if a == b else clampf((T - o.t[a]) / (o.t[b] - o.t[a]), 0.0, 1.0)
			o.x = lerpf(P[a].x, P[b].x, kk); o.y = lerpf(P[a].y, P[b].y, kk); o.z = lerpf(P[a].z, P[b].z, kk)
			o.yaw = lerp_angle(o.yaw, lerp_angle(P[a].w, P[b].w, kk), minf(1.0, dt * 12.0))
		if o.nst >= 0 and T >= o.nst_t - 0.1: o.st = o.nst
		if o.st == ZS.DEAD:
			dead({"id": o.id, "x": o.x, "y": o.y, "z": o.z, "yaw": o.yaw}); continue
		var v := Vector2(o.x - px, o.z - pz).length() / dt if dt > 0.0 else 0.0
		o.vsp = o.sp if o.vsp < 0.0 else o.vsp + (minf(v, 9.0) - o.vsp) * minf(1.0, dt * 9.0)
		_choose(o); _advance(o, dt); list.append(o)
	for o in corpses.values():
		if o.f < float(o.c.frames) - 1.0 or o.bl > 0.0: _advance(o, dt)
		elif o.r1 == 0.0: _advance(o, 0.0)
		if o.has("tgt"):
			var kk := minf(1.0, dt * 4.0); var tg: Vector3 = o.tgt
			o.x += (tg.x - o.x) * kk; o.y += (tg.y - o.y) * kk; o.z += (tg.z - o.z) * kk
		list.append(o)
	if corpses.size() > max_corpses:
		var extra := corpses.size() - max_corpses
		for id in corpses.keys():
			if extra <= 0: break
			var c: Dictionary = corpses[id]
			if Vector3(c.x, c.y, c.z).distance_to(cp) > 40.0: corpses.erase(id); extra -= 1
	for o in list: o.d = Vector3(o.x, o.y + 1.0, o.z).distance_to(cp)
	list.sort_custom(func(p, q): return p.d < q.d)
	for V in _vars:
		for l in V.n.size(): V.n[l] = 0
		V.sn = 0
	shown = 0
	for o in list:
		if o.d > MAX_D: break
		var V: Dictionary = _vars[o.v]; var sc: float = o.sc * V.scale
		var at := Vector3(o.x, o.y, o.z)
		if o.d < SHADOW_D: V.sbuf = _put(V.sbuf, V.sn, at, o.yaw, sc, o); V.sn += 1
		if not cam.is_position_in_frustum(at + Vector3(0, 0.9, 0)) and o.d > 2.0: continue
		var l: int = V.n.size() - 1
		while l > 0 and o.d * lod_scale < LOD_DIST[l]: l -= 1
		V.buf[l] = _put(V.buf[l], V.n[l], at, o.yaw, sc, o); V.n[l] += 1; shown += 1
	_mass_t -= dt
	if _mass_t <= 0.0:
		_mass_t = MASS_REFRESH; _draw_mass(cam)
	for V in _vars:
		for l in V.n.size(): _flush(V.batches[l], V.buf[l], V.n[l])
		_flush(V.shadow, V.sbuf, V.sn)


static func _put(buf: PackedFloat32Array, n: int, at: Vector3, yaw: float, sc: float, o: Dictionary) -> PackedFloat32Array:
	var need := (n + 1) * 20
	if buf.size() < need: buf.resize(maxi(need, buf.size() * 2))
	var c := cos(yaw) * sc; var s := sin(yaw) * sc; var i := n * 20
	buf[i] = c; buf[i + 1] = 0.0; buf[i + 2] = s; buf[i + 3] = at.x
	buf[i + 4] = 0.0; buf[i + 5] = sc; buf[i + 6] = 0.0; buf[i + 7] = at.y
	buf[i + 8] = -s; buf[i + 9] = 0.0; buf[i + 10] = c; buf[i + 11] = at.z
	buf[i + 12] = o.bl; buf[i + 13] = 1.0; buf[i + 14] = o.seed; buf[i + 15] = 1.0
	buf[i + 16] = o.r0; buf[i + 17] = o.r1; buf[i + 18] = o.rt; buf[i + 19] = o.rp
	return buf


static func _flush(mi: MultiMeshInstance3D, buf: PackedFloat32Array, n: int) -> void:
	var mm := mi.multimesh
	if mm.instance_count < n:
		mm.instance_count = maxi(maxi(n, mm.instance_count * 2), 32)
	if n > 0:
		var full := buf.slice(0, mm.instance_count * 20) if buf.size() >= mm.instance_count * 20 else buf
		if full.size() < mm.instance_count * 20: full.resize(mm.instance_count * 20)
		mm.buffer = full
	mm.visible_instance_count = n
	mi.visible = n > 0


## a pretend horde for the demo and tests: n zombies shambling, running and attacking around `at`
func demo(n: int, at: Vector3, far := false) -> void:
	_demo = []; _demo_far = far
	for i in n:
		var a := float(i) * 2.399; var r := 1.0 + sqrt(float(i)) * 1.1
		var kind := i % 10
		_demo.append({"id": i + 1, "x": at.x + cos(a) * r, "z": at.z + sin(a) * r, "kind": kind, "phase": float(i)})


func _tick_demo(_dt: float) -> void:
	if _demo.is_empty(): return
	var now := Time.get_ticks_msec() / 1000.0
	if now - _demo_t < 0.1: return
	_demo_t = now
	var n := _demo.size()
	var s := {"time": now, "full": true, "count": n, "id": PackedInt32Array(), "pos": PackedVector3Array(), "yaw": PackedFloat32Array(), "speed": PackedFloat32Array(), "state": PackedByteArray(), "type": PackedByteArray(), "flags": PackedByteArray()}
	for d in _demo:
		var k: int = d.kind; var sp := 0.0; var st := ZS.WANDER; var ty := ZT.WALKER; var yaw := PI
		match k:
			0, 1, 2, 3: sp = 0.7     # shambling towards the camera
			4: sp = 3.6; ty = ZT.RUNNER; st = ZS.CHASE
			5: sp = 0.0; st = ZS.ATTACK
			6: sp = 0.0; st = ZS.STAGGER if fmod(now + d.phase, 3.0) < 0.9 else ZS.ALERT
			7: sp = 0.5; ty = ZT.CRAWLER
			8: sp = 2.2; st = ZS.CHASE
			_: sp = 0.3; st = ZS.CHASE
		d.z += -sp * 0.1 if k != 4 else -sp * 0.1
		if d.z < -6.0: d.z += 30.0
		var fl := LUNGE if k == 9 and fmod(now + d.phase, 2.5) < 0.55 else 0
		s.id.append(d.id); s.pos.append(Vector3(d.x, 0, d.z)); s.yaw.append(yaw); s.speed.append(sp); s.state.append(st); s.type.append(ty); s.flags.append(fl)
	apply(s)
	if _cells.is_empty() and _demo_far:
		var cells := []
		for gx in range(-90, 91, 1):
			for gz in range(30, 120, 1):
				var cx := gx * 8.0 + 4.0; var cz := gz * 8.0 + 4.0
				var r := Vector2(cx, cz).length()
				var river := absf(cx - 60.0 * sin(cz / 90.0)) < 26.0
				if r > 270.0 and river: cells.append([cx, cz, 18, 12, -0.15, -1.0])
				elif r > 270.0 and (hash(Vector2i(gx, gz)) % 23) == 0: cells.append([cx, cz, 6, 0, 0.0, 0.0])
		apply_swarm({"time": now, "size": 8.0, "cells": cells})
