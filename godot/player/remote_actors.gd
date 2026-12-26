class_name RemoteActors
extends Node3D
## Everyone else: other players and NPCs from the server's actor snapshots, drawn with CharacterRig and moved the
## way the web client moves them (client/src/render/actors.js): positions are played 0.12 s behind the newest
## snapshot and blended between the two around that moment, legs turn towards where each person travels, they
## walk backwards when they back off, guns kick on their shots, blows play again on each swing, and blood makes
## whoever stands there flinch.
##
## The network module decodes the binary ACTORS frame (shared/protocol.js decodeActors) and calls apply();
## it forwards the "shot", "swing" and "blood" messages to on_message().

const DELAY := 0.12
var local_id := -1
var people := {}   # id -> {rig, snaps: Array, x, y, z, yaw, pitch, anim, flags, held, speed, back, move_yaw}
var _clock_off := 0.0
var _have_clock := false


## list: [{id, x, y, z, yaw, pitch, anim, flags, held (index), hp, speed}], time: the snapshot's server time
func apply(list: Array, time: float) -> void:
	var now := Time.get_ticks_msec() / 1000.0
	var off := time - now
	_clock_off = off if not _have_clock else lerpf(_clock_off, off, 0.1)
	_have_clock = true
	var seen := {}
	for a in list:
		var id := int(a.id)
		if id == local_id: continue
		seen[id] = true
		var o: Dictionary = people.get(id, {})
		if o.is_empty():
			var rig := CharacterRig.new(id); rig.name = "Actor%d" % id; add_child(rig)
			o = {"rig": rig, "snaps": [], "speed": 0.0, "back": false, "move_yaw": 0.0, "x": float(a.x), "y": float(a.y), "z": float(a.z)}
			people[id] = o
		var s: Dictionary = a.duplicate(); s.t = time
		o.snaps.append(s)
		if o.snaps.size() > 6: o.snaps.pop_front()
	for id in people.keys():
		if not seen.has(id):
			people[id].rig.queue_free(); people.erase(id)


func on_message(type: String, m: Dictionary) -> void:
	match type:
		"shot":
			var o: Dictionary = people.get(int(m.get("id", -1)), {})
			if not o.is_empty(): o.rig.kick()
		"swing":
			var o: Dictionary = people.get(int(m.get("id", -1)), {})
			if not o.is_empty(): o.rig.swing_again()
		"blood":
			var best: CharacterRig = null; var bd := 1.1
			for o in people.values():
				var d := Vector2(float(o.x) - float(m.x), float(o.z) - float(m.z)).length()
				if d < bd and float(m.y) > float(o.y) - 0.2 and float(m.y) < float(o.y) + 2.2:
					bd = d; best = o.rig
			if best: best.flinch(Vector2(float(m.get("dx", 0.0)), float(m.get("dz", 0.0))), bool(m.get("head", false)))


## the capsules shots can land on, for PlayerController.bodies_provider
func bodies() -> Array:
	var out := []
	for id in people:
		var o: Dictionary = people[id]
		if int(o.get("anim", 0)) != PlayerMath.ANIM.DEAD:
			out.append({"id": id, "x": o.x, "y": o.y, "z": o.z, "h": 1.85, "r": 0.42})
	return out


func _process(dt: float) -> void:
	var T := Time.get_ticks_msec() / 1000.0 + _clock_off - DELAY
	for o in people.values():
		var s: Array = o.snaps
		if s.is_empty(): continue
		var a: Dictionary = s[0]; var b: Dictionary = s[s.size() - 1]
		for i in s.size():
			if float(s[i].t) <= T:
				a = s[i]; b = s[mini(s.size() - 1, i + 1)]
		var k := clampf((T - float(a.t)) / (float(b.t) - float(a.t)), 0.0, 1.0) if float(b.t) > float(a.t) else 1.0
		o.x = lerpf(a.x, b.x, k); o.y = lerpf(a.y, b.y, k); o.z = lerpf(a.z, b.z, k)
		o.yaw = lerp_angle(float(a.yaw), float(b.yaw), k); o.pitch = lerpf(float(a.get("pitch", 0.0)), float(b.get("pitch", 0.0)), k)
		o.anim = int(a.anim); o.flags = int(a.get("flags", 0)); o.held = int(a.get("held", 0))
		o.speed = lerpf(float(o.speed), float(a.get("speed", 0.0)), minf(1.0, dt * 10.0))
		if b != a:
			var dx := float(b.x) - float(a.x); var dz := float(b.z) - float(a.z)
			if Vector2(dx, dz).length() > 0.02: o.move_yaw = atan2(dx, dz)
		var rig: CharacterRig = o.rig
		rig.position = Vector3(o.x, o.y, o.z)
		var flags := int(o.flags)
		rig.update_pose(dt, {"speed": o.speed, "yaw": o.yaw, "move_yaw": o.move_yaw, "pitch": o.pitch, "anim": o.anim,
			"held": PlayerData.item_from_index(int(o.held)), "crouch": (flags & PlayerMath.AF.CROUCH) != 0,
			"aim": (flags & PlayerMath.AF.AIMING) != 0})
