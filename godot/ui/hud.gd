class_name Hud
extends CanvasLayer
## The heads-up display, laid out and worded like the web build's (client/src/ui/hud.js and style.css):
## compass at the top, loudness strip and threat word at the bottom middle, vitals and chat bottom left,
## held item, ammo and the six-slot belt bottom right, crosshair, hit marks and the use prompt in the middle.
##
## Feed it once a frame with update_view(dt, v), where v has the same fields main.js passes the web HUD
## (see godot/ui/README.md). Events: heard(), hitmark(), hurt(), toast(), say(), open_chat().

signal chat_done(text: String)

## false when another module draws the crosshair and hit marker (the player module has its own)
var draw_crosshair := true
## optional: func(item_id: String) -> Texture2D, for item pictures. Without one the belt shows names, as the web does
var icon_provider: Callable

var root: Control
var u := 18.0
var compass: HudCompass
var strip: NoiseStrip
var marks: CentreMarks
var blood: TextureRect
var flash: ColorRect
var shade: TextureRect
var notes: VBoxContainer
var net: Label
var left: VBoxContainer
var chat_box: VBoxContainer
var chat_lines: VBoxContainer
var chat_in: LineEdit
var vitals_box: VBoxContainer
var loud_box: VBoxContainer
var stam: ProgressBar
var metres: Label
var metres_unit: Label
var read_row: HBoxContainer
var out_label: RichTextLabel
var right: VBoxContainer
var mode_label: Label
var held_name: Label
var ammo_row: HBoxContainer
var ammo_num: Label
var ammo_res: Label
var belt: HBoxContainer
var prompt: VBoxContainer
var p_cap: Label
var p_what: Label
var p_detail: Label
var p_hold: ProgressBar
var planbar: PanelContainer
var plan_name: Label
var plan_why: Label
var tags_layer: Control

var loud := 0.0
var peak_t := 0.0
var flash_v := 0.0
var _belt_key := ""
var _vit: Dictionary = {}
var _th_i := -1
var _tag_pool: Array = []
var _chat_open := false
var _visible_hud := true


func _ready() -> void:
	layer = 10
	root = Control.new(); root.name = "HudRoot"; root.set_anchors_preset(Control.PRESET_FULL_RECT); root.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(root)
	_build()
	root.resized.connect(_layout)
	_layout()


func _build() -> void:
	blood = TextureRect.new(); blood.texture = _blood_texture(); blood.stretch_mode = TextureRect.STRETCH_SCALE; blood.modulate.a = 0
	_full(blood); root.add_child(blood)
	shade = TextureRect.new(); var g := Gradient.new(); g.set_color(0, Color(0.055, 0.063, 0.047, 0)); g.set_color(1, Color(0.055, 0.063, 0.047, 0.62))
	var gt := GradientTexture2D.new(); gt.gradient = g; gt.fill_from = Vector2(0, 0); gt.fill_to = Vector2(0, 1); gt.width = 4; gt.height = 64
	shade.texture = gt; shade.stretch_mode = TextureRect.STRETCH_SCALE; shade.mouse_filter = Control.MOUSE_FILTER_IGNORE; root.add_child(shade)
	flash = ColorRect.new(); flash.material = _vignette_material(); flash.color = Color(110 / 255.0, 12 / 255.0, 8 / 255.0, 0.75); flash.modulate.a = 0
	_full(flash); root.add_child(flash)

	compass = HudCompass.new(); root.add_child(compass)
	notes = VBoxContainer.new(); notes.mouse_filter = Control.MOUSE_FILTER_IGNORE; root.add_child(notes)
	net = UiStyle.label("", 16, 500, UiStyle.CHALK_DIM); net.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT; root.add_child(net)

	left = VBoxContainer.new(); left.mouse_filter = Control.MOUSE_FILTER_IGNORE; left.alignment = BoxContainer.ALIGNMENT_END; root.add_child(left)
	chat_box = VBoxContainer.new(); chat_box.mouse_filter = Control.MOUSE_FILTER_IGNORE; left.add_child(chat_box)
	chat_lines = VBoxContainer.new(); chat_lines.mouse_filter = Control.MOUSE_FILTER_IGNORE; chat_box.add_child(chat_lines)
	chat_in = LineEdit.new(); chat_in.max_length = 200; chat_in.placeholder_text = "Say something to everyone, Enter to send"; chat_in.visible = false
	chat_in.add_theme_stylebox_override("normal", UiStyle.flat(Color(20 / 255.0, 23 / 255.0, 17 / 255.0, 0.82), 2, UiStyle.TAPE))
	chat_in.add_theme_stylebox_override("focus", UiStyle.flat(Color(20 / 255.0, 23 / 255.0, 17 / 255.0, 0.82), 2, UiStyle.TAPE))
	chat_in.text_submitted.connect(_chat_sent)
	chat_in.gui_input.connect(_chat_key)
	chat_box.add_child(chat_in)
	vitals_box = VBoxContainer.new(); vitals_box.mouse_filter = Control.MOUSE_FILTER_IGNORE; left.add_child(vitals_box)

	loud_box = VBoxContainer.new(); loud_box.mouse_filter = Control.MOUSE_FILTER_IGNORE; loud_box.alignment = BoxContainer.ALIGNMENT_END; root.add_child(loud_box)
	stam = _bar(UiStyle.CHALK, Color(0, 0, 0, 0)); stam.size_flags_horizontal = Control.SIZE_SHRINK_CENTER; loud_box.add_child(stam)
	read_row = HBoxContainer.new(); read_row.alignment = BoxContainer.ALIGNMENT_CENTER; read_row.mouse_filter = Control.MOUSE_FILTER_IGNORE; loud_box.add_child(read_row)
	metres = UiStyle.label("0", 45); metres.add_theme_font_override("font", UiStyle.stencil()); read_row.add_child(metres)
	metres_unit = UiStyle.label("m", 18, 600); metres_unit.size_flags_vertical = Control.SIZE_SHRINK_END; read_row.add_child(metres_unit)
	strip = NoiseStrip.new(); loud_box.add_child(strip)
	out_label = RichTextLabel.new(); out_label.bbcode_enabled = true; out_label.fit_content = true; out_label.scroll_active = false; out_label.autowrap_mode = TextServer.AUTOWRAP_OFF
	out_label.mouse_filter = Control.MOUSE_FILTER_IGNORE; out_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	out_label.add_theme_color_override("default_color", UiStyle.CHALK_DIM); out_label.add_theme_font_override("normal_font", UiStyle.text(500)); out_label.add_theme_font_override("bold_font", UiStyle.text(600))
	out_label.add_theme_color_override("font_shadow_color", UiStyle.HALO); out_label.add_theme_constant_override("shadow_outline_size", 4)
	loud_box.add_child(out_label)

	right = VBoxContainer.new(); right.mouse_filter = Control.MOUSE_FILTER_IGNORE; right.alignment = BoxContainer.ALIGNMENT_END; root.add_child(right)
	mode_label = UiStyle.label("", 16, 500, UiStyle.CHALK_DIM); mode_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT; right.add_child(mode_label)
	held_name = UiStyle.label("Bare hands", 18, 600); held_name.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT; right.add_child(held_name)
	ammo_row = HBoxContainer.new(); ammo_row.alignment = BoxContainer.ALIGNMENT_END; ammo_row.mouse_filter = Control.MOUSE_FILTER_IGNORE; right.add_child(ammo_row)
	ammo_num = UiStyle.label("", 45); ammo_num.add_theme_font_override("font", UiStyle.stencil()); ammo_row.add_child(ammo_num)
	ammo_res = UiStyle.label("", 23, 500, UiStyle.CHALK_DIM); ammo_res.size_flags_vertical = Control.SIZE_SHRINK_END; ammo_row.add_child(ammo_res)
	belt = HBoxContainer.new(); belt.mouse_filter = Control.MOUSE_FILTER_IGNORE; belt.add_theme_constant_override("separation", 4); right.add_child(belt)

	tags_layer = Control.new(); _full(tags_layer); root.add_child(tags_layer)
	marks = CentreMarks.new(); _full(marks); root.add_child(marks)
	prompt = VBoxContainer.new(); prompt.mouse_filter = Control.MOUSE_FILTER_IGNORE; prompt.alignment = BoxContainer.ALIGNMENT_CENTER; prompt.visible = false; root.add_child(prompt)
	var line := HBoxContainer.new(); line.alignment = BoxContainer.ALIGNMENT_CENTER; line.mouse_filter = Control.MOUSE_FILTER_IGNORE; prompt.add_child(line)
	p_cap = key_cap("E"); line.add_child(p_cap)
	p_what = UiStyle.label("", 23, 600); line.add_child(p_what)
	p_hold = _bar(UiStyle.TAPE, Color(20 / 255.0, 23 / 255.0, 17 / 255.0, 0.7)); p_hold.size_flags_horizontal = Control.SIZE_SHRINK_CENTER; prompt.add_child(p_hold)
	p_detail = UiStyle.label("", 18, 500, UiStyle.CHALK_DIM); p_detail.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER; prompt.add_child(p_detail)
	planbar = PanelContainer.new(); planbar.visible = false; planbar.mouse_filter = Control.MOUSE_FILTER_IGNORE
	var ps := UiStyle.flat(Color(27 / 255.0, 30 / 255.0, 24 / 255.0, 0.86)); ps.set_content_margin_all(12); planbar.add_theme_stylebox_override("panel", ps); root.add_child(planbar)
	var pr := HBoxContainer.new(); pr.add_theme_constant_override("separation", 24); planbar.add_child(pr)
	plan_name = UiStyle.label("", 23); plan_name.add_theme_font_override("font", UiStyle.stencil()); pr.add_child(plan_name)
	for pair in [["fire", "Place"], ["reload", "Turn"], ["aim", "Put away"]]:
		var h := HBoxContainer.new(); h.add_child(key_cap(_action_label(pair[0]))); h.add_child(UiStyle.label(pair[1])); pr.add_child(h)
	plan_why = UiStyle.label("Fits here"); pr.add_child(plan_why)


func _full(c: Control) -> void:
	c.set_anchors_preset(Control.PRESET_FULL_RECT); c.mouse_filter = Control.MOUSE_FILTER_IGNORE


func _bar(fill: Color, back: Color) -> ProgressBar:
	var b := ProgressBar.new(); b.show_percentage = false; b.max_value = 1.0; b.step = 0.001; b.mouse_filter = Control.MOUSE_FILTER_IGNORE
	b.add_theme_stylebox_override("fill", UiStyle.flat(fill)); b.add_theme_stylebox_override("background", UiStyle.flat(back))
	return b


## a keyboard key drawn as a chalk keycap, like .cap
func key_cap(t: String) -> Label:
	var l := Label.new(); l.text = t; l.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER; l.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	l.add_theme_font_override("font", UiStyle.text(600)); l.add_theme_color_override("font_color", UiStyle.NIGHT)
	var s := UiStyle.flat(UiStyle.CHALK, 2, Color("#82846f"), 3); s.content_margin_left = 8; s.content_margin_right = 8; s.content_margin_top = 2; s.content_margin_bottom = 2
	l.add_theme_stylebox_override("normal", s); l.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return l


func _action_label(action: String) -> String:
	match action:
		"fire": return "Left mouse"
		"aim": return "Right mouse"
	var gs := get_node_or_null("/root/GameSettings")
	return gs.key_name(action) if gs else action


## sizes everything from one type step, as the CSS does with --u
func _layout() -> void:
	var vs := root.size
	if vs.x <= 0: return
	u = UiStyle.u(vs); var e := u * 1.7
	var cw := minf(vs.x * 0.44, u * 36)
	compass.position = Vector2((vs.x - cw) / 2, e); compass.size = Vector2(cw, u * 4.1)
	notes.position = Vector2(e, e); notes.size = Vector2(u * 24, vs.y * 0.4); notes.add_theme_constant_override("separation", int(u * 0.45))
	net.position = Vector2(vs.x - e - u * 20, e); net.size = Vector2(u * 20, u * 2); net.add_theme_font_size_override("font_size", int(u * 0.88))
	shade.position = Vector2(0, vs.y * 0.7); shade.size = Vector2(vs.x, vs.y * 0.3)
	left.add_theme_constant_override("separation", int(u * 0.9)); left.size = Vector2(u * 25, vs.y * 0.6); left.position = Vector2(e, vs.y - e - left.size.y)
	chat_in.add_theme_font_size_override("font_size", int(u * 0.88))
	var lw := minf(vs.x * 0.44, u * 40)
	loud_box.size = Vector2(lw, u * 10); loud_box.position = Vector2((vs.x - lw) / 2, vs.y - e - loud_box.size.y)
	stam.custom_minimum_size = Vector2(lw * 0.46, 3)
	metres.add_theme_font_size_override("font_size", int(u * 2.5)); metres_unit.add_theme_font_size_override("font_size", int(u))
	strip.custom_minimum_size = Vector2(lw, u * 5.4); out_label.add_theme_font_size_override("normal_font_size", int(u)); out_label.add_theme_font_size_override("bold_font_size", int(u))
	right.add_theme_constant_override("separation", int(u * 0.3)); right.size = Vector2(u * 3.5 * 6 + 20, u * 10); right.position = Vector2(vs.x - e - right.size.x, vs.y - e - right.size.y)
	mode_label.add_theme_font_size_override("font_size", int(u * 0.88)); held_name.add_theme_font_size_override("font_size", int(u))
	ammo_num.add_theme_font_size_override("font_size", int(u * 2.5)); ammo_res.add_theme_font_size_override("font_size", int(u * 1.28))
	for c in belt.get_children(): (c as Control).custom_minimum_size = Vector2(u * 3.5, u * 3.5)
	p_what.add_theme_font_size_override("font_size", int(u * 1.28)); p_detail.add_theme_font_size_override("font_size", int(u)); p_cap.add_theme_font_size_override("font_size", int(u))
	p_hold.custom_minimum_size = Vector2(u * 11, 4)
	var pw := minf(vs.x * 0.46, u * 34); prompt.size = Vector2(pw, u * 4); prompt.position = Vector2((vs.x - pw) / 2, vs.y * 0.58)
	planbar.reset_size(); planbar.position = Vector2((vs.x - planbar.size.x) / 2, vs.y * 0.64)
	for l in notes.get_children():
		if l is Label: l.add_theme_font_size_override("font_size", int(u))
	marks.view_h = vs.y


# ---- events
## a short line top left; tone "", "bad" or "good" sets the bar colour
func toast(text: String, tone := "") -> void:
	var l := UiStyle.label(text, u); l.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART; l.custom_minimum_size.x = u * 20
	var bar := StyleBoxFlat.new(); bar.bg_color = Color.TRANSPARENT; bar.border_width_left = 3; bar.content_margin_left = 0.7 * u
	bar.border_color = UiStyle.GREASE_LIT if tone == "bad" else (UiStyle.TAPE if tone == "good" else UiStyle.CHALK_DIM)
	l.add_theme_stylebox_override("normal", bar)
	notes.add_child(l)
	while notes.get_child_count() > 5: notes.get_child(0).free()
	_fade(l, 6.0, 0.04, 0.84)


## a chat line: from = player name, or "" for a system line
func say(from: String, text: String) -> void:
	var l := RichTextLabel.new(); l.bbcode_enabled = true; l.fit_content = true; l.scroll_active = false; l.mouse_filter = Control.MOUSE_FILTER_IGNORE
	l.add_theme_font_size_override("normal_font_size", int(u * 0.88)); l.add_theme_font_size_override("bold_font_size", int(u * 0.88))
	l.add_theme_font_override("normal_font", UiStyle.text(500)); l.add_theme_font_override("bold_font", UiStyle.text(600))
	l.add_theme_color_override("font_shadow_color", UiStyle.HALO); l.add_theme_constant_override("shadow_outline_size", 4)
	var safe := text.replace("[", "[lb]")
	l.text = ("[b][color=#c0aa70]%s[/color][/b] %s" % [from.replace("[", "[lb]"), safe]) if from != "" else "[color=#b3b5a4]%s[/color]" % safe
	chat_lines.add_child(l)
	while chat_lines.get_child_count() > 7: chat_lines.get_child(0).free()
	get_tree().create_timer(14.0).timeout.connect(_age_line.bind(l))


func _age_line(l: Control) -> void:
	if is_instance_valid(l):
		l.set_meta("old", true); l.visible = _chat_open


func open_chat(on: bool) -> void:
	_chat_open = on; chat_in.visible = on
	for l in chat_lines.get_children():
		if l.has_meta("old"): l.visible = on
	if on: chat_in.grab_focus()
	else: chat_in.release_focus()


func _chat_sent(t: String) -> void:
	var s := t.strip_edges(); chat_in.text = ""; open_chat(false); chat_done.emit(s)


func _chat_key(e: InputEvent) -> void:
	if e is InputEventKey and e.pressed and e.keycode == KEY_ESCAPE:
		chat_in.text = ""; open_chat(false); chat_done.emit(""); chat_in.accept_event()


## something audible. m = {k, r, x, z}; me = {x, z}; mine = this player made it
func heard(m: Dictionary, me: Dictionary, mine: bool) -> void:
	var k := str(m.get("k", "")); var r := float(m.get("r", 0))
	if mine:
		strip.pulse(r, 0.5 if k in ["sneak", "loot"] else 1.0)
		if r >= loud * 0.8: peak_t = 0.7
		loud = maxf(loud, r); return
	if UiLogic.sound_label(k) == "" or k == "moan": return
	var dx := float(m.x) - float(me.x); var dz := float(m.z) - float(me.z); var d := sqrt(dx * dx + dz * dz)
	if d < 2: return
	var strong := r >= 100 or k == "scream" or k == "door_bash"
	compass.heard("%s:%d:%d" % [UiLogic.sound_label(k), int(round(float(m.x) / 14)), int(round(float(m.z) / 14))], k, UiLogic.bearing_to(me.x, me.z, m.x, m.z), d, strong)


## our blow or bullet landed
func hitmark(head := false, kill := false) -> void:
	if draw_crosshair: marks.hit(head, kill)


## we were hurt: yaw = our facing, dx,dz = where it came from relative to us, dmg = how much
func hurt(yaw: float, dx: float, dz: float, dmg: float) -> void:
	flash_v = minf(1.0, flash_v + 0.25 + dmg / 45.0)
	if dx != 0 or dz != 0: marks.arc(UiLogic.bearing(atan2(-dx, -dz)) - UiLogic.bearing(yaw))


func set_belt(inv: Array, slot: int) -> void:
	var key := JSON.stringify([inv.slice(0, 6), slot])
	if key == _belt_key and belt.get_child_count() == 6: return
	_belt_key = key
	for c in belt.get_children(): c.free()
	for i in 6:
		var s = inv[i] if i < inv.size() else null
		var cell := Panel.new(); cell.mouse_filter = Control.MOUSE_FILTER_IGNORE; cell.custom_minimum_size = Vector2(u * 3.5, u * 3.5)
		cell.add_theme_stylebox_override("panel", UiStyle.flat(Color(70 / 255.0, 80 / 255.0, 64 / 255.0, 0.88), 3, UiStyle.TAPE) if i == slot else UiStyle.flat(Color(24 / 255.0, 27 / 255.0, 21 / 255.0, 0.6), 3, Color(UiStyle.CHALK, 0.2)))
		var kl := UiStyle.label(str(i + 1), u * 0.72, 600, UiStyle.CHALK_DIM); kl.position = Vector2(u * 0.3, u * 0.05); cell.add_child(kl)
		if s != null:
			var tex: Texture2D = icon_provider.call(str(s[0])) if icon_provider.is_valid() else null
			if tex:
				var tr := TextureRect.new(); tr.texture = tex; tr.expand_mode = TextureRect.EXPAND_IGNORE_SIZE; tr.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
				tr.set_anchors_preset(Control.PRESET_FULL_RECT); tr.offset_left = u * 0.25; tr.offset_top = u * 0.25; tr.offset_right = -u * 0.25; tr.offset_bottom = -u * 0.25; tr.mouse_filter = Control.MOUSE_FILTER_IGNORE; cell.add_child(tr)
			else:
				var nl := UiStyle.label(str(UiLogic.item(s[0]).get("name", s[0])), u * 0.74, 600)
				nl.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART; nl.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER; nl.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
				nl.set_anchors_preset(Control.PRESET_FULL_RECT); nl.offset_left = 3; nl.offset_right = -3; nl.clip_text = true; cell.add_child(nl)
			if int(s[1]) > 1:
				var n := UiStyle.label(str(s[1]), u * 0.8, 600); n.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT; n.vertical_alignment = VERTICAL_ALIGNMENT_BOTTOM
				n.set_anchors_preset(Control.PRESET_FULL_RECT); n.offset_right = -u * 0.3; n.offset_bottom = 0; n.z_index = 1
				cell.add_child(n)
		belt.add_child(cell)


## v: the view state, the same fields main.js gives the web HUD each frame
func update_view(dt: float, v: Dictionary) -> void:
	var y: Dictionary = v.get("you", {})
	peak_t -= dt
	loud = maxf(float(y.get("loudness", 0)), loud - (0.0 if peak_t > 0 else dt * maxf(8.0, loud * 1.3)))
	var shown := 0 if loud < 1 else int(round(loud))
	metres.text = str(shown); read_row.modulate.a = 0.55 if shown < 3 else 1.0
	var hot := shown >= 100
	metres.add_theme_color_override("font_color", UiStyle.WARN if hot else UiStyle.CHALK)
	strip.step(dt, loud); compass.step(dt, UiLogic.bearing(float(v.get("yaw", 0))))
	var th := UiLogic.threat_level(v.get("threat", {}))
	if th.i != _th_i:
		_th_i = th.i; var col: String = ["e4e4d6", "e8c18a", "f08a76"][th.i]
		out_label.text = "[center][b][color=#%s]%s[/color][/b] out there[/center]" % [col, th.word]
	var st := float(y.get("stamina", 100))
	stam.value = st / 100.0; stam.modulate.a = 1.0 if st < 99 else 0.0
	stam.add_theme_stylebox_override("fill", UiStyle.flat(UiStyle.GREASE_LIT if st < 20 else UiStyle.CHALK))
	_vitals(y)
	var item_id = v.get("item"); var d := UiLogic.item(item_id); var meta = v.get("meta")
	held_name.text = (str(d.name) + (", suppressed" if meta is Dictionary and meta.get("sup") else "")) if not d.is_empty() else "Bare hands"
	var gun: bool = d.get("kind", "") == "weapon"
	ammo_row.visible = gun
	if gun:
		if v.get("reloading", false): ammo_num.text = ""; ammo_res.text = "Reloading"
		else: ammo_num.text = str(v.get("ammo", 0)); ammo_res.text = str(y.get("reserve", 0))
		ammo_num.add_theme_color_override("font_color", UiStyle.WARN if int(v.get("ammo", 0)) == 0 and not v.get("reloading", false) else UiStyle.CHALK)
	mode_label.text = str(v.get("mode", ""))
	set_belt(y.get("inv", []), int(y.get("slot", -1)))
	marks.gun = gun; marks.aim = bool(v.get("aim", false)); marks.cross_visible = draw_crosshair and v.get("plan") == null
	marks.gap = (3.0 + float(v.get("spread", 0)) * float(v.get("pxPerRad", 0))) if gun else 6.0
	marks.step(dt)
	_prompt(v)
	var plan = v.get("plan")
	planbar.visible = plan != null
	if plan != null:
		plan_name.text = str(plan.get("name", "")); plan_why.text = str(plan.get("reason", "")) if plan.get("reason") else "Fits here"
		plan_why.add_theme_color_override("font_color", UiStyle.WARN if plan.get("reason") else UiStyle.CHALK)
		planbar.reset_size(); planbar.position.x = (root.size.x - planbar.size.x) / 2
	flash_v = maxf(0.0, flash_v - dt * 1.6); flash.modulate.a = flash_v * 0.8
	blood.modulate.a = maxf(0.0, 1.0 - float(y.get("hp", 100)) / 62.0) * 0.95
	net.text = str(v.get("net", ""))
	_tags(v.get("tags", []))


func _vitals(y: Dictionary) -> void:
	var list := UiLogic.vitals(y); var seen := {}
	for i in list.size():
		var q: Dictionary = list[i]; seen[q.id] = true
		var r: HBoxContainer = _vit.get(q.id)
		if r == null:
			r = HBoxContainer.new(); r.mouse_filter = Control.MOUSE_FILTER_IGNORE; r.add_theme_constant_override("separation", int(u * 0.8))
			var t := UiStyle.label("", u * 1.28, 600); t.custom_minimum_size.x = u * 6.4; r.add_child(t)
			var b := _bar(UiStyle.CHALK, Color(UiStyle.CHALK, 0.22)); b.custom_minimum_size = Vector2(u * 7, 4); b.size_flags_vertical = Control.SIZE_SHRINK_CENTER; r.add_child(b)
			r.add_child(UiStyle.label("", u * 0.88, 500, UiStyle.CHALK_DIM))
			_vit[q.id] = r; vitals_box.add_child(r)
		vitals_box.move_child(r, i)
		var col: Color = UiStyle.WARN if q.sev == 3 else (UiStyle.AMBER if q.sev == 2 else UiStyle.CHALK)
		var tl: Label = r.get_child(0); tl.text = q.text; tl.add_theme_color_override("font_color", col)
		var bar: ProgressBar = r.get_child(1); bar.modulate.a = 1.0 if q.has("v") else 0.0; bar.value = q.get("v", 0)
		bar.add_theme_stylebox_override("fill", UiStyle.flat(col))
		(r.get_child(2) as Label).text = q.get("help", "")
		# .vital.s3 throbs
		tl.modulate.a = 0.775 + 0.225 * cos(Time.get_ticks_msec() / 1000.0 * TAU / 1.1) if q.sev == 3 else 1.0
	for id in _vit.keys():
		if not seen.has(id): _vit[id].free(); _vit.erase(id)


func _prompt(v: Dictionary) -> void:
	var t = v.get("target"); var busy = v.get("busy"); var plan = v.get("plan")
	prompt.visible = (t != null and plan == null) or busy != null
	if busy != null:
		p_cap.visible = false; p_what.text = str(busy.get("label", "")); p_detail.text = str(busy.get("hint", ""))
		p_hold.modulate.a = 1.0; p_hold.value = float(busy.get("v", 0)); p_what.add_theme_color_override("font_color", UiStyle.CHALK)
	elif t != null:
		var verb := str(t.get("verb", "")); p_cap.visible = verb != ""
		p_cap.text = _action_label(str(t.key)) if t.get("key") else "E"
		p_what.text = UiLogic.prompt_text(verb, str(t.get("name", ""))); p_detail.text = str(t.get("detail", ""))
		p_what.add_theme_color_override("font_color", UiStyle.WARN if t.get("steal") else UiStyle.CHALK)
		var hold := float(v.get("hold", 0)); p_hold.modulate.a = 1.0 if hold > 0 else 0.0; p_hold.value = hold
	p_detail.visible = p_detail.text != ""


func _tags(list: Array) -> void:
	for i in list.size():
		var q: Dictionary = list[i]
		if i >= _tag_pool.size():
			var nl := UiStyle.label("", u * 0.88, 600); tags_layer.add_child(nl); _tag_pool.append(nl)
		var l: Label = _tag_pool[i]; l.text = str(q.get("name", "")); l.visible = true; l.modulate.a = float(q.get("a", 1))
		l.reset_size(); l.position = Vector2(float(q.get("x", 0)) - l.size.x / 2, float(q.get("y", 0)) - l.size.y)
	for i in range(list.size(), _tag_pool.size()): _tag_pool[i].visible = false


## shows or hides the whole HUD (panels open, photo mode)
func set_hud_visible(on: bool) -> void:
	_visible_hud = on
	create_tween().tween_property(root, "modulate:a", 1.0 if on else 0.0, 0.25)


func _fade(c: CanvasItem, life: float, fade_in: float, hold_until: float) -> void:
	c.modulate.a = 0
	var tw := create_tween()
	tw.tween_property(c, "modulate:a", 1.0, life * fade_in)
	tw.tween_interval(life * (hold_until - fade_in))
	tw.tween_property(c, "modulate:a", 0.0, life * (1.0 - hold_until))
	tw.tween_callback(c.queue_free)


## dark red smears around the edge, stronger as health falls (the web's bloodTexture, made here once)
static func _blood_texture() -> Texture2D:
	var w := 320; var h := 180; var img := Image.create(w, h, false, Image.FORMAT_RGBA8)
	var n := FastNoiseLite.new(); n.seed = 7; n.frequency = 0.035; n.fractal_octaves = 4
	for y in h:
		for x in w:
			var ex := minf(x, w - 1 - x) / (w * 0.5); var ey := minf(y, h - 1 - y) / (h * 0.5)
			var edge := 1.0 - minf(ex * 1.15, ey)
			var a := clampf((edge - 0.62) * 3.2, 0.0, 1.0) * clampf(0.55 + n.get_noise_2d(x, y) * 1.3, 0.0, 1.0)
			img.set_pixel(x, y, Color(0.36 + 0.12 * n.get_noise_2d(x * 3, y * 3), 0.03, 0.02, a * 0.9))
	return ImageTexture.create_from_image(img)


static func _vignette_material() -> ShaderMaterial:
	var sh := Shader.new()
	sh.code = "shader_type canvas_item;\nvoid fragment() { vec2 p = (UV - 0.5) * 2.0; float d = length(p); COLOR.a *= smoothstep(0.45, 1.15, d); }"
	var m := ShaderMaterial.new(); m.shader = sh
	return m


## crosshair, hit marks and the red arcs that point at whoever hurt you
class CentreMarks extends Control:
	var gun := false
	var aim := false
	var cross_visible := true
	var gap := 6.0
	var view_h := 1080.0
	var hit_t := -1.0
	var hit_head := false
	var hit_kill := false
	var arcs: Array = []

	func _init() -> void: mouse_filter = MOUSE_FILTER_IGNORE

	func hit(head: bool, kill: bool) -> void:
		hit_t = 0.0; hit_head = head; hit_kill = kill

	func arc(deg: float) -> void:
		arcs.append({"a": deg, "t": 0.0})

	func step(dt: float) -> void:
		if hit_t >= 0: hit_t += dt
		if hit_t > 0.28: hit_t = -1.0
		for a in arcs: a.t += dt
		arcs = arcs.filter(func(a): return a.t < 1.5)
		queue_redraw()

	func _draw() -> void:
		var c := size / 2
		var col := Color(UiStyle.CHALK, 0.95 if aim else 0.5); var sh := Color(0, 0, 0, 0.5 if aim else 0.3)
		if cross_visible:
			if gun:
				for dir in [Vector2.UP, Vector2.DOWN, Vector2.LEFT, Vector2.RIGHT]:
					var a: Vector2 = c + dir * gap; var b: Vector2 = c + dir * (gap + 9)
					draw_line(a, b, sh, 4); draw_line(a, b, col, 2)
			draw_circle(c, 2.5, sh); draw_circle(c, 1.5, col)
		if hit_t >= 0:
			var k := hit_t / 0.28; var sc := lerpf(1.35, 1.0, minf(1.0, k / 0.6)); var a := 1.0 if k < 0.6 else 1.0 - (k - 0.6) / 0.4
			var hc: Color = Color("#d8402e") if hit_kill else (Color("#f2d08a") if hit_head else UiStyle.CHALK)
			var len := 11.0 if hit_kill else 8.0
			for i in 4:
				var ang := deg_to_rad(45 + 90 * i); var dir := Vector2(sin(ang), -cos(ang))
				var p0 := c + dir * (9 - len / 2) * sc; var p1 := c + dir * (9 + len / 2) * sc
				draw_line(p0, p1, Color(0, 0, 0, 0.9 * a), 4); draw_line(p0, p1, Color(hc, a), 2)
		for e in arcs:
			var r := view_h * 0.17; var a: float = 1.0 - e.t / 1.5; var mid: float = deg_to_rad(e.a) - PI / 2
			for k in 6:  # brighter in the middle of the arc, like the conic gradient
				var w := 0.42 * (1.0 - k / 6.0)
				draw_arc(c, r * 0.95, mid - w, mid + w, 16, Color(190 / 255.0, 44 / 255.0, 30 / 255.0, 0.95 * a / 6.0 * 2.0), r * 0.1, true)
