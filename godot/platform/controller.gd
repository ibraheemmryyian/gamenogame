extends Node
## Controller support (Xbox, PlayStation and other pads Godot knows). Adds pad buttons and sticks to the game's input
## actions under both the Keys names and the player module's names, so rebinding keys in Settings never removes them.
## The right stick turns the camera by sending mouse motion, so every camera that reads the mouse works with a pad.
## A pad button pressed while the game is not grabbing the mouse grabs it, like clicking into the game.

const META := "z1pad"
const DEADZONE := 0.18
const LOOK_SPEED := 1100.0    # pixels of mouse motion per second at full stick, before the sensitivity setting
const LOOK_CURVE := 1.8       # >1 gives fine aim near the centre and fast turns at the edge

## action -> pad buttons. Several names point to the same thing: Keys uses forward/view/mode, the player module move_forward/toggle_view/fire_mode.
const BUTTONS := {
	"jump": [JOY_BUTTON_A], "crouch": [JOY_BUTTON_B], "reload": [JOY_BUTTON_X], "interact": [JOY_BUTTON_Y],
	"sprint": [JOY_BUTTON_LEFT_STICK], "shoulder": [JOY_BUTTON_RIGHT_STICK], "swap_shoulder": [JOY_BUTTON_RIGHT_STICK],
	"slot_prev": [JOY_BUTTON_LEFT_SHOULDER], "slot_next": [JOY_BUTTON_RIGHT_SHOULDER],
	"belt_prev": [JOY_BUTTON_LEFT_SHOULDER], "belt_next": [JOY_BUTTON_RIGHT_SHOULDER],
	"light": [JOY_BUTTON_DPAD_UP], "view": [JOY_BUTTON_DPAD_DOWN], "toggle_view": [JOY_BUTTON_DPAD_DOWN],
	"map": [JOY_BUTTON_DPAD_LEFT], "mode": [JOY_BUTTON_DPAD_RIGHT], "fire_mode": [JOY_BUTTON_DPAD_RIGHT],
	"pack": [JOY_BUTTON_BACK], "pause": [JOY_BUTTON_START],
}
## action -> [axis, direction]. Triggers are axes that only go positive.
const AXES := {
	"forward": [JOY_AXIS_LEFT_Y, -1.0], "back": [JOY_AXIS_LEFT_Y, 1.0], "left": [JOY_AXIS_LEFT_X, -1.0], "right": [JOY_AXIS_LEFT_X, 1.0],
	"move_forward": [JOY_AXIS_LEFT_Y, -1.0], "move_back": [JOY_AXIS_LEFT_Y, 1.0], "move_left": [JOY_AXIS_LEFT_X, -1.0], "move_right": [JOY_AXIS_LEFT_X, 1.0],
	"fire": [JOY_AXIS_TRIGGER_RIGHT, 1.0], "aim": [JOY_AXIS_TRIGGER_LEFT, 1.0],
}

var look_speed_scale := 1.0   # multiplied with GameSettings "sens" when that setting exists
var _action_count := -1
var _check_in := 0.0


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	Input.joy_connection_changed.connect(_on_joy)
	bind_all()


## Adds pad events to every known action that exists now. Safe to call again: an action that already has ours is skipped.
func bind_all() -> int:
	var added := 0
	for a in BUTTONS:
		if not InputMap.has_action(a) or _has_pad(a): continue
		for b in BUTTONS[a]:
			var e := InputEventJoypadButton.new(); e.button_index = b; e.device = -1; e.set_meta(META, true)
			InputMap.action_add_event(a, e)
		added += 1
	for a in AXES:
		if not InputMap.has_action(a) or _has_pad(a): continue
		var m := InputEventJoypadMotion.new(); m.axis = AXES[a][0]; m.axis_value = AXES[a][1]; m.device = -1; m.set_meta(META, true)
		InputMap.action_add_event(a, m)
		if InputMap.action_get_deadzone(a) < 0.25: InputMap.action_set_deadzone(a, 0.25)
		added += 1
	_action_count = InputMap.get_actions().size()
	return added


func _has_pad(a: String) -> bool:
	for e in InputMap.action_get_events(a):
		if e.has_meta(META): return true
	return false


func _on_joy(device: int, connected: bool) -> void:
	if connected: print("Controller connected: %s" % Input.get_joy_name(device))
	bind_all()


## A stick value with the dead zone removed and the response curve applied.
static func shape(v: Vector2, deadzone := DEADZONE, curve := LOOK_CURVE) -> Vector2:
	var l := v.length()
	if l <= deadzone: return Vector2.ZERO
	var t := minf(1.0, (l - deadzone) / (1.0 - deadzone))
	return v / l * pow(t, curve)


func _process(dt: float) -> void:
	# modules register their actions after the autoloads, so look for new ones now and then
	_check_in -= dt
	if _check_in <= 0.0:
		_check_in = 0.5
		if InputMap.get_actions().size() != _action_count: bind_all()
	if Input.get_connected_joypads().is_empty() or Input.mouse_mode != Input.MOUSE_MODE_CAPTURED: return
	var s := shape(Vector2(Input.get_joy_axis(_pad(), JOY_AXIS_RIGHT_X), Input.get_joy_axis(_pad(), JOY_AXIS_RIGHT_Y)))
	if s == Vector2.ZERO: return
	var gs := get_node_or_null("/root/GameSettings")
	var sens := 1.0
	if gs != null and gs.has_method("get_value"):
		var v = gs.get_value("sens")
		if v is float or v is int: sens = float(v)
	var m := InputEventMouseMotion.new()
	m.relative = s * LOOK_SPEED * look_speed_scale * sens * dt
	m.screen_relative = m.relative
	m.position = get_viewport().get_visible_rect().size * 0.5
	Input.parse_input_event(m)


func _input(e: InputEvent) -> void:
	# a pad press while the mouse is free and no menu has focus: grab the mouse, as a click into the game would
	if e is InputEventJoypadButton and e.pressed and Input.mouse_mode != Input.MOUSE_MODE_CAPTURED:
		if (e as InputEventJoypadButton).button_index in [JOY_BUTTON_START, JOY_BUTTON_BACK]: return
		if get_viewport().gui_get_focus_owner() != null: return
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


func _pad() -> int:
	return Input.get_connected_joypads()[0]
