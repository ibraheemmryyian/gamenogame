extends Node
## Autoload "Net": WebSocket client for the HUSH server, same messages as client/src/net.js.
## JSON frames arrive on `message(type, msg)`; binary snapshots on `zombies(snap)` and `actors(snap)` (see Protocol).
## Reconnects with backoff and keeps the saved identity token per server host in user://tokens.cfg.

signal status(state: String, info: Dictionary)   # connecting | joined | lost | refused (wrong password, full, locked out: no retry)
signal message(type: String, msg: Dictionary)
signal zombies(snap: Dictionary)
signal actors(snap: Dictionary)
signal swarm(frame: PackedByteArray)               # far-horde cells (SWARM, kind 3), raw: shared/protocol.js encodeSwarm

const DEFAULT_URL := "ws://localhost:3000/ws"
var url := ""
var player_name := "Survivor"
var password := ""          # the server's join password, if it has one (docs/hosting.md)
const REFUSED := {4003: "Wrong password", 4004: "The server is full", 4005: "Too many wrong passwords, try again later"}
var joined := false
var bytes_in := 0
var msgs_in := 0
var _ws: WebSocketPeer = null
var _open := false
var _closed := true
var _attempt := 0
var _retry_at := -1.0


## settings come from the command line after `--`: server=ws://host:3000/ws name=Ana
func _ready() -> void:
	url = DEFAULT_URL
	for a in OS.get_cmdline_user_args():
		if a.begins_with("server="): url = a.substr(7)
		elif a.begins_with("name="): player_name = a.substr(5)
		elif a.begins_with("password="): password = a.substr(9)


func connect_to(u := "", n := "", pw = null) -> void:
	if u != "": url = u
	if n != "": player_name = n
	if pw != null: password = str(pw)
	_closed = false; _attempt = 0; _dial()


func close() -> void:
	_closed = true; _retry_at = -1.0
	if _ws: _ws.close()


func send(t: String, body := {}) -> bool:
	if not joined or _ws == null or _ws.get_ready_state() != WebSocketPeer.STATE_OPEN: return false
	var m := body.duplicate(); m.t = t
	return _ws.send_text(JSON.stringify(m)) == OK


func _dial() -> void:
	_ws = WebSocketPeer.new(); _ws.inbound_buffer_size = 16 << 20; _ws.max_queued_packets = 8192; _open = false; joined = false
	status.emit("connecting", {attempt = _attempt, url = url})
	var err := _ws.connect_to_url(url)
	if err != OK: _lost(-1, "cannot connect (%s)" % error_string(err))


func _lost(code: int, reason: String) -> void:
	_open = false; joined = false
	if _closed: return
	if REFUSED.has(code):  # the server said no for a reason that retrying won't fix
		_closed = true; status.emit("refused", {code = code, reason = REFUSED[code]}); return
	var in_ms := mini(8000, int(700 * pow(2, _attempt))); _attempt += 1
	status.emit("lost", {attempt = _attempt, in_ms = in_ms, code = code, reason = reason})
	_retry_at = Time.get_ticks_msec() / 1000.0 + in_ms / 1000.0


func _process(_dt: float) -> void:
	if _closed: return
	if _retry_at > 0.0:
		if Time.get_ticks_msec() / 1000.0 >= _retry_at: _retry_at = -1.0; _dial()
		return
	if _ws == null: return
	_ws.poll()
	var st := _ws.get_ready_state()
	if st == WebSocketPeer.STATE_OPEN:
		if not _open:
			_open = true
			var j := {t = "join", name = player_name, token = _token()}
			if password != "": j.password = password
			_ws.send_text(JSON.stringify(j))
		while _ws.get_available_packet_count() > 0:
			var pkt := _ws.get_packet(); msgs_in += 1; bytes_in += pkt.size()
			if _ws.was_string_packet(): _text(pkt.get_string_from_utf8())
			elif pkt.size() >= 12:
				var kind := pkt[0]
				if kind == Protocol.BIN_ZOMBIES: zombies.emit(Protocol.decode_zombies(pkt))
				elif kind == Protocol.BIN_ACTORS: actors.emit(Protocol.decode_actors(pkt))
				elif kind == Protocol.BIN_SWARM: swarm.emit(pkt)
				else: push_warning("[net] unknown binary kind %d" % kind)
	elif st == WebSocketPeer.STATE_CLOSED:
		var code := _ws.get_close_code(); var why := _ws.get_close_reason(); _ws = null
		_lost(code, why)


func _text(s: String) -> void:
	var m = JSON.parse_string(s)
	if typeof(m) != TYPE_DICTIONARY or not m.has("t"):
		push_error("[net] bad JSON: " + s.substr(0, 200)); return
	if m.t == "welcome":
		joined = true; _attempt = 0
		if m.get("token"): _save_token(str(m.token))
		status.emit("joined", {})
	message.emit(str(m.t), m)


# tokens are kept per server host, so one server's token is never sent to another
func _host() -> String:
	var u := url.split("://")[-1]; return u.split("/")[0]

func _token():
	var c := ConfigFile.new()
	if c.load("user://tokens.cfg") != OK: return null
	return c.get_value("tokens", _host() + "|" + player_name, null)

func _save_token(tok: String) -> void:
	var c := ConfigFile.new(); c.load("user://tokens.cfg")
	c.set_value("tokens", _host() + "|" + player_name, tok); c.save("user://tokens.cfg")
