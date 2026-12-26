extends Node
## Autoload "Keys": the input actions, same keys as the web build (client/src/input.js). Physical keys, so layouts don't move WASD.
## Use Input.is_action_pressed("forward") etc. Only the lead edits core/; ask for new actions.

const KEYS := {
	forward = [KEY_W, "Move forward"], back = [KEY_S, "Move back"], left = [KEY_A, "Move left"], right = [KEY_D, "Move right"],
	sprint = [KEY_SHIFT, "Sprint (hold)"], crouch = [KEY_C, "Crouch and sneak"], jump = [KEY_SPACE, "Jump, or climb through a broken window"],
	interact = [KEY_E, "Use, open, pick up, build (hold)"], reload = [KEY_R, "Reload, or rotate a blueprint"], light = [KEY_F, "Flashlight"],
	mode = [KEY_V, "Fire mode"], hands = [KEY_X, "Empty hands"], shoulder = [KEY_Q, "Swap shoulder"], view = [KEY_T, "First person or over the shoulder"],
	pack = [KEY_TAB, "Pack and crafting"], build = [KEY_B, "Building plans"], map = [KEY_M, "Map"], journal = [KEY_J, "Journal"],
	drop = [KEY_G, "Put down what is on your shoulder, hold to throw it"], chat = [KEY_ENTER, "Talk to other players"], demolish = [KEY_DELETE, "Tear down what you are looking at"],
	pause = [KEY_ESCAPE, "Pause"], debug = [KEY_F3, "Show frame rate and debug info"],
}
const MOUSE := {fire = MOUSE_BUTTON_LEFT, aim = MOUSE_BUTTON_RIGHT, slot_prev = MOUSE_BUTTON_WHEEL_UP, slot_next = MOUSE_BUTTON_WHEEL_DOWN}


func _ready() -> void:
	for a in KEYS: _add(a, _key(KEYS[a][0]))
	for a in MOUSE:
		var e := InputEventMouseButton.new(); e.button_index = MOUSE[a]; _add(a, e)
	for i in range(1, 10): _add("slot_%d" % i, _key(KEY_0 + i))


func _key(code: int) -> InputEventKey:
	var e := InputEventKey.new(); e.physical_keycode = code; return e


func _add(action: String, e: InputEvent) -> void:
	if not InputMap.has_action(action): InputMap.add_action(action)
	InputMap.action_add_event(action, e)
