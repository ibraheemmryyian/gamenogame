extends Node
## Autoload "GameAudio": the sound of the world, ported from client/src/audio/index.js.
## Positional voices with distance, walls and rooms; the horde bed; weather and places; sparse music; your own gun,
## steps and breath. The sounds themselves are the web build's, rendered by tools/export-sounds.mjs.
##
## Hooks for the rest of the game (see godot/audio/README.md):
##   listener(pos, yaw, pitch, indoor)   each frame, from the camera
##   sound(m, me_id)                     a server `sound` message {k, x, y, z, r, by}
##   shot(noise) swing(item_def) step(mv, surface) step_at(speed, pos, surface) impact(pos, dir, kind) shell(item, pos, surface)
##   use(item_id) play(name, opts) own(name, gain, opts) update(dt, env)
## world (optional): an object answering audio_raycast(a, b) -> 0..1, audio_room(pos) -> "" | "room" | "hall",
##   audio_surface(pos) -> "grass" ..., audio_city(pos) -> 0..1. Without it, walls come from the physics world.

const MAX_VOICES := 30
const C_SOUND := 343.0
## server loop sounds: recipe, seconds it lasts after the last message, level
const LOOPS := {"car_alarm": ["loop:car_alarm", 2.7, 0.5], "generator": ["loop:generator", 4.6, 0.55], "sawmill": ["loop:sawmill", 4.6, 0.5], "radio": ["loop:radio", 9.0, 0.35], "noisemaker": ["loop:noisemaker", 2.6, 0.5]}
const GUNS := ["pistol", "rifle", "shotgun", "pistol_suppressed", "rifle_suppressed", "bow"]
## sounds the player hears at once from prediction; the server echo of these is ignored
const PREDICTED := ["sneak", "walk", "run", "land", "melee", "pistol", "rifle", "shotgun", "pistol_suppressed", "rifle_suppressed", "bow"]
const FEET := ["sneak", "walk", "run"]
const LEVEL := {"glass": 0.8, "door": 0.4, "door_bash": 0.8, "chop": 0.75, "tree_fall": 1.0, "hammer": 0.7, "loot": 0.35, "place": 0.5, "tin_alarm": 0.7, "body_fall": 0.55, "melee": 0.35, "moan": 0.75, "scream": 1.0, "land": 0.5, "explosion": 1.4}
const NAME := {"moan": "z_idle", "scream": "z_scream"}
## zombie states and types (shared/constants.js ZS, ZT)
const ZS := {"DORMANT": 0, "WANDER": 1, "ALERT": 2, "CHASE": 3, "ATTACK": 4, "FALL": 5, "GETUP": 6, "STAGGER": 7, "CLIMB": 8, "DEAD": 9}
const ZT := {"WALKER": 0, "RUNNER": 1, "CRAWLER": 2}
## reverb character of the three spaces the web build convolves with
const SPACES := {"room": {"room_size": 0.32, "damping": 0.6, "predelay_msec": 8.0, "spread": 0.8}, "hall": {"room_size": 0.68, "damping": 0.35, "predelay_msec": 20.0, "spread": 1.0}, "valley": {"room_size": 0.95, "damping": 0.8, "predelay_msec": 90.0, "spread": 1.0, "hipass": 0.15}}
## distance and wall tiers each voice routes through: lowpass cutoff, reverb wet outdoors, reverb wet indoors
const TIERS := {"": [0, 0.03, 0.22], "_Far": [6500, 0.22, 0.28], "_Distant": [2600, 0.34, 0.3], "_Muffled": [1500, 0.14, 0.24], "_Blocked": [750, 0.12, 0.2], "_Wet": [0, 0.35, 0.42]}

var bank: SoundBank
var world: Object = null
var stats := {"played": 0, "dropped": 0}
var l := {"pos": Vector3(0, 1.6, 0), "yaw": 0.0, "pitch": 0.0}
var indoor := 0
var room := "room"
var tension := 0.0
var calm := 1.0
var timers := {}
var foot := 0.12
var gear_n := 0
var was_dead := false

var _voices: Array = []        # {p: AudioStreamPlayer3D, w: weight, at: start time or -1}
var _loops: Dictionary = {}    # key -> {p, m, until, gain, next, v}
var _beds: Dictionary = {}     # name -> {p, wide, v, target, tau}
var _last_state: Dictionary = {}
var _voice_t: Dictionary = {}
var _ear: AudioListener3D
var _ring_p: AudioStreamPlayer
var _now := 0.0
var _space := ""


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	_buses()
	bank = SoundBank.new()
	_ear = AudioListener3D.new(); add_child(_ear)
	_ring_p = AudioStreamPlayer.new(); _ring_p.stream = _sine(5900.0); _ring_p.bus = "Master"; _ring_p.volume_db = -80; add_child(_ring_p)
	_set_space("valley")
	var gs := get_node_or_null("/root/GameSettings")
	if gs: gs.apply_all()


# ---- buses
func _buses() -> void:
	if AudioServer.get_bus_index("World") >= 0: return
	var master := 0
	var lim := AudioEffectHardLimiter.new(); lim.ceiling_db = -0.3; lim.pre_gain_db = -1.0
	AudioServer.add_bus_effect(master, lim)
	_bus("World", "Master", [_lowpass(20000)])
	_bus("Duck", "World", [])
	_bus("Sfx", "World", [])
	_bus("Horde", "Duck", [])
	_bus("Ambience", "Duck", [])
	_bus("Ambience_Indoor", "Ambience", [_lowpass(650)])
	_bus("Music", "Duck", [_reverb(0.12)])
	_bus("UI", "Master", [])
	for base in ["Sfx", "Horde"]:
		for t in TIERS:
			if t == "": continue
			var fx: Array = []
			if TIERS[t][0] > 0: fx.append(_lowpass(TIERS[t][0]))
			fx.append(_reverb(TIERS[t][1]))
			_bus(base + t, base, fx)
		AudioServer.add_bus_effect(AudioServer.get_bus_index(base), _reverb(TIERS[""][1]))
	AudioServer.set_bus_volume_db(AudioServer.get_bus_index("Music"), linear_to_db(0.55))


func _bus(name: String, to: String, fx: Array) -> void:
	if AudioServer.get_bus_index(name) >= 0: return
	AudioServer.add_bus(); var i := AudioServer.bus_count - 1
	AudioServer.set_bus_name(i, name); AudioServer.set_bus_send(i, to)
	for e in fx: AudioServer.add_bus_effect(i, e)


static func _lowpass(hz: float) -> AudioEffectLowPassFilter:
	var f := AudioEffectLowPassFilter.new(); f.cutoff_hz = hz; f.resonance = 0.5; return f


static func _reverb(wet: float) -> AudioEffectReverb:
	var r := AudioEffectReverb.new(); r.wet = wet; r.dry = 1.0; return r


## indoors the rooms answer, outdoors the valley does
func _set_space(k: String) -> void:
	if k == _space: return
	_space = k; var p: Dictionary = SPACES[k]; var inn := k != "valley"
	for base in ["Sfx", "Horde"]:
		for t in TIERS:
			var i := AudioServer.get_bus_index(base + t)
			if i < 0: continue
			for e in AudioServer.get_bus_effect_count(i):
				var r = AudioServer.get_bus_effect(i, e)
				if r is AudioEffectReverb:
					r.room_size = p.room_size; r.damping = p.damping; r.predelay_msec = p.predelay_msec; r.spread = p.spread; r.hipass = p.get("hipass", 0.0)
					r.wet = TIERS[t][2] if inn else TIERS[t][1]
	var amb := AudioServer.get_bus_index("Ambience_Indoor")
	if amb >= 0: AudioServer.set_bus_effect_enabled(amb, 0, inn)


# ---- listener
## pos: ears in world metres, yaw/pitch as the game's camera, room: "" outdoors, "room" or "hall" indoors (or null to ask the world hook)
func listener(pos: Vector3, yaw: float, pitch: float, in_room = null) -> void:
	l.pos = pos; l.yaw = yaw; l.pitch = pitch
	var cp := cos(pitch); var fwd := Vector3(sin(yaw) * cp, sin(pitch), cos(yaw) * cp)
	if _ear.is_inside_tree():
		_ear.global_transform = Transform3D(Basis.looking_at(fwd, Vector3.UP), pos)
		if not _ear.is_current(): _ear.make_current()
	var r = in_room
	if r == null and world and world.has_method("audio_room"): r = world.audio_room(pos)
	if r != null:
		indoor = 1 if str(r) != "" else 0
		if indoor: room = "hall" if str(r) == "hall" else "room"
	_set_space(room if indoor else "valley")


# ---- the distance and wall model shared by one-shots and loops
func path(pos: Vector3, r: float) -> Dictionary:
	var d := pos.distance_to(l.pos); var reach := r * 1.35 + 6
	var g := pow(clampf(1.0 - d / reach, 0.0, 1.0), 1.6) * pow(1.0 / (1.0 + d / 60.0), 0.35)
	var tier := "" if d < 60 else ("_Far" if d < 180 else "_Distant")
	var blocked := false
	if d > 1.2 and g > 0.002:
		blocked = _raycast(l.pos, pos + Vector3(0, 0.3, 0)) < 0.985
		if blocked:
			var across := indoor == 0 and _room_at(pos) != "" or indoor == 1 and _room_at(pos) == ""
			g *= 0.5 if across else 0.68; tier = "_Blocked" if across else "_Muffled"
	return {"d": d, "g": g, "tier": tier, "blocked": blocked}


func _raycast(a: Vector3, b: Vector3) -> float:
	if world and world.has_method("audio_raycast"): return float(world.audio_raycast(a, b))
	var vp := get_viewport()
	if vp == null or vp.world_3d == null: return 1.0
	var space := vp.world_3d.direct_space_state
	if space == null: return 1.0
	var q := PhysicsRayQueryParameters3D.create(a, b); q.collide_with_areas = false
	var hit := space.intersect_ray(q)
	return 1.0 if hit.is_empty() else a.distance_to(hit.position) / maxf(0.001, a.distance_to(b))


func _room_at(pos: Vector3) -> String:
	if world and world.has_method("audio_room"): return str(world.audio_room(pos))
	return ""


## one positional sound. opts: r (metres at which it is only just audible), gain, rate, delay, bus ("Sfx", "Horde", "Ambience"), travel, priority
func play(name: String, pos: Vector3, opts := {}) -> AudioStreamPlayer3D:
	var s := bank.pick(name) if bank else null
	if s == null: return null
	var r := float(opts.get("r", 30)); var p := path(pos, r); var g: float = p.g * float(opts.get("gain", 1.0)); var pri := float(opts.get("priority", 0))
	if g < 0.004: return null
	_voices = _voices.filter(func(v): return is_instance_valid(v.p) and not v.p.is_queued_for_deletion())
	if _voices.size() >= MAX_VOICES:
		var low = null
		for v in _voices:
			if low == null or v.w < low.w: low = v
		if low.w >= g + pri: stats.dropped += 1; return null
		low.p.queue_free(); _voices.erase(low)
	var base := str(opts.get("bus", "Sfx")); var bus: String = base + p.tier if AudioServer.get_bus_index(base + p.tier) >= 0 else base
	var pl := AudioStreamPlayer3D.new(); pl.stream = s; pl.bus = bus
	pl.attenuation_model = AudioStreamPlayer3D.ATTENUATION_DISABLED; pl.max_distance = 0; pl.attenuation_filter_cutoff_hz = 20500; pl.doppler_tracking = AudioStreamPlayer3D.DOPPLER_TRACKING_DISABLED
	pl.volume_db = linear_to_db(g); pl.pitch_scale = float(opts.get("rate", 1.0)) * randf_range(0.95, 1.05)
	add_child(pl); pl.global_position = pos
	pl.finished.connect(pl.queue_free)
	var delay: float = float(opts.get("delay", 0)) + (p.d / C_SOUND if opts.get("travel", true) and p.d > 12 else 0.0)
	var v := {"p": pl, "w": g + pri, "at": _now + delay if delay > 0 else -1.0}
	if delay <= 0: pl.play()
	_voices.append(v); stats.played += 1
	return pl


## a sound at the listener: interface, own body. opts: bus, rate, delay, pan (-1..1), wet (true for guns and tails)
func own(name: String, gain := 1.0, opts := {}) -> void:
	var s := bank.pick(name) if bank else null
	if s == null: return
	var pan := float(opts.get("pan", 0)); var rate := float(opts.get("rate", 1.0)) * randf_range(0.96, 1.04)
	var base := str(opts.get("bus", "Sfx")); var bus := base + "_Wet" if opts.get("wet", false) and AudioServer.get_bus_index(base + "_Wet") >= 0 else base
	var delay := float(opts.get("delay", 0))
	if absf(pan) > 0.02 and _ear.is_current():
		var pl := AudioStreamPlayer3D.new(); pl.stream = s; pl.bus = bus; pl.attenuation_model = AudioStreamPlayer3D.ATTENUATION_DISABLED; pl.max_distance = 0
		pl.attenuation_filter_cutoff_hz = 20500; pl.volume_db = linear_to_db(gain); pl.pitch_scale = rate
		add_child(pl); pl.global_position = _ear.global_transform * Vector3(pan, 0, -sqrt(maxf(0.0, 1.0 - pan * pan)))
		pl.finished.connect(pl.queue_free); _start(pl, delay)
	else:
		var p2 := AudioStreamPlayer.new(); p2.stream = s; p2.bus = bus; p2.volume_db = linear_to_db(gain); p2.pitch_scale = rate
		add_child(p2); p2.finished.connect(p2.queue_free); _start(p2, delay)
	stats.played += 1


func _start(p: Node, delay: float) -> void:
	if delay <= 0: p.play()
	else: get_tree().create_timer(delay, true).timeout.connect(_play_if_valid.bind(p))


func _play_if_valid(p: Node) -> void:
	if is_instance_valid(p): p.play()


func _duck(depth: float, release: float) -> void:
	var i := AudioServer.get_bus_index("Duck")
	if i < 0: return
	AudioServer.set_bus_volume_db(i, linear_to_db(depth))
	timers["duck_release"] = release; timers["duck_hold"] = _now + 0.12


## your own weapon: loud, dry, chest-heavy, then the valley or the room answers
func shot(noise: String) -> void:
	var quiet := noise.contains("suppressed") or noise == "bow"; var big := noise != "pistol" and not quiet
	own(noise, 0.5 if quiet else (1.15 if big else 1.0), {"wet": not quiet})
	if quiet: _duck(0.75, 0.2); return
	own("tail_big" if big else "tail_small", 0.22 if indoor else (0.62 if big else 0.45), {"delay": 0.05, "pan": randf() * 0.8 - 0.4, "wet": true})
	_duck(0.22 if big else 0.35, 0.9 if big else 0.5)


## a server `sound` message: {k, x, y, z, r, by}
func sound(m: Dictionary, me_id = null) -> void:
	var k := str(m.get("k", "")); var mine: bool = m.get("by") != null and me_id != null and m.get("by") == me_id
	if mine and k in PREDICTED: return
	if k in FEET: return
	var pos := Vector3(float(m.get("x", 0)), float(m.get("y", 0)), float(m.get("z", 0))); var r := float(m.get("r", 30))
	if LOOPS.has(k):
		var L: Array = LOOPS[k]; loop("%s:%d:%d" % [k, int(round(pos.x)), int(round(pos.z))], L[0], pos, r, L[1], L[2]); return
	var d := Vector2(pos.x - l.pos.x, pos.z - l.pos.z).length()
	if k in GUNS:
		var near := clampf(1.0 - d / 220.0, 0.12, 1.0); var quiet := k.contains("suppressed") or k == "bow"
		play(k, pos, {"r": r, "gain": 1.2 * near, "priority": 1})
		if not quiet:
			play("tail_small" if k == "pistol" else "tail_big", pos, {"r": r * 1.3, "gain": 0.55 + 0.5 * clampf(d / 150.0, 0.0, 1.0), "priority": 1, "delay": 0.04})
			if d < 60: _duck(0.55, 0.4)
		return
	if k == "explosion":
		play("explosion", pos, {"r": r, "gain": 1.5, "priority": 2})
		if d < 90: _duck(0.15, 1.6)
		if d < 14: ring(1.0 - d / 14.0)
		return
	var name: String = NAME.get(k, k)
	if not bank.has(name): push_warning("[audio] no sound for %s" % k); return
	play(name, pos, {"r": maxf(r, 14.0), "gain": LEVEL.get(k, 0.6), "priority": 0.5 if k in ["scream", "glass"] else 0.0})


## ears ringing after a close blast: a high tone and the world muffled, clearing over four seconds
func ring(k: float) -> void:
	_ring_p.volume_db = linear_to_db(0.05 * k); _ring_p.play()
	var tw := create_tween(); tw.tween_interval(0.4); tw.tween_property(_ring_p, "volume_db", -60.0, 4.0); tw.tween_callback(_ring_p.stop)
	_deaf_to(20000.0 - 18900.0 * k, 0.03)
	timers["deaf_clear"] = _now + 0.05


func _deaf_to(hz: float, _secs: float) -> void:
	var i := AudioServer.get_bus_index("World")
	if i >= 0: (AudioServer.get_bus_effect(i, 0) as AudioEffectLowPassFilter).cutoff_hz = hz


func _deaf() -> float:
	var i := AudioServer.get_bus_index("World")
	return (AudioServer.get_bus_effect(i, 0) as AudioEffectLowPassFilter).cutoff_hz if i >= 0 else 20000.0


## a sound that keeps going while the server keeps reporting it (generators, alarms, radios)
func loop(key: String, name: String, pos: Vector3, r: float, ttl: float, gain: float) -> void:
	if _loops.has(key):
		var L: Dictionary = _loops[key]; L.until = _now + ttl; L.pos = pos; L.r = r; return
	var s := bank.pick(name)
	if s == null: return
	var pl := AudioStreamPlayer3D.new(); pl.stream = s; pl.bus = "Sfx_Far"; pl.attenuation_model = AudioStreamPlayer3D.ATTENUATION_DISABLED; pl.max_distance = 0
	pl.attenuation_filter_cutoff_hz = 20500; pl.volume_db = -80; add_child(pl); pl.global_position = pos; pl.play()
	_loops[key] = {"p": pl, "pos": pos, "r": r, "until": _now + ttl, "gain": gain, "next": 0.0, "v": 0.0, "target": 0.0}


## a looping bed. pos: where the horde is (positional, plus a wide copy), or null for all around
func _bed(name: String, target: float, bus: String, tau := 1.0, pos = null) -> void:
	if not bank.has(name): return
	var B = _beds.get(name)
	if B == null:
		if target < 0.003: return
		var s := bank.pick(name); var pl: Node
		if pos != null:
			var p3 := AudioStreamPlayer3D.new(); p3.attenuation_model = AudioStreamPlayer3D.ATTENUATION_DISABLED; p3.max_distance = 0; p3.attenuation_filter_cutoff_hz = 20500; pl = p3
		else: pl = AudioStreamPlayer.new()
		pl.stream = s; pl.bus = bus; pl.volume_db = -80; add_child(pl)
		var wide: AudioStreamPlayer = null
		if pos != null:
			wide = AudioStreamPlayer.new(); wide.stream = s; wide.bus = bus; wide.volume_db = -80; add_child(wide)
		var from := randf() * s.get_length() * 0.5
		pl.play(from)
		if wide: wide.play(from)
		B = {"p": pl, "wide": wide, "v": 0.0, "target": 0.0, "tau": tau, "base": bus}; _beds[name] = B
	B.target = target; B.tau = tau
	if pos != null and B.p is AudioStreamPlayer3D:
		(B.p as AudioStreamPlayer3D).global_position = (B.p as AudioStreamPlayer3D).global_position.lerp(pos.pos, 0.5) if B.v > 0.01 else pos.pos
		var bus2: String = B.base + ("_Muffled" if pos.get("blocked", false) else ""); B.p.bus = bus2
		if B.wide: B.wide.bus = bus2


## what the dead around you add up to. zeds: Array of {x, y, z, state}
static func horde(zeds: Array, lp: Vector3) -> Dictionary:
	var h := {"near": 0.0, "mid": 0.0, "far": 0.0, "awake": 0, "awakeNear": 0, "pos": Vector3.ZERO, "w": 0.0, "nearest": 999.0}
	var acc := Vector3.ZERO
	for q in zeds:
		var qp := Vector3(float(q.x), float(q.y), float(q.z)); var d := qp.distance_to(lp); var st := int(q.state)
		if st < ZS.ALERT or st == ZS.DEAD: continue
		h.awake += 1
		if d < 60: h.awakeNear += 1
		h.nearest = minf(h.nearest, d)
		h.near += clampf(1 - d / 26, 0, 1); h.mid += clampf(1 - d / 80, 0, 1); h.far += clampf(1 - d / 240, 0, 1)
		var w := 1.0 / (4.0 + d); acc += qp * w; h.w += w
	if h.w > 0: h.pos = acc / h.w
	return h


## once a frame. env: {zeds: Array of {id, x, y, z, state, type}, agit, hour, rain, hp, stamina, panting, dead, tension, city}
func update(dt: float, env: Dictionary) -> void:
	_now += dt
	_tick_voices(); _tick_loops(dt); _tick_beds(dt)
	if timers.has("duck_hold") and _now > timers.duck_hold:
		var i := AudioServer.get_bus_index("Duck"); var v := db_to_linear(AudioServer.get_bus_volume_db(i))
		v += (1.0 - v) * (1.0 - exp(-dt / maxf(0.01, timers.duck_release))); AudioServer.set_bus_volume_db(i, linear_to_db(v))
		if v > 0.995: AudioServer.set_bus_volume_db(i, 0.0); timers.erase("duck_hold")
	var zeds: Array = env.get("zeds", [])
	var hsum: Dictionary = env.get("horde", {})
	if hsum.is_empty(): hsum = horde(zeds, l.pos)
	if _now >= timers.get("beds", 0.0): timers.beds = _now + 0.2; _beds_update(env, hsum)
	if _now >= timers.get("voices", 0.0): timers.voices = _now + 0.12; _zombies(zeds)
	var st := float(env.get("stamina", 100)); var dead: bool = env.get("dead", false); var hp := float(env.get("hp", 100))
	if (st < 32 or env.get("panting", false)) and not dead and _now >= timers.get("breath", 0.0):
		timers.breath = _now + 1.25 + st * 0.012; var g := 0.16 + 0.2 * clampf(1 - st / 32, 0, 1)
		own("breath_in", g); own("breath_out", g, {"delay": 0.58})
	if (hp < 30 or float(env.get("tension", 0)) > 0.85) and not dead and _now >= timers.get("heart", 0.0):
		timers.heart = _now + (0.75 + hp * 0.008 if hp < 30 else 0.7); own("heart", 0.75 if hp < 30 else 0.4)
	# death closes the world down to a low murmur
	var want := 380.0 if dead else 20000.0
	if dead != was_dead: was_dead = dead
	var cur := _deaf(); var tau := 0.8 if dead else (1.6 if timers.has("deaf_clear") else 0.3)
	if absf(cur - want) > 1: _deaf_to(exp(lerpf(log(cur), log(want), 1.0 - exp(-dt / tau))), 0)
	elif timers.has("deaf_clear"): timers.erase("deaf_clear")


func _tick_voices() -> void:
	for v in _voices:
		if v.at >= 0 and _now >= v.at and is_instance_valid(v.p): v.p.play(); v.at = -1.0


func _tick_loops(dt: float) -> void:
	for key in _loops.keys():
		var L: Dictionary = _loops[key]
		if _now > L.until:
			L.target = 0.0
			if _now > L.until + 1: L.p.queue_free(); _loops.erase(key); continue
		elif _now > L.next:
			L.next = _now + 0.25; var p := path(L.pos, L.r); L.target = p.g * L.gain
			L.p.bus = "Sfx" + (p.tier if p.tier != "" else "_Far")
		L.v += (L.target - L.v) * (1.0 - exp(-dt / 0.12)); L.p.volume_db = linear_to_db(maxf(L.v, 0.00001))


func _tick_beds(dt: float) -> void:
	for name in _beds:
		var B: Dictionary = _beds[name]
		B.v += (B.target - B.v) * (1.0 - exp(-dt / maxf(0.01, B.tau)))
		B.p.volume_db = linear_to_db(maxf(B.v, 0.00001))
		if B.wide: B.wide.volume_db = linear_to_db(maxf(B.v * 0.35, 0.00001))


func _beds_update(env: Dictionary, h: Dictionary) -> void:
	var inn := indoor; var sat := func(v: float, k: float) -> float: return 1.0 - exp(-v / k)
	var pos := {"pos": h.pos + Vector3(0, 1.4, 0) if h.w > 0 else l.pos + Vector3(0, 0, 1), "blocked": false}
	if h.w > 0: pos.blocked = _raycast(l.pos, pos.pos) < 0.97
	_bed("loop:horde_near", 0.95 * sat.call(h.near, 5.0), "Horde", 0.35, pos)
	_bed("loop:horde_mid", 0.8 * sat.call(h.mid, 14.0), "Horde", 0.6, pos)
	_bed("loop:horde_far", 0.7 * sat.call(h.far, 40.0), "Horde", 1.2, pos)
	_bed("loop:trample", 0.6 * sat.call(h.near + h.mid * 0.3, 14.0), "Horde", 0.4, pos)
	_bed("loop:rumble", clampf(float(env.get("agit", 0)) * 0.95 + 0.35 * sat.call(h.mid, 30.0), 0, 1.1), "Horde", 0.5)
	var city := float(env.get("city", -1))
	if city < 0: city = float(world.audio_city(l.pos)) if world and world.has_method("audio_city") else 0.0
	var storm := clampf(float(env.get("rain", 0)), 0, 1); var alt := clampf(l.pos.y / 60.0, 0, 1)
	var amb := "Ambience_Indoor" if inn else "Ambience"
	_bed("loop:wind", (0.12 + 0.16 * alt + 0.2 * storm) * (0.3 if inn else 1.0), amb, 1.5)
	_bed("loop:rain", storm * (0.16 if inn else 0.42), amb, 0.8)
	_bed("loop:city", city * (0.16 if inn else 0.3), amb, 2.0)
	_bed("loop:forest", (1 - city) * (0.03 if inn else 0.16), amb, 2.0)
	for b in ["loop:wind", "loop:rain", "loop:city", "loop:forest"]:
		if _beds.has(b): _beds[b].p.bus = amb
	# birds go quiet first: that silence is the warning
	var ten := float(env.get("tension", 0)); var agit := float(env.get("agit", 0)); var hour := float(env.get("hour", 12))
	calm += ((0.0 if ten > 0.12 or agit > 0.15 else 1.0) - calm) * (0.3 if ten > 0.12 else 0.006)
	var day := hour > 5.5 and hour < 20
	if not inn and _now >= timers.get("bird", 0.0):
		timers.bird = _now + 1.2 + randf() * (14.0 if city > 0.5 else 5.0)
		if day and storm < 0.4 and calm > 0.6:
			var a := randf() * TAU; var d := 14 + randf() * 30
			play("crow" if randf() < 0.12 else "chirp", l.pos + Vector3(sin(a) * d, 7, cos(a) * d), {"r": 80, "gain": 0.22, "bus": "Ambience"})
	tension += (ten - tension) * (0.05 if ten > tension else 0.012); var t := tension
	var band := func(a: float, b: float, c := -1.0) -> float: return clampf((t - a) / (b - a), 0, 1) * ((1.0 - clampf((t - c) / 0.2, 0, 1)) if c >= 0 else 1.0)
	_bed("loop:dread0", 0.3 * band.call(0.1, 0.3, 0.75), "Music", 3.0)
	_bed("loop:dread1", 0.5 * band.call(0.38, 0.6, 1.2), "Music", 2.0)
	_bed("loop:dread2", 0.62 * band.call(0.7, 0.92), "Music", 1.2)
	if _now >= timers.get("toll", 20.0):
		timers.toll = _now + 24 + randf() * 50; var night := hour < 5 or hour > 21
		if (t > 0.15 and t < 0.8) or night: own("toll", 0.3, {"bus": "Music", "pan": randf() - 0.5})


func _zombies(zeds: Array) -> void:
	var budget := 3; var list: Array = []
	for q in zeds:
		var d := Vector2(float(q.x) - l.pos.x, float(q.z) - l.pos.z).length()
		if d < 75: list.append([d, q])
	list.sort_custom(func(a, b): return a[0] < b[0])
	var seen := {}
	for e in list.slice(0, 60):
		if budget <= 0: break
		var d: float = e[0]; var q: Dictionary = e[1]; var id = q.get("id", "%d:%d" % [int(q.x), int(q.z)])
		seen[id] = true
		var was = _last_state.get(id); var st := int(q.state); var ty := int(q.get("type", ZT.WALKER)); _last_state[id] = st
		if not _voice_t.has(id): _voice_t[id] = _now + randf() * 6
		var v: float = _voice_t[id]
		var say := func(name: String, gain: float, r: float, next: float) -> void:
			var pos := Vector3(float(q.x), float(q.y) + (0.3 if ty == ZT.CRAWLER else 1.6), float(q.z))
			if play(name, pos, {"r": r, "gain": gain, "rate": 0.88 + (hash(id) % 23) / 90.0, "bus": "Horde", "priority": gain * 0.2}): budget -= 1
			_voice_t[id] = _now + next
		if was != null and int(was) < ZS.ALERT and (st == ZS.ALERT or st == ZS.CHASE):
			say.call("z_scream" if ty == ZT.RUNNER else "z_alert", 0.95, 95.0 if ty == ZT.RUNNER else 50.0, 2.5); continue
		if was != null and int(was) != ZS.DEAD and st == ZS.DEAD: say.call("z_die", 0.55, 26.0, 999.0); continue
		if _now < v or st == ZS.DEAD: continue
		if st == ZS.ATTACK: say.call("z_attack", 0.95, 34.0, 0.7 + randf() * 0.8)
		elif st == ZS.CHASE: say.call("z_scream" if ty == ZT.RUNNER and randf() < 0.5 else ("z_alert" if randf() < 0.5 else "z_attack"), 0.85, 80.0 if ty == ZT.RUNNER else 45.0, 1.6 + randf() * 3.5)
		elif st == ZS.ALERT: say.call("z_alert", 0.5, 34.0, 3 + randf() * 5)
		elif d < 32: say.call("z_idle", 0.5, 17.0 * 1.6, 5 + randf() * 13)
		else: _voice_t[id] = _now + 3
	if _last_state.size() > 4000:
		for id in _last_state.keys():
			if not seen.has(id): _last_state.erase(id); _voice_t.erase(id)


# ---- the player's own body and weapons
func _surface(pos: Vector3, given: String) -> String:
	if given != "": return given
	if world and world.has_method("audio_surface"): return str(world.audio_surface(pos))
	return "dirt"


## your own footstep. mv: 1 sneak, 2 walk, 3 run. surface: grass, dirt, asphalt, concrete, wood, water ("" asks the world hook)
func step(mv: int, surface := "", pos = null) -> void:
	var g: float = [0.0, 0.09, 0.26, 0.5][mv] if mv >= 0 and mv < 4 else 0.2
	foot = -foot
	own("step_" + _surface(pos if pos != null else l.pos, surface), g * randf_range(0.9, 1.1), {"rate": (1.04 if mv == 3 else 0.96) * randf_range(0.97, 1.03), "pan": foot})
	if mv == 3:
		gear_n += 1
		if gear_n % 2 == 0: own("gear", 0.14, {"pan": foot * 0.5, "delay": 0.03})


## someone else's footstep, driven by watching them move
func step_at(speed: float, pos: Vector3, surface := "", bus := "Sfx") -> void:
	var run := speed > 4
	play("step_" + _surface(pos, surface), pos, {"r": 16 * 1.6 if run else (7 * 1.7 if speed > 2 else 4.0), "gain": 0.7 if run else 0.45, "travel": false, "bus": bus})


## a bullet stopped by the world. kind: "hard", "wood", "metal", "dirt", "water" (or "" to guess from the surface)
func impact(pos: Vector3, _dir := Vector3.ZERO, kind := "") -> void:
	var k := kind
	if k == "":
		var s := _surface(pos, ""); k = "hard" if s in ["asphalt", "concrete"] else ("water" if s == "water" else ("wood" if s == "wood" else "dirt"))
	var name := "step_water" if k == "water" else "impact_" + k
	play(name, pos, {"r": 34, "gain": 0.6 if k == "metal" else 0.75, "priority": 0.3})
	if (k == "hard" or k == "metal") and randf() < 0.22: play("ricochet", pos, {"r": 60, "gain": 0.45, "delay": 0.02})


## a round passing close to your head
func whizz(pos: Vector3) -> void:
	play("whizz", pos, {"r": 20, "gain": 0.8, "travel": false, "priority": 0.5})


## brass hitting the ground beside you; soft ground swallows most of it
func shell(item: String, pos: Vector3, surface := "") -> void:
	if item == "" or item == "bow": return
	var s := _surface(pos, surface); var soft := s in ["grass", "dirt", "water"]; var sg := item == "shotgun"
	play("shell_case" if sg else "brass", pos + Vector3(0.4, 0.05, 0), {"r": 9, "gain": 0.12 if soft else 0.38, "travel": false, "delay": 0.5 if sg else 0.32 + randf() * 0.12})


## your own swing: what it sounds like depends on the weight in your hands. def: the item's row from game_data
func swing(def: Dictionary = {}) -> void:
	var heavy := float(def.get("rate", 0.6)) >= 0.9 or float(def.get("dmg", 0)) >= 55
	var light := not def.has("dmg") or float(def.get("reach", 1.4)) < 1.8
	own("swing_heavy" if heavy else ("swing_light" if light else "swing_mid"), 0.5 if heavy else (0.32 if light else 0.42), {"rate": randf_range(0.94, 1.06)})


## the click of a hit that counted
func hit_confirm(kill := false) -> void:
	own("hit_kill" if kill else "hit_tick", 0.5, {"bus": "UI"})


func use(id: String) -> void:
	var kind := str(UiLogic.item(id).get("kind", ""))
	own("drink" if kind == "drink" else ("eat" if kind == "food" else "bandage"), 0.5)


## interface sounds (pencil on the title screen, page turns)
func ui(name: String, gain := 0.6) -> void:
	own(name, gain, {"bus": "UI"})


func silence() -> void:
	for k in _loops: _loops[k].p.queue_free()
	_loops.clear(); _last_state.clear(); _voice_t.clear()
	for v in _voices:
		if is_instance_valid(v.p): v.p.queue_free()
	_voices.clear()


static func _sine(hz: float) -> AudioStreamWAV:
	var rate := 32000; var n := rate  # one second, a whole number of cycles at 5900 Hz
	var data := PackedByteArray(); data.resize(n * 2)
	for i in n: data.encode_s16(i * 2, int(sin(TAU * hz * i / rate) * 32000))
	var w := AudioStreamWAV.new(); w.format = AudioStreamWAV.FORMAT_16_BITS; w.mix_rate = rate; w.data = data
	w.loop_mode = AudioStreamWAV.LOOP_FORWARD; w.loop_end = n
	return w
