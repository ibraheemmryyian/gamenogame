class_name OfflineServer
extends RefCounted
## A pretend server for trying the player without the Node server: it logs what the player sends and answers
## shots and blows at practice dummies with the real server's hit rules (server/game/combat.js firstActor and
## melee): a body is a 0.32 m circle from the feet to 1.78 m (1.25 crouched), the top 0.27 m near the middle is
## the head, blows reach the weapon's reach + 0.35 m inside its arc. Nothing here is used in a real game.

signal message(type: String, msg: Dictionary)

const R := 0.32
var sent: Array[Dictionary] = []
var dummies: Array = []      # [{id, x, y, z, crouch, hp}]
var held := ""               # what the player holds, for melee reach and arc
var _pc: PlayerController


func attach(pc: PlayerController) -> void:
	_pc = pc
	if not message.is_connected(pc.on_message): message.connect(pc.on_message)


## the capsules the player aims at
func bodies() -> Array:
	var out := []
	for d in dummies:
		if float(d.get("hp", 100.0)) > 0.0:
			out.append({"id": d.id, "x": d.x, "y": d.y, "z": d.z, "h": 1.85, "r": 0.42})
	return out


func send(type: String, body := {}) -> bool:
	var m := body.duplicate(); m.t = type
	sent.append(m)
	if sent.size() > 400: sent = sent.slice(-200)
	match type:
		"fire": _fire(body)
		"melee": _melee(body)
		"equip":
			if _pc: held = _pc.hands.item
	return true


func _fire(m: Dictionary) -> void:
	var o := Vector3(m.o[0], m.o[1], m.o[2]); var d := Vector3(m.d[0], m.d[1], m.d[2]).normalized()
	var best := {}
	var hor := d.x * d.x + d.z * d.z
	for a in dummies:
		if float(a.get("hp", 100.0)) <= 0.0: continue
		var rx: float = a.x - o.x; var rz: float = a.z - o.z
		var t := (rx * d.x + rz * d.z) / hor if hor > 1e-6 else 0.0
		if t < 0.0 or t > 320.0: continue
		var ex := rx - d.x * t; var ez := rz - d.z * t; var off := ex * ex + ez * ez
		if off > R * R * 1.2: continue
		var y: float = o.y + d.y * t - a.y; var top := 1.25 if a.get("crouch", false) else 1.78
		if y < 0.0 or y > top: continue
		if not best.is_empty() and best.dist <= t: continue
		best = {"a": a, "dist": t, "head": y > top - 0.27 and off < 0.03}
	if best.is_empty(): return
	_hit(best.a, best.head, false, o + d * best.dist, Vector2(d.x, d.z).normalized())


func _melee(m: Dictionary) -> void:
	if _pc: held = _pc.hands.item
	var W := PlayerData.item(held)
	if str(W.get("kind", "")) != "melee": W = {"reach": 1.4, "arc": 0.8}
	var reach := float(W.reach) + 0.35; var cone := float(W.arc) / 2.0 + 0.15
	var me := _pc.motor.pos() if _pc else Vector3.ZERO
	var yaw := float(m.yaw)
	var list := []
	for a in dummies:
		if float(a.get("hp", 100.0)) <= 0.0: continue
		var x: float = a.x - me.x; var z: float = a.z - me.z; var d := Vector2(x, z).length()
		if d < reach and absf(PlayerMath.wrap_angle(atan2(x, z) - yaw)) < cone:
			list.append({"a": a, "d": d})
	if list.is_empty(): return
	list.sort_custom(func(p, q): return p.d < q.d)
	var a: Dictionary = list[0].a
	_hit(a, false, true, Vector3(a.x, a.y + 1.2, a.z), Vector2(sin(yaw), cos(yaw)))


func _hit(a: Dictionary, head: bool, melee: bool, at: Vector3, dir: Vector2) -> void:
	a.hp = float(a.get("hp", 100.0)) - (90.0 if head else 34.0)
	var kill := float(a.hp) <= 0.0
	message.emit("hitmark", {"t": "hitmark", "head": head, "kill": kill, "melee": melee})
	message.emit("blood", {"t": "blood", "x": at.x, "y": at.y, "z": at.z, "dx": dir.x, "dz": dir.y, "head": head, "id": a.id})
