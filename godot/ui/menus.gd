class_name Menus
extends CanvasLayer
## The full-screen states, worded and styled like the web build's (client/src/ui/screens.js): title, pause, settings,
## death, notice and "Click to look around". Settings has four pages: Picture, Camera, Controls and Sound.
##
## Signals tell the game what the player chose; nothing here touches the world or the network.

signal play_pressed(player_name: String)
signal resume_pressed
signal journal_pressed
signal quit_pressed
signal respawn_pressed(at: String)
signal settings_closed

var root: Control
var u := 18.0
var title: Control
var title_name: LineEdit
var title_go: Button
var title_bar: ProgressBar
var title_err: Label
var title_strip: NoiseStrip
var pause: Control
var settings: Control
var settings_pages: Dictionary = {}
var settings_tabs: HBoxContainer
var death: Control
var death_box: VBoxContainer
var notice: Control
var notice_box: VBoxContainer
var resume: Control
var paused := false
var _rows: Array = []      # [key, refresh callable]
var _rebinding := ""
var _rebind_label: Label
var _title_t := 0.0
var _page := "picture"


func _ready() -> void:
	layer = 20
	process_mode = Node.PROCESS_MODE_ALWAYS
	root = Control.new(); root.set_anchors_preset(Control.PRESET_FULL_RECT); root.mouse_filter = Control.MOUSE_FILTER_IGNORE; add_child(root)
	u = UiStyle.u(get_viewport().get_visible_rect().size)
	root.theme = UiStyle.menu_theme(u)
	_build_title(); _build_pause(); _build_settings(); _build_death(); _build_notice(); _build_resume()
	var gs := _gs()
	if gs: gs.changed.connect(func(_k): _refresh())


func _gs() -> Node:
	return get_node_or_null("/root/GameSettings")


func _process(dt: float) -> void:
	if title.visible:
		_title_t -= dt
		if _title_t <= 0:
			_title_t = 1.6 + randf() * 2.6; title_strip.pulse(260.0 if randf() < 0.2 else 6 + randf() * 26)
		title_strip.step(dt)


# ---- building blocks
func _screen(bg: Color, centred := true) -> Control:
	var s := ColorRect.new(); s.color = bg; s.set_anchors_preset(Control.PRESET_FULL_RECT); s.visible = false; s.mouse_filter = Control.MOUSE_FILTER_STOP
	root.add_child(s)
	if centred:
		var c := CenterContainer.new(); c.set_anchors_preset(Control.PRESET_FULL_RECT); s.add_child(c)
	return s


func _inner(s: Control, width: float) -> VBoxContainer:
	var v := VBoxContainer.new(); v.custom_minimum_size.x = minf(width, get_viewport().get_visible_rect().size.x * 0.92)
	v.add_theme_constant_override("separation", int(u * 1.4)); s.get_child(0).add_child(v)
	return v


func _h1(t: String, scale := 4.4) -> Label:
	var l := Label.new(); l.text = t; l.add_theme_font_override("font", UiStyle.stencil()); l.add_theme_font_size_override("font_size", int(u * scale))
	l.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	return l


func _p(t: String, color := UiStyle.CHALK, scale := 1.0) -> Label:
	var l := Label.new(); l.text = t; l.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART; l.add_theme_color_override("font_color", color)
	l.add_theme_font_size_override("font_size", int(u * scale))
	return l


## a big text button like .stack button
func _stack_button(t: String, cb: Callable) -> Button:
	var b := Button.new(); b.text = t; b.alignment = HORIZONTAL_ALIGNMENT_LEFT; b.add_theme_font_override("font", UiStyle.text(600)); b.add_theme_font_size_override("font_size", int(u * 1.55))
	b.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN; b.pressed.connect(cb); b.pressed.connect(func(): _click())
	return b


## a filled button like .btn / .go
func _btn(t: String, cb: Callable, big := false, bg := UiStyle.CHALK, fg := UiStyle.NIGHT) -> Button:
	var b := Button.new(); b.text = t; b.pressed.connect(cb); b.pressed.connect(func(): _click())
	var n := UiStyle.flat(bg, 0, Color.TRANSPARENT, 2); n.content_margin_left = u * (1.3 if big else 0.95); n.content_margin_right = n.content_margin_left; n.content_margin_top = u * 0.45; n.content_margin_bottom = u * 0.45
	var h := n.duplicate(); h.bg_color = Color.WHITE if bg == UiStyle.CHALK else bg.lightened(0.12)
	var d := n.duplicate(); d.bg_color = Color(bg, 0.25)
	var f := n.duplicate(); f.border_width_bottom = 2; f.border_color = UiStyle.TAPE
	b.add_theme_stylebox_override("normal", n); b.add_theme_stylebox_override("hover", h); b.add_theme_stylebox_override("pressed", h); b.add_theme_stylebox_override("focus", f); b.add_theme_stylebox_override("disabled", d)
	for c in ["font_color", "font_hover_color", "font_pressed_color", "font_focus_color"]: b.add_theme_color_override(c, fg)
	b.add_theme_color_override("font_disabled_color", UiStyle.CHALK)
	b.add_theme_font_override("font", UiStyle.stencil() if big else UiStyle.text(600)); b.add_theme_font_size_override("font_size", int(u * (1.6 if big else 1.0)))
	b.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
	return b


func _click() -> void:
	var a := get_node_or_null("/root/GameAudio")
	if a: a.ui("page", 0.35)


# ---- title
func _build_title() -> void:
	var s := ColorRect.new(); s.set_anchors_preset(Control.PRESET_FULL_RECT); s.material = _title_shade(); s.color = Color(20 / 255.0, 23 / 255.0, 17 / 255.0, 1)
	root.add_child(s); title = s
	var m := MarginContainer.new(); m.set_anchors_preset(Control.PRESET_FULL_RECT)
	for side in ["left", "right"]: m.add_theme_constant_override("margin_" + side, int(u * 6))
	m.add_theme_constant_override("margin_bottom", int(u * 2.2)); s.add_child(m)
	var col := VBoxContainer.new(); m.add_child(col)
	var mid := VBoxContainer.new(); mid.size_flags_vertical = Control.SIZE_EXPAND_FILL; mid.alignment = BoxContainer.ALIGNMENT_CENTER; mid.add_theme_constant_override("separation", int(u * 1.5)); col.add_child(mid)
	var h := _h1("Hush", 11.5); mid.add_child(h)
	title_strip = NoiseStrip.new(); title_strip.marks = false; title_strip.max_pulses = 40; title_strip.gain = 1.5; title_strip.custom_minimum_size.y = u * 13; mid.add_child(title_strip)
	var lede := _p("Every sound you make travels a set distance, and everything dead inside it turns to look. Walk, and 7 metres hear you. Fire a rifle, and 260 do.", UiStyle.CHALK, 1.42)
	lede.custom_minimum_size.x = u * 1.42 * 25 * 0.55; lede.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN; lede.add_theme_font_override("font", UiStyle.text(400)); mid.add_child(lede)
	var form := HBoxContainer.new(); form.add_theme_constant_override("separation", int(u * 0.8)); mid.add_child(form)
	var lab := VBoxContainer.new(); lab.add_child(_p("Name", UiStyle.CHALK_DIM)); form.add_child(lab)
	title_name = LineEdit.new(); title_name.max_length = 20; title_name.placeholder_text = "Your name"; title_name.custom_minimum_size.x = u * 1.5 * 13 * 0.5
	title_name.add_theme_font_size_override("font_size", int(u * 1.5)); lab.add_child(title_name)
	var gs := _gs(); if gs: title_name.text = str(gs.get_value("name"))
	title_name.text_changed.connect(func(_t): title_strip.pulse(18 + randf() * 60, 0.8); var a := get_node_or_null("/root/GameAudio"); if a: a.ui("pencil", 0.5))
	title_name.text_submitted.connect(func(_t): _go())
	var gocol := VBoxContainer.new(); gocol.alignment = BoxContainer.ALIGNMENT_END; form.add_child(gocol)
	title_go = _btn("Loading", _go, true); title_go.disabled = true; title_go.custom_minimum_size.x = u * 1.6 * 9 * 0.6; gocol.add_child(title_go)
	title_bar = ProgressBar.new(); title_bar.show_percentage = false; title_bar.max_value = 1; title_bar.custom_minimum_size = Vector2(0, 4)
	title_bar.add_theme_stylebox_override("fill", UiStyle.flat(UiStyle.TAPE)); title_bar.add_theme_stylebox_override("background", UiStyle.flat(Color(0, 0, 0, 0))); gocol.add_child(title_bar)
	title_err = _p("", Color("#f0a08e")); mid.add_child(title_err)
	var foot := HBoxContainer.new(); foot.add_theme_constant_override("separation", int(u * 2)); col.add_child(foot)
	var link := Button.new(); link.text = "Settings and controls"; link.add_theme_font_override("font", UiStyle.text(600)); link.pressed.connect(open_settings); foot.add_child(link)
	var hp := _p("Headphones recommended. You will hear them before you see them.", UiStyle.CHALK_DIM); hp.autowrap_mode = TextServer.AUTOWRAP_OFF; foot.add_child(hp)


## dark on the left where the words are, clear on the right where the world shows
static func _title_shade() -> ShaderMaterial:
	var sh := Shader.new()
	sh.code = "shader_type canvas_item;\nvoid fragment() { float a = mix(0.9, 0.66, smoothstep(0.0, 0.38, UV.x)); a = mix(a, 0.08, smoothstep(0.38, 0.7, UV.x)); a = max(a, smoothstep(0.62, 1.0, UV.y) * 0.8); COLOR = vec4(COLOR.rgb, a); }"
	var m := ShaderMaterial.new(); m.shader = sh; return m


func _go() -> void:
	if title_go.disabled: return
	var n := title_name.text.strip_edges(); if n == "": n = "Survivor"
	var gs := _gs(); if gs: gs.set_value("name", n)
	play_pressed.emit(n)


## loading progress on the Play button, 0..1
func title_progress(f: float, label := "") -> void:
	title_bar.value = f; title_go.tooltip_text = label
	if title_go.disabled: title_go.text = "Loading %d%%" % int(floor(f * 100))


func title_ready() -> void:
	title_go.disabled = false; title_go.text = "Play"; title_bar.visible = false


func title_waiting(t: String) -> void:
	title_go.disabled = t != ""; title_go.text = t if t != "" else "Play"


func title_fail(t: String) -> void:
	title_err.text = t


func show_title(on: bool) -> void:
	title.visible = on
	if on: title_name.grab_focus()


# ---- pause
func _build_pause() -> void:
	pause = _screen(Color(20 / 255.0, 23 / 255.0, 17 / 255.0, 0.84))
	var v := _inner(pause, u * 34)
	v.add_child(_h1("Stay low")); v.add_child(_p("The world does not stop while this is open."))
	var st := VBoxContainer.new(); st.add_theme_constant_override("separation", int(u * 0.55)); v.add_child(st)
	st.add_child(_stack_button("Back to it", func(): close_all(); resume_pressed.emit()))
	st.add_child(_stack_button("Journal", func(): journal_pressed.emit()))
	st.add_child(_stack_button("Settings and controls", open_settings))
	st.add_child(_stack_button("Leave the valley", func(): quit_pressed.emit()))


func open_pause() -> void:
	paused = true; pause.visible = true; pause.get_child(0).get_child(0).get_child(2).get_child(0).grab_focus()


func close_all() -> void:
	paused = false; pause.visible = false
	if settings.visible: close_settings()


## the layer that owns the keyboard, or null while playing
func top() -> Control:
	if settings.visible: return settings
	if death.visible: return death
	if notice.visible: return notice
	if paused: return pause
	return null


# ---- settings
func _build_settings() -> void:
	settings = _screen(Color(22 / 255.0, 25 / 255.0, 19 / 255.0, 0.975))
	var v := _inner(settings, u * 58)
	v.add_child(_h1("Settings"))
	settings_tabs = HBoxContainer.new(); settings_tabs.add_theme_constant_override("separation", int(u * 1.1)); v.add_child(settings_tabs)
	var body := ScrollContainer.new(); body.custom_minimum_size.y = minf(u * 26, get_viewport().get_visible_rect().size.y * 0.6); body.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED; v.add_child(body)
	var pages := VBoxContainer.new(); pages.size_flags_horizontal = Control.SIZE_EXPAND_FILL; body.add_child(pages)
	for pg in [["picture", "Picture"], ["camera", "Camera"], ["controls", "Controls"], ["sound", "Sound"]]:
		var tab := Button.new(); tab.text = pg[1]; tab.toggle_mode = true; tab.add_theme_font_override("font", UiStyle.text(600))
		tab.pressed.connect(_show_page.bind(pg[0])); settings_tabs.add_child(tab)
		var box := VBoxContainer.new(); box.add_theme_constant_override("separation", int(u * 0.35)); box.size_flags_horizontal = Control.SIZE_EXPAND_FILL; pages.add_child(box)
		settings_pages[pg[0]] = box
	var P: VBoxContainer = settings_pages.picture
	_seg(P, "quality", "Picture", [["low", "Low"], ["medium", "Medium"], ["high", "High"]])
	_seg(P, "window", "Window", [["windowed", "Window"], ["borderless", "Borderless"], ["fullscreen", "Full screen"]])
	_seg(P, "vsync", "Vertical sync", [[true, "On"], [false, "Off"]])
	_range(P, "fps_cap", "Frame limit", 0, 240, 10, func(x): return "Off" if x == 0 else "%d" % x)
	_range(P, "render_scale", "Render scale", 0.5, 1.0, 0.05, func(x): return "%d%%" % int(round(x * 100)))
	_seg(P, "msaa", "Smooth edges", [[0, "Off"], [2, "2x"], [4, "4x"], [8, "8x"]])
	_seg(P, "fxaa", "Soften jaggies", [[true, "On"], [false, "Off"]])
	_seg(P, "shadows", "Shadows", [["off", "Off"], ["low", "Low"], ["medium", "Medium"], ["high", "High"]])
	_seg(P, "ssao", "Contact shadows", [[true, "On"], [false, "Off"]])
	_seg(P, "glow", "Glow", [[true, "On"], [false, "Off"]])
	_range(P, "view_distance", "View distance", 0.5, 1.5, 0.05, func(x): return "%d%%" % int(round(x * 100)))
	_range(P, "brightness", "Brightness", 0.6, 1.4, 0.02, func(x): return "%d%%" % int(round(x * 100)))
	var C: VBoxContainer = settings_pages.camera
	_range(C, "fov", "Field of view", 55, 95, 1, func(x): return "%d" % x)
	_seg(C, "view", "Camera", [["third", "Over the shoulder"], ["first", "First person"]])
	_seg(C, "shoulder", "Shoulder", [["right", "Right"], ["left", "Left"]])
	_range(C, "head_bob", "Head bob", 0, 1, 0.05, func(x): return "%d%%" % int(round(x * 100)))
	_range(C, "sens", "Mouse speed", 0.2, 3, 0.05, func(x): return "%.2f" % x)
	_range(C, "aim_sens", "Aiming speed", 0.3, 1.0, 0.05, func(x): return "%d%%" % int(round(x * 100)))
	_seg(C, "invert", "Look up with", [[false, "Mouse up"], [true, "Mouse down"]])
	var K: VBoxContainer = settings_pages.controls
	_seg(K, "toggle_crouch", "Crouch", [[true, "Press to toggle"], [false, "Hold"]])
	_seg(K, "toggle_aim", "Aim", [[false, "Hold"], [true, "Press to toggle"]])
	_rebind_label = _p("", UiStyle.TAPE); K.add_child(_rebind_label)
	for k in UiLogic.data().get("keys", []): _key_row(K, k.action, k.label)
	for mh in UiLogic.data().get("mouseHelp", []):
		var r := HBoxContainer.new(); r.add_theme_constant_override("separation", int(u * 0.9)); var cap := _cap(mh[0]); cap.custom_minimum_size.x = u * 9; r.add_child(cap); r.add_child(_p(mh[1])); K.add_child(r)
	var kb := _btn("Put every key back", func(): var gs := _gs(); if gs: gs.reset_keys(), false, UiStyle.INK, UiStyle.PAPER); K.add_child(kb)
	var S: VBoxContainer = settings_pages.sound
	var pct := func(x): return "%d%%" % int(round(x * 100))
	_range(S, "volume", "Volume", 0, 1, 0.02, pct)
	_range(S, "music", "Music", 0, 1, 0.02, pct)
	_range(S, "sfx", "Effects", 0, 1, 0.02, pct)
	_range(S, "ambience", "Surroundings", 0, 1, 0.02, pct)
	_range(S, "ui_volume", "Menus", 0, 1, 0.02, pct)
	_seg(S, "mute_unfocused", "In the background", [[true, "Silent"], [false, "Keep playing"]])
	var foot := HBoxContainer.new(); foot.add_theme_constant_override("separation", int(u)); v.add_child(foot)
	foot.add_child(_btn("Done", close_settings, true))
	foot.add_child(_btn("Defaults", func(): var gs := _gs(); if gs: gs.reset_all(), false, Color(UiStyle.CHALK, 0.12), UiStyle.CHALK))
	_show_page("picture")


func _show_page(p: String) -> void:
	_page = p
	for k in settings_pages: settings_pages[k].visible = k == p
	var i := 0
	for k in settings_pages:
		var t: Button = settings_tabs.get_child(i); t.button_pressed = k == p
		t.add_theme_color_override("font_color", UiStyle.CHALK if k == p else UiStyle.CHALK_DIM)
		t.add_theme_stylebox_override("normal", UiStyle.flat(Color.TRANSPARENT, 3, UiStyle.TAPE) if k == p else StyleBoxEmpty.new()); i += 1


func _opt_row(parent: Control, label: String) -> HBoxContainer:
	var r := HBoxContainer.new(); r.add_theme_constant_override("separation", int(u * 0.9)); r.custom_minimum_size.y = u * 2.5
	var l := _p(label); l.custom_minimum_size.x = u * 9; l.autowrap_mode = TextServer.AUTOWRAP_OFF; r.add_child(l); parent.add_child(r)
	return r


## a slider row like .opt input[type=range]
func _range(parent: Control, key: String, label: String, lo: float, hi: float, stp: float, fmt: Callable) -> HSlider:
	var r := _opt_row(parent, label); var gs := _gs()
	var s := HSlider.new(); s.min_value = lo; s.max_value = hi; s.step = stp; s.size_flags_horizontal = Control.SIZE_EXPAND_FILL; s.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	var out := _p(""); out.custom_minimum_size.x = u * 3.4; out.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	var refresh := func():
		var v = gs.get_value(key) if gs else lo
		s.set_value_no_signal(float(v)); out.text = fmt.call(v)
	s.value_changed.connect(func(x):
		var val = int(x) if gs and gs.DEFAULTS.get(key) is int else x
		if gs: gs.set_value(key, val)
		out.text = fmt.call(val))
	r.add_child(s); r.add_child(out); refresh.call(); _rows.append([key, refresh])
	return s


## a choice row like .seg: one button per option, the chosen one filled
func _seg(parent: Control, key: String, label: String, opts: Array) -> void:
	var r := _opt_row(parent, label); var row := HBoxContainer.new(); row.add_theme_constant_override("separation", 2); r.add_child(row)
	var gs := _gs(); var buttons: Array = []
	for o in opts:
		var b := Button.new(); b.text = o[1]; b.toggle_mode = true; b.focus_mode = Control.FOCUS_ALL
		b.pressed.connect(func(): if gs: gs.set_value(key, o[0]))
		row.add_child(b); buttons.append([b, o[0]])
	var refresh := func():
		var cur = gs.get_value(key) if gs else null
		for e in buttons:
			var on: bool = cur == e[1]; var b: Button = e[0]; b.set_pressed_no_signal(on)
			var sb := UiStyle.flat(UiStyle.CHALK if on else Color(UiStyle.CHALK, 0.08), 0, Color.TRANSPARENT, 2); sb.content_margin_left = u * 0.7; sb.content_margin_right = u * 0.7; sb.content_margin_top = u * 0.25; sb.content_margin_bottom = u * 0.25
			for st in ["normal", "pressed", "hover", "hover_pressed"]: b.add_theme_stylebox_override(st, sb)
			var f := sb.duplicate(); f.border_width_bottom = 2; f.border_color = UiStyle.TAPE; b.add_theme_stylebox_override("focus", f)
			for c in ["font_color", "font_pressed_color", "font_hover_color", "font_focus_color", "font_hover_pressed_color"]: b.add_theme_color_override(c, UiStyle.NIGHT if on else UiStyle.CHALK)
	refresh.call(); _rows.append([key, refresh])


func _cap(t: String) -> Label:
	var l := Label.new(); l.text = t; l.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	l.add_theme_color_override("font_color", UiStyle.NIGHT); l.add_theme_font_override("font", UiStyle.text(600))
	var s := UiStyle.flat(UiStyle.CHALK, 2, Color("#82846f"), 3); s.content_margin_left = u * 0.45; s.content_margin_right = u * 0.45
	l.add_theme_stylebox_override("normal", s); l.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN; l.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	return l


## one control: its key cap (click it, then press a key) and what it does
func _key_row(parent: Control, action: String, label: String) -> void:
	var r := HBoxContainer.new(); r.add_theme_constant_override("separation", int(u * 0.9)); parent.add_child(r)
	var b := Button.new(); b.custom_minimum_size.x = u * 9; b.alignment = HORIZONTAL_ALIGNMENT_LEFT; r.add_child(b)
	r.add_child(_p(label))
	var gs := _gs()
	var refresh := func():
		var waiting := _rebinding == action
		b.text = "Press a key" if waiting else (gs.key_name(action) if gs else "?")
		var sb := UiStyle.flat(UiStyle.TAPE if waiting else UiStyle.CHALK, 2, Color("#82846f"), 3); sb.content_margin_left = u * 0.45; sb.content_margin_right = u * 0.45
		for st in ["normal", "hover", "pressed", "focus"]: b.add_theme_stylebox_override(st, sb)
		for c in ["font_color", "font_hover_color", "font_pressed_color", "font_focus_color"]: b.add_theme_color_override(c, UiStyle.NIGHT)
	b.pressed.connect(func(): _rebinding = action; _rebind_label.text = "Press the key for: %s. Escape keeps the old one." % label; _refresh())
	refresh.call(); _rows.append(["keys", refresh])


func _refresh() -> void:
	for r in _rows: r[1].call()


func open_settings() -> void:
	pause.visible = false; settings.visible = true; _refresh(); (settings_tabs.get_child(0) as Control).grab_focus()


func close_settings() -> void:
	_rebinding = ""; _rebind_label.text = ""
	settings.visible = false
	var gs := _gs(); if gs: gs.save()
	settings_closed.emit()
	if paused: pause.visible = true


func _input(e: InputEvent) -> void:
	if _rebinding != "" and e is InputEventKey and e.pressed and not e.echo:
		get_viewport().set_input_as_handled()
		var a := _rebinding; _rebinding = ""
		if e.physical_keycode == KEY_ESCAPE: _rebind_label.text = ""
		else:
			var gs := _gs(); var lost := ""
			if gs: lost = gs.rebind(a, e.physical_keycode)
			_rebind_label.text = ("%s no longer has a key." % _label_of(lost)) if lost != "" else ""
		_refresh()
		return
	if e.is_action_pressed("ui_cancel") and settings.visible: get_viewport().set_input_as_handled(); close_settings()


func _label_of(action: String) -> String:
	for k in UiLogic.data().get("keys", []):
		if k.action == action: return k.label
	return action


# ---- death
func _build_death() -> void:
	death = _screen(Color(30 / 255.0, 8 / 255.0, 6 / 255.0, 0.82))
	death_box = _inner(death, u * 40)


## m: {days, by, kills}; beds: [{id, name}] places the player can wake
func show_death(m: Dictionary, beds: Array = []) -> void:
	for c in death_box.get_children(): c.free()
	var d := float(m.get("days", 0)); var whole := int(floor(d)); var hours := int(round((d - whole) * 24))
	var lasted := (UiLogic.plural(whole, "day") + (" and %s" % UiLogic.plural(hours, "hour") if hours else "")) if whole else (UiLogic.plural(hours, "hour") if hours else "less than an hour")
	death_box.add_child(_h1("You lasted %s" % lasted))
	var by := str(m.get("by", "")); var kills = m.get("kills", 0); var ks := str(kills) if kills else "none"
	death_box.add_child(_p(("Killed by %s." % by if by != "" else "Nobody saw what happened.") + (" You put down %s of them first." % ks if by == "the dead" else " You put down %s of the dead." % ks)))
	death_box.add_child(_p("What you carried is still on your body, where you fell.", UiStyle.CHALK_DIM))
	var wake := VBoxContainer.new(); wake.add_theme_constant_override("separation", int(u * 0.5)); death_box.add_child(wake)
	var all: Array = [_btn("Start again on the west road", func(): respawn_pressed.emit("coast"))]
	for b in beds: all.append(_btn("Wake at your %s" % b.name, func(): respawn_pressed.emit(str(b.id))))
	for b in all: b.disabled = true; wake.add_child(b)
	death.visible = true
	get_tree().create_timer(2.1, true).timeout.connect(func():
		for b in all: if is_instance_valid(b): b.disabled = false
		if is_instance_valid(all[0]): all[0].grab_focus())


func hide_death() -> void:
	death.visible = false


# ---- notice
func _build_notice() -> void:
	notice = _screen(Color(20 / 255.0, 23 / 255.0, 17 / 255.0, 0.84))
	notice_box = _inner(notice, u * 34)


## a message such as "Lost connection", with an optional [label, callable] action
func show_notice(t: String, text: String, action: Array = []) -> void:
	for c in notice_box.get_children(): c.free()
	notice_box.add_child(_h1(t)); notice_box.add_child(_p(text))
	if action.size() == 2: notice_box.add_child(_btn(action[0], action[1], true))
	notice.visible = true


func hide_notice() -> void:
	notice.visible = false


# ---- resume
func _build_resume() -> void:
	resume = Control.new(); resume.set_anchors_preset(Control.PRESET_FULL_RECT); resume.visible = false; root.add_child(resume)
	var c := CenterContainer.new(); c.set_anchors_preset(Control.PRESET_FULL_RECT); c.mouse_filter = Control.MOUSE_FILTER_IGNORE; resume.add_child(c)
	var b := _btn("Click to look around", func(): resume_pressed.emit(), false, Color(20 / 255.0, 23 / 255.0, 17 / 255.0, 0.7), UiStyle.CHALK)
	c.add_child(b)


func show_resume(on: bool) -> void:
	resume.visible = on
