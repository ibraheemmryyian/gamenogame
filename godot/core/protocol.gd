class_name Protocol
extends RefCounted
## Mirror of shared/protocol.js and the enums in shared/constants.js. Byte layouts must match exactly.
## Only the lead edits core/. Message list: docs/plans/2026-12-25-contracts.md

const BIN_ZOMBIES := 1
const BIN_ACTORS := 2
const BIN_SWARM := 3   # reserved for far-horde cells; not in shared/protocol.js yet
const Q := 16.0
const ZREC := 12
const AREC := 20
const ANIM := {IDLE = 0, MOVE = 1, SNEAK = 2, AIM = 3, FIRE = 4, MELEE = 5, RELOAD = 6, USE = 7, DOWN = 8, DEAD = 9, SIT = 10, WORK = 11}
const AF := {NPC = 1, HOSTILE = 2, CROUCH = 4, LIGHT = 8, AIMING = 16}
const ZS := {DORMANT = 0, WANDER = 1, ALERT = 2, CHASE = 3, ATTACK = 4, FALL = 5, GETUP = 6, STAGGER = 7, CLIMB = 8, DEAD = 9}
const ZT := {WALKER = 0, RUNNER = 1, CRAWLER = 2}
const MV := {IDLE = 0, SNEAK = 1, WALK = 2, RUN = 3}
const TICK_HZ := 20
const SNAP_HZ := 10
const INTEREST_R := 260.0

static func dec_yaw(b: int) -> float: return b / 256.0 * TAU

## ZOMBIES frame -> {time, full, count, id: PackedInt32Array, pos: PackedVector3Array, yaw, speed: PackedFloat32Array, state, type, flags: PackedByteArray}
## full = true: the complete set this client may see, forget every id not in it. false: only near ones were updated.
static func decode_zombies(buf: PackedByteArray) -> Dictionary:
	var count := buf.decode_u16(2)
	var id := PackedInt32Array(); var pos := PackedVector3Array(); var yaw := PackedFloat32Array(); var speed := PackedFloat32Array()
	var state := PackedByteArray(); var type := PackedByteArray(); var fl := PackedByteArray()
	id.resize(count); pos.resize(count); yaw.resize(count); speed.resize(count); state.resize(count); type.resize(count); fl.resize(count)
	for i in count:
		var o := 12 + i * ZREC; var s := buf[o + 9]
		id[i] = buf.decode_u16(o)
		pos[i] = Vector3(buf.decode_s16(o + 2) / Q, buf.decode_s16(o + 6) / Q, buf.decode_s16(o + 4) / Q)
		yaw[i] = dec_yaw(buf[o + 8]); state[i] = s & 15; type[i] = s >> 4; speed[i] = buf[o + 10] / 20.0; fl[i] = buf[o + 11]
	return {time = buf.decode_double(4), full = buf[1] == 1, count = count, id = id, pos = pos, yaw = yaw, speed = speed, state = state, type = type, flags = fl}

## ACTORS frame (players and NPCs, never yourself) -> {time, list: [{id, x, y, z, yaw, pitch, anim, flags, held, hp, speed}]}
## held = 1 + index into the item list (shared/items.js key order), 0 = nothing
static func decode_actors(buf: PackedByteArray) -> Dictionary:
	var n := buf.decode_u16(2); var list: Array[Dictionary] = []
	for i in n:
		var o := 12 + i * AREC
		list.append({id = buf.decode_u16(o), x = buf.decode_s16(o + 2) / Q, z = buf.decode_s16(o + 4) / Q, y = buf.decode_s16(o + 6) / Q,
			yaw = dec_yaw(buf[o + 8]), pitch = buf.decode_s8(o + 9) / 80.0, anim = buf[o + 10], flags = buf[o + 11], held = buf[o + 12], hp = buf[o + 13], speed = buf.decode_float(o + 16)})
	return {time = buf.decode_double(4), list = list}
