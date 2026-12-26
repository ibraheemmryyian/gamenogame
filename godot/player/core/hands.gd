class_name Hands
extends RefCounted
## The held item: rate of fire, magazine, fire mode, reload and use timers. A port of Hands in client/src/player.js.
## The server decides every hit; this only keeps the feel immediate.

const FISTS := {"rate": 0.6, "reach": 1.4, "stamina": 4.0}

var slot := -1
var item := ""
var meta: Dictionary = {}
var cool := 0.0
var reload_t := 0.0
var semi: Dictionary = {}
var use_t := 0.0
var spread := 0.0


func def() -> Dictionary:
	return PlayerData.item(item)


func kind() -> String:
	return str(def().get("kind", ""))


## inv: Array of [id, count, meta?] or null, as the server sends it
func equip(p_slot: int, inv: Array) -> void:
	slot = p_slot; sync(inv); reload_t = 0.0; use_t = 0.0; cool = maxf(cool, 0.28)


func sync(inv: Array) -> void:
	var s = inv[slot] if slot >= 0 and slot < inv.size() else null
	var id: String = str(s[0]) if s is Array and s.size() > 0 else ""
	if id != item:
		reload_t = 0.0; use_t = 0.0
	item = id
	meta = s[2] if s is Array and s.size() > 2 and s[2] is Dictionary else {}


func is_auto() -> bool:
	return bool(def().get("auto", false)) and not semi.get(item, false)


## V: automatic or single shots. Returns the new mode's name, or "" if this weapon has only one.
func toggle_mode() -> String:
	if not def().get("auto", false):
		return ""
	semi[item] = not semi.get(item, false)
	return "Automatic" if is_auto() else "Single shots"


func use_time() -> float:
	return float(def().get("use", 1.2))


## s: {fire, pressed, ammo, reserve, stamina, moving, aim, run}
## Returns what happened this frame: [{k: "shot"|"dry"|"melee"|"throw"|"use"|"hammer"|"reload"|"reloaded", def}]
func update(dt: float, s: Dictionary) -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	var d := def(); var k := kind()
	var fire: bool = s.get("fire", false); var pressed: bool = s.get("pressed", false)
	var ammo: int = s.get("ammo", 0); var reserve: int = s.get("reserve", 0)
	var aim: bool = s.get("aim", false); var run: bool = s.get("run", false)
	cool = maxf(0.0, cool - dt)
	var rest := 0.0
	if k == "weapon":
		rest = float(d.spread) * (1.0 if aim else 2.6) + (0.06 if run else (0.012 if s.get("moving", false) else 0.0))
	spread += (rest - spread) * (1.0 - exp(-dt * 9.0))
	if reload_t > 0.0:
		reload_t -= dt
		if reload_t <= 0.0:
			reload_t = 0.0; out.append({"k": "reloaded"})
	if k == "weapon":
		if (pressed or (fire and is_auto())) and cool <= 0.0 and reload_t == 0.0 and not run:
			if ammo > 0:
				cool = 60.0 / float(d.rpm); spread = minf(0.16, spread + float(d.recoil) * 0.7); out.append({"k": "shot", "def": d})
			elif pressed:
				cool = 0.25; out.append({"k": "reload" if reserve > 0 else "dry"})
	elif k == "throw":
		if pressed and cool <= 0.0:
			cool = 0.8; out.append({"k": "throw", "def": d})
	elif k == "food" or k == "drink" or k == "med":
		if fire and cool <= 0.0:
			use_t += dt
			if use_t >= use_time():
				use_t = 0.0; cool = 0.4; out.append({"k": "use", "def": d})
		else:
			use_t = 0.0
	elif d.get("build", false):
		if fire and cool <= 0.0:
			cool = 0.45; out.append({"k": "hammer", "def": d})
	elif fire and cool <= 0.0:
		var m: Dictionary = d if k == "melee" else FISTS
		if float(s.get("stamina", 100.0)) > float(m.stamina) * 0.5:
			cool = float(m.rate); out.append({"k": "melee", "def": m})
	return out


## R: start a reload if it makes sense. Returns true when it started.
func reload(ammo: int, reserve: int) -> bool:
	var d := def()
	if kind() != "weapon" or reload_t > 0.0 or reserve <= 0 or ammo >= int(d.mag):
		return false
	reload_t = float(d.reload); return true
