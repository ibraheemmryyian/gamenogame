extends RefCounted
## Checks the server browser's address rules against the web client's (client/src/servers.js).

static func run(t) -> void:
	var S = load("res://servers/server_list.gd")
	var cases := {"203.0.113.7:3000": "http://203.0.113.7:3000", " game.example.com ": "http://game.example.com", "http://x.lan:3000/some/path?q": "http://x.lan:3000",
		"https://hush.example.com": "https://hush.example.com", "ws://1.2.3.4:3000/ws": "http://1.2.3.4:3000", "wss://h.example/ws": "https://h.example", "[2001:db8::1]:3000": "http://[2001:db8::1]:3000"}
	for k in cases: t.check(S.parse_address(k).get("origin", "") == cases[k], "servers: %s -> %s" % [k, cases[k]])
	for bad in ["", "   ", "javascript:alert(1)", "file:///etc/passwd", "ftp://x", "http://user:pw@x", "a b", "x:99999", "x:abc", "1:2:3"]:
		t.check(S.parse_address(bad).is_empty(), "servers: refuses " + bad)
	t.check(S.parse_address("1.2.3.4:3000").ws == "ws://1.2.3.4:3000/ws", "servers: socket address")
	t.check(S.parse_address("https://h").ws == "wss://h/ws", "servers: secure socket address")
