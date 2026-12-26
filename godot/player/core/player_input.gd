class_name PlayerInput
extends RefCounted
## The web client's keys (client/src/input.js), as Godot input actions. Physical keys, so WASD stays put on
## AZERTY and other layouts. Actions that a project already defines are left alone, so the menus module can
## offer rebinding without this undoing it.

const KEYS := {
	"move_forward": KEY_W, "move_back": KEY_S, "move_left": KEY_A, "move_right": KEY_D,
	"sprint": KEY_SHIFT, "crouch": KEY_C, "jump": KEY_SPACE, "interact": KEY_E, "reload": KEY_R,
	"light": KEY_F, "fire_mode": KEY_V, "empty_hands": KEY_X, "swap_shoulder": KEY_Q, "toggle_view": KEY_T,
	"slot_1": KEY_1, "slot_2": KEY_2, "slot_3": KEY_3, "slot_4": KEY_4, "slot_5": KEY_5, "slot_6": KEY_6,
}
const BUTTONS := {"fire": MOUSE_BUTTON_LEFT, "aim": MOUSE_BUTTON_RIGHT, "slot_prev": MOUSE_BUTTON_WHEEL_UP, "slot_next": MOUSE_BUTTON_WHEEL_DOWN}


static func ensure_actions() -> void:
	for a in KEYS:
		if InputMap.has_action(a): continue
		InputMap.add_action(a)
		var e := InputEventKey.new(); e.physical_keycode = KEYS[a]; InputMap.action_add_event(a, e)
	for a in BUTTONS:
		if InputMap.has_action(a): continue
		InputMap.add_action(a)
		var m := InputEventMouseButton.new(); m.button_index = BUTTONS[a]; InputMap.action_add_event(a, m)
