class_name UiLogic
## Pure interface logic, ported line for line from client/src/ui/logic.js: bearings, the loudness scale, wording,
## inventory moves. No nodes, so the headless tests can call it directly.

const STRIP_MAX := 450.0
const DATA_PATH := "res://ui/data/game_data.json"

static var _data: Dictionary = {}


## items, noise table, sound labels and default keys, exported by tools/export-ui-data.mjs
static func data() -> Dictionary:
	if _data.is_empty():
		var txt := FileAccess.get_file_as_string(DATA_PATH)
		var parsed = JSON.parse_string(txt) if txt != "" else null
		_data = parsed if parsed is Dictionary else {"items": {}, "noise": {}, "soundLabel": {}, "keys": [], "mouseHelp": [], "maxWeight": 42}
	return _data


static func item(id) -> Dictionary:
	if id == null: return {}
	return data().items.get(str(id), {})


static func max_weight() -> float:
	return float(data().get("maxWeight", 42))


static func sound_label(kind: String) -> String:
	return str(data().soundLabel.get(kind, ""))


## compass bearing in degrees: 0 = north (-z), 90 = east (+x). yaw as the game uses it (radians)
static func bearing(yaw: float) -> float:
	return fposmod(180.0 - rad_to_deg(yaw), 360.0)


static func bearing_to(x0: float, z0: float, x1: float, z1: float) -> float:
	return bearing(atan2(x1 - x0, z1 - z0))


## signed difference b - a in (-180, 180]
static func turn(a: float, b: float) -> float:
	var d := fposmod(b - a + 540.0, 360.0) - 180.0
	return 180.0 if is_equal_approx(d, -180.0) else d


static func compass_name(deg: float) -> String:
	var names := ["north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"]
	return names[int(round(fposmod(deg, 360.0) / 45.0)) % 8]


## loudness strip: distance runs outward on a square-root scale so 7 m and 260 m both read
static func strip_pos(m: float) -> float:
	return sqrt(clampf(m, 0.0, STRIP_MAX) / STRIP_MAX)


## what is out there: i 0 quiet, 1 stirring, 2 swarming
static func threat_level(t: Dictionary) -> Dictionary:
	var v := minf(1.0, float(t.get("awakeNear", 0)) / 14.0) + minf(0.5, float(t.get("awakeFar", 0)) / 120.0) + float(t.get("agit", 0)) * 0.7
	var i := 2 if v >= 0.75 else (1 if v >= 0.16 else 0)
	return {"v": minf(1.0, v), "word": ["Quiet", "Stirring", "Swarming"][i], "i": i}


## rough distance wording for sounds, nobody measures an echo to the metre
static func roughly(m: float) -> String:
	if m < 12: return "close"
	if m < 40: return "%d m" % int(round(m / 5.0) * 5)
	if m < 150: return "%d m" % int(round(m / 10.0) * 10)
	return "%d m" % int(round(m / 50.0) * 50)


static func clock(hour: float) -> String:
	var m := int(floor(fposmod(hour, 24.0) * 60.0 + 1e-6))
	return "%02d:%02d" % [m / 60, m % 60]


static func plural(n: int, one: String, many: String = "") -> String:
	return "%d %s" % [n, one if n == 1 else (many if many != "" else one + "s")]


## 'KeyW' -> 'W', 'ShiftLeft' -> 'Shift', like the web keyLabel
static func key_label(code: String) -> String:
	var s := code
	if s.begins_with("Key"): s = s.substr(3)
	elif s.begins_with("Digit"): s = s.substr(5)
	return s.replace("ShiftLeft", "Shift").replace("Escape", "Esc")


# ---- inventory. inv = [[id, n, meta] or null, ...]
static func slot_weight(s) -> float:
	if s == null: return 0.0
	return float(item(s[0]).get("weight", 0)) * float(s[1])


static func weight_of(inv: Array) -> float:
	var w := 0.0
	for s in inv: w += slot_weight(s)
	return w


## the server's `move` rules: merge equal stacks, else swap whole stacks. Returns the new inventory, or null if illegal
static func move_item(inv: Array, from: int, to: int, n = null):
	if from < 0 or from >= inv.size() or inv[from] == null or from == to or to < 0 or to >= inv.size(): return null
	var a: Array = inv[from]; var b = inv[to]
	var cnt := int(a[1]) if n == null else clampi(int(n), 1, int(a[1]))
	var out: Array = []
	for s in inv: out.append(null if s == null else (s as Array).duplicate(true))
	var mx := int(item(a[0]).get("stack", 1))
	if b == null:
		var moved := [a[0], cnt]
		if a.size() > 2: moved.append(a[2])
		out[to] = moved
		if cnt == int(a[1]): out[from] = null
		else: out[from][1] = int(a[1]) - cnt
		return out
	if b[0] == a[0] and mx > 1:
		var k := mini(cnt, mx - int(b[1]))
		if k <= 0: return null
		out[to][1] = int(b[1]) + k
		if k == int(a[1]): out[from] = null
		else: out[from][1] = int(a[1]) - k
		return out
	if cnt != int(a[1]): return null
	var tmp = out[from]; out[from] = out[to]; out[to] = tmp
	return out


## what matters right now: only problems, worst first. Values 0..100
static func vitals(y: Dictionary) -> Array:
	var hp := float(y.get("hp", 100)); var food := float(y.get("food", 100)); var water := float(y.get("water", 100))
	var infection := float(y.get("infection", 0)); var bleed := float(y.get("bleed", 0)); var weight := float(y.get("weight", 0))
	var out: Array = []
	if bleed > 0: out.append({"id": "bleed", "text": "Bleeding", "help": "Bandage it", "sev": 3})
	if hp < 95: out.append({"id": "hp", "text": "Badly hurt" if hp < 25 else ("Wounded" if hp < 60 else "Bruised"), "v": hp / 100.0, "sev": 3 if hp < 25 else (2 if hp < 60 else 1)})
	if infection > 0: out.append({"id": "infection", "text": "Fever" if infection > 60 else "Infected", "help": "Antibiotics", "v": 1.0 - infection / 100.0, "sev": 3 if infection > 60 else 2})
	if water < 40: out.append({"id": "water", "text": "Parched" if water < 12 else "Thirsty", "v": water / 100.0, "sev": 3 if water < 12 else 1})
	if food < 35: out.append({"id": "food", "text": "Starving" if food < 10 else "Hungry", "v": food / 100.0, "sev": 3 if food < 10 else 1})
	if weight > max_weight(): out.append({"id": "weight", "text": "Overloaded", "help": "You are slower", "sev": 2})
	# stable sort by severity, worst first (JS Array.sort is stable)
	var ordered: Array = []
	for sev in [3, 2, 1]:
		for q in out:
			if q.sev == sev: ordered.append(q)
	return ordered


## the verb line on the interaction prompt, the same wording as hud.js
static func prompt_text(verb: String, name: String) -> String:
	if verb == "": return name
	var re := RegEx.create_from_string("^(Take|Talk to|Steal|Search|Feed|Climb through)")
	if re.search(verb):
		var n := name
		for lead in ["Broken window", "Abandoned car", "Body"]:
			if n.begins_with(lead): n = "the " + lead.to_lower() + n.substr(lead.length()); break
		return "%s %s" % [verb, n]
	return "%s the %s" % [verb, name.to_lower()]
