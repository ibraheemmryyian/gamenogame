extends Node
class_name ServerList
## Finds HUSH servers for a join screen: addresses people type, saved favourites, a public server list, and each server's /info.
## Same rules as the web client's client/src/servers.js; HTTP contract in docs/hosting.md.
## A join screen (ui/ task) adds one of these as a child, shows what the signals report, and calls join().

signal listed(servers: Array, error: String)        # the public list: [{origin, address, ws, name, players, maxPlayers, locked, motd}]
signal info_ready(origin: String, info: Dictionary)  # one server's /info; info.ok is false (with info.why) when it did not answer

const FAV_FILE := "user://servers.cfg"
const MAX_FAVOURITES := 30
var favourites: Array = []  # [{origin, name}]


func _ready() -> void:
	load_favourites()


## "1.2.3.4:3000", "game.example.com", "http://x:3000/", "ws://x:3000/ws" -> {origin, address, ws}; {} when it is not an address
static func parse_address(text: String) -> Dictionary:
	var s := text.strip_edges()
	if s.is_empty() or s.length() > 200 or " " in s or "\t" in s: return {}
	var low := s.to_lower()
	var secure := false
	if low.begins_with("ws://"): s = s.substr(5)
	elif low.begins_with("wss://"): s = s.substr(6); secure = true
	elif low.begins_with("http://"): s = s.substr(7)
	elif low.begins_with("https://"): s = s.substr(8); secure = true
	elif "://" in s: return {}
	var cut := s.length()
	for ch in ["/", "?", "#"]:
		var i := s.find(ch)
		if i >= 0 and i < cut: cut = i
	var host := s.substr(0, cut).to_lower()
	if host.is_empty() or "@" in host or "\\" in host: return {}
	var hostname := host; var port := ""
	if host.begins_with("["):
		var end := host.find("]")
		if end < 0: return {}
		hostname = host.substr(0, end + 1); var after := host.substr(end + 1)
		if after != "":
			if not after.begins_with(":"): return {}
			port = after.substr(1)
	elif host.count(":") == 1:
		hostname = host.get_slice(":", 0); port = host.get_slice(":", 1)
	elif host.count(":") > 1: return {}
	if hostname.is_empty() or hostname == "[]": return {}
	if port != "" and (not port.is_valid_int() or int(port) < 1 or int(port) > 65535): return {}
	return {origin = ("https://" if secure else "http://") + host, address = host, ws = ("wss://" if secure else "ws://") + host + "/ws"}


func load_favourites() -> void:
	var c := ConfigFile.new(); favourites = []
	if c.load(FAV_FILE) != OK: return
	for f in c.get_value("servers", "list", []):
		if f is Dictionary and not parse_address(str(f.get("origin", ""))).is_empty(): favourites.append({origin = str(f.origin), name = str(f.get("name", "")).left(40)})
	favourites = favourites.slice(0, MAX_FAVOURITES)


func is_favourite(origin: String) -> bool:
	return favourites.any(func(f): return f.origin == origin)


func add_favourite(origin: String, label := "") -> bool:
	if parse_address(origin).is_empty() or is_favourite(origin): return false
	favourites.push_front({origin = origin, name = label.left(40)}); favourites = favourites.slice(0, MAX_FAVOURITES); _save(); return true


func remove_favourite(origin: String) -> void:
	favourites = favourites.filter(func(f): return f.origin != origin); _save()


func _save() -> void:
	var c := ConfigFile.new(); c.set_value("servers", "list", favourites)
	if c.save(FAV_FILE) != OK: push_error("[servers] could not save the favourites to %s" % ProjectSettings.globalize_path(FAV_FILE))


## asks one server for its /info; the answer comes on info_ready
func check(origin: String) -> void:
	var t0 := Time.get_ticks_msec()
	_get(origin + "/info", func(ok: bool, code: int, data):
		if not ok: info_ready.emit(origin, {ok = false, why = "no answer" if code == 0 else "answered %d" % code}); return
		if not (data is Dictionary) or data.get("game") != "hush": info_ready.emit(origin, {ok = false, why = "not a HUSH server"}); return
		info_ready.emit(origin, {ok = true, ms = Time.get_ticks_msec() - t0, name = str(data.get("name", "HUSH server")).left(40), motd = str(data.get("motd", "")).left(200),
			players = int(data.get("players", 0)), maxPlayers = int(data.get("maxPlayers", 0)), locked = bool(data.get("locked", false)), protocol = int(data.get("protocol", 0)), registry = str(data.get("registry", "")) if data.get("registry") else ""}))


## reads a public server list (a registry address such as https://list.example.com); the answer comes on listed
func fetch_list(registry: String) -> void:
	_get(registry.trim_suffix("/") + "/api/servers", func(ok: bool, code: int, data):
		if not ok or not (data is Dictionary): listed.emit([], "the server list did not answer" if code == 0 else "the server list answered %d" % code); return
		var out: Array = []
		for s in data.get("servers", []):
			if not (s is Dictionary): continue
			var a := parse_address(str(s.get("address", "")))
			if a.is_empty() or not a.origin.begins_with("http://"): continue
			a.merge({name = str(s.get("name", "HUSH server")).left(40), motd = str(s.get("motd", "")).left(200), players = int(s.get("players", 0)), maxPlayers = int(s.get("maxPlayers", 0)), locked = bool(s.get("locked", false))})
			out.append(a)
		listed.emit(out, ""))


## leaves the current server (if any) and joins another. password is sent once Net supports it (see docs/hosting.md, "Godot client").
func join(address: String, player_name := "", password := "") -> bool:
	var a := parse_address(address)
	if a.is_empty(): push_error("[servers] \"%s\" is not a server address. Use something like 203.0.113.7:3000." % address); return false
	if "password" in Net: Net.set("password", password)
	elif password != "": push_error("[servers] this build of the game cannot send a server password yet")
	Net.close(); Net.connect_to(a.ws, player_name); return true


func _get(url: String, done: Callable) -> void:
	var r := HTTPRequest.new(); r.timeout = 5.0; add_child(r)
	r.request_completed.connect(func(result: int, code: int, _h: PackedStringArray, body: PackedByteArray):
		r.queue_free()
		if result != HTTPRequest.RESULT_SUCCESS or code != 200: done.call(false, code if result == HTTPRequest.RESULT_SUCCESS else 0, null); return
		if body.size() > 65536: done.call(false, code, null); return
		done.call(true, code, JSON.parse_string(body.get_string_from_utf8())))
	var err := r.request(url)
	if err != OK: r.queue_free(); done.call(false, 0, null)
