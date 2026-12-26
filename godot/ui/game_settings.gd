extends Node
## Autoload "GameSettings": every player setting, saved to user://settings.cfg, applied to the window, the viewport,
## the audio buses and the input map. The web build's settings (name, sens, fov, volume, music, invert, quality, view)
## keep their names and defaults; the rest are the PC extras.
##
## Other parts of the game read values with GameSettings.get_value("fov") and listen to `changed(key)`.
## The renderer can use GameSettings.graphics() for its quality decisions; see godot/ui/README.md.

signal changed(key: String)

const PATH := "user://settings.cfg"
const DEFAULTS := {
	# the web build's own settings
	"name": "", "sens": 1.0, "fov": 70.0, "volume": 0.8, "music": 0.8, "invert": false, "quality": "high", "view": "third",
	# graphics
	"window": "fullscreen", "vsync": true, "fps_cap": 0, "render_scale": 1.0, "msaa": 2, "fxaa": true, "shadows": "high",
	"ssao": true, "glow": true, "view_distance": 1.0, "brightness": 1.0,
	# camera
	"head_bob": 1.0, "shoulder": "right", "aim_sens": 0.7,
	# audio
	"sfx": 1.0, "ambience": 1.0, "ui_volume": 0.5, "mute_unfocused": true,
	# controls
	"toggle_crouch": true, "toggle_aim": false,
}
## what each picture preset sets, low to high
const QUALITY := {
	"low": {"render_scale": 0.75, "msaa": 0, "fxaa": true, "shadows": "low", "ssao": false, "glow": false, "view_distance": 0.5},
	"medium": {"render_scale": 0.9, "msaa": 2, "fxaa": true, "shadows": "medium", "ssao": true, "glow": true, "view_distance": 0.75},
	"high": {"render_scale": 1.0, "msaa": 2, "fxaa": true, "shadows": "high", "ssao": true, "glow": true, "view_distance": 1.0},
}
const SHADOW_SIZE := {"off": 0, "low": 1024, "medium": 2048, "high": 4096}
## the web game's key table (client/src/input.js KEYS) as Godot physical keys, plus mouse actions
const MOUSE_ACTIONS := {"fire": MOUSE_BUTTON_LEFT, "aim": MOUSE_BUTTON_RIGHT, "belt_prev": MOUSE_BUTTON_WHEEL_UP, "belt_next": MOUSE_BUTTON_WHEEL_DOWN, "slot_prev": MOUSE_BUTTON_WHEEL_UP, "slot_next": MOUSE_BUTTON_WHEEL_DOWN}
## the same keys under the names the player module (godot/player/core/player_input.gd) reads; a rebind moves both
const ALIASES := {"forward": "move_forward", "back": "move_back", "left": "move_left", "right": "move_right", "mode": "fire_mode",
	"hands": "empty_hands", "shoulder": "swap_shoulder", "view": "toggle_view"}

var values: Dictionary = {}
var binds: Dictionary = {}   # action -> Key (physical keycode), only the ones the player changed
var _loaded := false


func _ready() -> void:
	load_settings()
	apply_all()
	get_viewport().focus_exited.connect(func(): _focus(false))
	get_viewport().focus_entered.connect(func(): _focus(true))


func load_settings() -> void:
	values = DEFAULTS.duplicate(true); binds = {}
	var cf := ConfigFile.new()
	if cf.load(PATH) == OK:
		for k in DEFAULTS:
			if cf.has_section_key("settings", k):
				var v = cf.get_value("settings", k)
				if typeof(v) == typeof(DEFAULTS[k]) or (DEFAULTS[k] is float and v is int): values[k] = v
		if cf.has_section("keys"):
			for a in cf.get_section_keys("keys"): binds[a] = int(cf.get_value("keys", a))
	_loaded = true
	register_actions()


func save() -> void:
	var cf := ConfigFile.new()
	for k in values: cf.set_value("settings", k, values[k])
	for a in binds: cf.set_value("keys", a, binds[a])
	var err := cf.save(PATH)
	if err != OK: push_warning("[settings] could not save: %s" % error_string(err))


func get_value(key: String):
	if not _loaded: load_settings()
	return values.get(key, DEFAULTS.get(key))


## change one setting, apply it, tell listeners, save
func set_value(key: String, v, persist := true) -> void:
	if not DEFAULTS.has(key): push_warning("[settings] unknown setting %s" % key); return
	if DEFAULTS[key] is float: v = float(v)
	elif DEFAULTS[key] is int: v = int(v)
	if values.get(key) == v: return
	values[key] = v
	if key == "quality" and QUALITY.has(v):
		for k in QUALITY[v]: values[k] = QUALITY[v][k]
		_apply_graphics()
		for k in QUALITY[v]: changed.emit(k)
	else: _apply(key)
	changed.emit(key)
	if persist: save()


func reset_all() -> void:
	values = DEFAULTS.duplicate(true); binds = {}; register_actions(true); apply_all(); save()
	for k in values: changed.emit(k)


## what the renderer should do; names match the settings
func graphics() -> Dictionary:
	return {"quality": values.quality, "render_scale": values.render_scale, "msaa": values.msaa, "fxaa": values.fxaa, "shadows": values.shadows,
		"shadow_size": SHADOW_SIZE.get(values.shadows, 2048), "ssao": values.ssao, "glow": values.glow, "view_distance": values.view_distance, "brightness": values.brightness}


func apply_all() -> void:
	_apply_window(); _apply_graphics(); _apply_audio()


func _apply(key: String) -> void:
	if key in ["window", "vsync", "fps_cap"]: _apply_window()
	elif key in ["render_scale", "msaa", "fxaa", "shadows", "ssao", "glow", "view_distance", "brightness"]: _apply_graphics()
	elif key in ["volume", "music", "sfx", "ambience", "ui_volume"]: _apply_audio()


func _apply_window() -> void:
	if DisplayServer.get_name() == "headless": return
	var mode: int = {"windowed": DisplayServer.WINDOW_MODE_WINDOWED, "borderless": DisplayServer.WINDOW_MODE_FULLSCREEN, "fullscreen": DisplayServer.WINDOW_MODE_EXCLUSIVE_FULLSCREEN}.get(values.window, DisplayServer.WINDOW_MODE_WINDOWED)
	if DisplayServer.window_get_mode() != mode and not OS.has_feature("editor_hint"): DisplayServer.window_set_mode(mode)
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_ENABLED if values.vsync else DisplayServer.VSYNC_DISABLED)
	Engine.max_fps = int(values.fps_cap)


func _apply_graphics() -> void:
	var vp := get_viewport()
	if vp == null: return
	vp.scaling_3d_scale = clampf(values.render_scale, 0.5, 1.0)
	vp.scaling_3d_mode = Viewport.SCALING_3D_MODE_BILINEAR if values.render_scale >= 0.99 else Viewport.SCALING_3D_MODE_FSR
	vp.msaa_3d = {0: Viewport.MSAA_DISABLED, 2: Viewport.MSAA_2X, 4: Viewport.MSAA_4X, 8: Viewport.MSAA_8X}.get(int(values.msaa), Viewport.MSAA_2X)
	vp.screen_space_aa = Viewport.SCREEN_SPACE_AA_FXAA if values.fxaa else Viewport.SCREEN_SPACE_AA_DISABLED
	var size := int(SHADOW_SIZE.get(values.shadows, 2048))
	RenderingServer.directional_shadow_atlas_set_size(maxi(size, 512), true)
	vp.positional_shadow_atlas_size = maxi(size / 2, 256)
	# whatever WorldEnvironment the game uses gets SSAO, glow and brightness from here
	var we := _world_env(get_tree().root if get_tree() else null)
	if we and we.environment:
		we.environment.ssao_enabled = values.ssao; we.environment.glow_enabled = values.glow
		we.environment.tonemap_exposure = 1.05 * values.brightness


func _world_env(n: Node) -> WorldEnvironment:
	if n == null: return null
	if n is WorldEnvironment: return n
	for c in n.get_children():
		var w := _world_env(c)
		if w: return w
	return null


func _apply_audio() -> void:
	_bus("Master", values.volume); _bus("Music", 0.55 * values.music); _bus("Sfx", values.sfx); _bus("Ambience", values.ambience); _bus("Horde", values.sfx); _bus("UI", values.ui_volume)


func _bus(name: String, lin: float) -> void:
	var i := AudioServer.get_bus_index(name)
	if i >= 0: AudioServer.set_bus_volume_db(i, linear_to_db(maxf(lin, 0.0001)))


func _focus(on: bool) -> void:
	if values.get("mute_unfocused", true): AudioServer.set_bus_mute(0, not on)


# ---- controls
## every game action from the web key table, with the player's rebinds on top; leaves other actions alone
func register_actions(force := false) -> void:
	for k in UiLogic.data().get("keys", []):
		var a: String = k.action
		var key: int = binds.get(a, web_code_to_key(k.code))
		if not InputMap.has_action(a): InputMap.add_action(a)
		elif not force and not binds.has(a) and not _ours(a): continue
		_set_key(a, key)
		if a == "sprint": _add_key(a, KEY_SHIFT)  # either shift, as on the web
	for a in MOUSE_ACTIONS:
		if not InputMap.has_action(a):
			InputMap.add_action(a)
			var ev := InputEventMouseButton.new(); ev.button_index = MOUSE_ACTIONS[a]; InputMap.action_add_event(a, ev)
	for i in range(1, 7):
		for a in ["belt_%d" % i, "slot_%d" % i]:
			if not InputMap.has_action(a):
				InputMap.add_action(a); _add_key(a, KEY_0 + i)
	if not InputMap.has_action("pause"):
		InputMap.add_action("pause"); _add_key("pause", KEY_ESCAPE)


func _ours(a: String) -> bool:
	for ev in InputMap.action_get_events(a):
		if ev.has_meta("z1"): return true
	return InputMap.action_get_events(a).is_empty()


func _set_key(a: String, key: int) -> void:
	if not InputMap.has_action(a): InputMap.add_action(a)
	for ev in InputMap.action_get_events(a):
		if ev is InputEventKey: InputMap.action_erase_event(a, ev)
	if key != KEY_NONE: _add_key(a, key)
	if ALIASES.has(a): _set_key(ALIASES[a], key)


func _add_key(a: String, key: int) -> void:
	var ev := InputEventKey.new(); ev.physical_keycode = key; ev.set_meta("z1", true)
	InputMap.action_add_event(a, ev)


## the key an action is on now
func key_for(action: String) -> int:
	if not InputMap.has_action(action): return KEY_NONE
	for ev in InputMap.action_get_events(action):
		if ev is InputEventKey: return ev.physical_keycode if ev.physical_keycode else ev.keycode
	return KEY_NONE


func key_name(action: String) -> String:
	var k := key_for(action)
	return "?" if k == KEY_NONE else OS.get_keycode_string(k)


## put an action on a key; any other game action on that key gives it up. Returns the action that lost it, or ""
func rebind(action: String, key: int) -> String:
	var lost := ""
	for k in UiLogic.data().get("keys", []):
		if k.action != action and key_for(k.action) == key:
			lost = k.action; binds[lost] = KEY_NONE; _set_key(lost, KEY_NONE)
	binds[action] = key; _set_key(action, key); save(); changed.emit("keys")
	return lost


func reset_keys() -> void:
	binds = {}; register_actions(true); save(); changed.emit("keys")


## KeyboardEvent.code from the web key table -> Godot key
static func web_code_to_key(code: String) -> int:
	if code.begins_with("Key") and code.length() == 4: return OS.find_keycode_from_string(code.substr(3))
	if code.begins_with("Digit"): return KEY_0 + int(code.substr(5))
	return {"ShiftLeft": KEY_SHIFT, "ShiftRight": KEY_SHIFT, "Space": KEY_SPACE, "Tab": KEY_TAB, "Enter": KEY_ENTER, "Delete": KEY_DELETE,
		"Escape": KEY_ESCAPE, "ControlLeft": KEY_CTRL, "AltLeft": KEY_ALT, "Backspace": KEY_BACKSPACE}.get(code, KEY_NONE)
