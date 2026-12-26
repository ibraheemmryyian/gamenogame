class_name UiStyle
## The web build's look (client/src/ui/style.css): chalk on night, stencil headings, narrow text, tape accents.

const CHALK := Color("#e4e4d6")
const CHALK_DIM := Color("#b3b5a4")
const NIGHT := Color("#1b1e18")
const COVER := Color("#343a2e")
const COVER_LIT := Color("#465040")
const PAPER := Color("#c3c9b4")
const INK := Color("#23271f")
const INK_SOFT := Color("#535a49")
const GREASE := Color("#9c2a20")
const GREASE_LIT := Color("#d2503f")
const TAPE := Color("#c0aa70")
const RED := Color("#ef7a63")
const WARN := Color("#f08a76")   # .vital.s3, hot loudness, empty magazine
const AMBER := Color("#e8c18a")  # .vital.s2, 'Stirring'
const SHADE := Color(12 / 255.0, 14 / 255.0, 10 / 255.0, 0.6)
const HALO := Color(10 / 255.0, 12 / 255.0, 8 / 255.0, 0.9)

static var _stencil: Font
static var _text: Dictionary = {}


## heading face: Stardos Stencil bold
static func stencil() -> Font:
	if _stencil == null: _stencil = _load("res://ui/fonts/StardosStencil-Bold.ttf", ["Stardos Stencil", "Rockwell", "serif"])
	return _stencil


## body face: Archivo Narrow at a weight (400, 500, 600, 700)
static func text(weight: int = 500) -> Font:
	if not _text.has(weight):
		var base := _load("res://ui/fonts/ArchivoNarrow-Variable.ttf", ["Archivo Narrow", "Arial Narrow", "sans-serif"])
		var v := FontVariation.new(); v.base_font = base
		v.variation_opentype = {TextServerManager.get_primary_interface().name_to_tag("wght"): weight}
		_text[weight] = v
	return _text[weight]


static func _load(path: String, fallback: Array) -> Font:
	if ResourceLoader.exists(path):
		var f = load(path)
		if f is Font: return f
	var bytes := FileAccess.get_file_as_bytes(path)
	if bytes.size() > 0:
		var ff := FontFile.new(); ff.data = bytes; return ff
	var sf := SystemFont.new(); sf.font_names = PackedStringArray(fallback); return sf


## one step of the type scale, as --u: clamp(13px, .5vw + .78vh, 27px), about 18 px at 1080p
static func u(view_size: Vector2) -> float:
	return clampf(view_size.x * 0.005 + view_size.y * 0.0078, 13.0, 27.0)


## a Label in the HUD's style: chalk with the dark halo behind it
static func label(text_: String = "", size: float = 18.0, weight: int = 500, color: Color = CHALK) -> Label:
	var l := Label.new(); l.text = text_
	l.add_theme_font_override("font", text(weight)); l.add_theme_font_size_override("font_size", int(size))
	l.add_theme_color_override("font_color", color)
	l.add_theme_color_override("font_shadow_color", HALO); l.add_theme_constant_override("shadow_offset_x", 0); l.add_theme_constant_override("shadow_offset_y", 1)
	l.add_theme_constant_override("shadow_outline_size", 4)
	l.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return l


static func flat(bg: Color, border_bottom: int = 0, border: Color = Color.TRANSPARENT, radius: int = 0) -> StyleBoxFlat:
	var s := StyleBoxFlat.new(); s.bg_color = bg
	s.border_width_bottom = border_bottom; s.border_color = border
	s.set_corner_radius_all(radius)
	return s


## the menus' theme: chalk buttons that underline in tape, tape slider grabbers, dark fields
static func menu_theme(uu: float) -> Theme:
	var t := Theme.new()
	t.default_font = text(500); t.default_font_size = int(uu)
	for c in ["Label", "Button", "LineEdit", "CheckBox", "OptionButton"]:
		t.set_color("font_color", c, CHALK)
	t.set_color("font_hover_color", "Button", Color.WHITE); t.set_color("font_pressed_color", "Button", CHALK)
	t.set_color("font_focus_color", "Button", CHALK); t.set_color("font_disabled_color", "Button", Color(CHALK, 0.4))
	var none := StyleBoxEmpty.new()
	var under := flat(Color.TRANSPARENT, 2, TAPE)
	for st in ["normal", "disabled"]: t.set_stylebox(st, "Button", none)
	for st in ["hover", "pressed", "focus", "hover_pressed"]: t.set_stylebox(st, "Button", under)
	var field := flat(Color(20 / 255.0, 23 / 255.0, 17 / 255.0, 0.6), 2, CHALK)
	field.content_margin_left = uu * 0.5; field.content_margin_right = uu * 0.5; field.content_margin_top = uu * 0.35; field.content_margin_bottom = uu * 0.35
	t.set_stylebox("normal", "LineEdit", field); t.set_stylebox("focus", "LineEdit", flat(field.bg_color, 2, TAPE))
	t.set_color("font_placeholder_color", "LineEdit", Color("#8b8e7c"))
	# range sliders: a thin dim rule with a tape grabber
	var rail := flat(CHALK_DIM); rail.content_margin_top = 1; rail.content_margin_bottom = 1
	t.set_stylebox("slider", "HSlider", rail)
	t.set_stylebox("grabber_area", "HSlider", flat(CHALK_DIM)); t.set_stylebox("grabber_area_highlight", "HSlider", flat(TAPE))
	var grab := _grabber(uu)
	t.set_icon("grabber", "HSlider", grab); t.set_icon("grabber_highlight", "HSlider", grab)
	return t


static func _grabber(uu: float) -> Texture2D:
	var w := maxi(6, int(uu * 0.7)); var h := maxi(12, int(uu * 1.3))
	var img := Image.create(w, h, false, Image.FORMAT_RGBA8); img.fill(TAPE)
	return ImageTexture.create_from_image(img)
