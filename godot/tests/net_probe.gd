extends SceneTree
## End-to-end check of core/net.gd against tests/fake_server.mjs. Exit 0 when join, welcome, a snapshot and a chat round trip all work.
## Run: node godot/tests/fake_server.mjs 3999 &  then  godot --headless --path godot --script res://tests/net_probe.gd

var net: Node
var got := {}
var t0 := 0


func _init() -> void:
	net = load("res://core/net.gd").new(); root.add_child(net)
	net.message.connect(func(t, m):
		got[t] = m
		if t == "welcome": net.send("chat", {text = "hello"}))
	net.zombies.connect(func(s): got.zombies = s)
	net.connect_to("ws://127.0.0.1:3999/ws", "probe"); t0 = Time.get_ticks_msec()


func _process(_dt: float) -> bool:
	var ok: bool = got.has("welcome") and got.has("zombies") and got.has("chat")
	if ok:
		var z: Dictionary = got.zombies
		var good: bool = int(got.welcome.id) == 7 and z.count == 2 and z.id[1] == 11 and absf(z.pos[0].z + 3.0) < 1e-3 and got.chat.text == "hello"
		print("net probe: " + ("passed" if good else "FAILED " + str(got)))
		quit(0 if good else 1)
	elif Time.get_ticks_msec() - t0 > 10000:
		print("net probe: FAILED, timed out with " + str(got.keys())); quit(1)
	return false
