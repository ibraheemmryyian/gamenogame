extends Node3D
## The look of the game: sun and moon with shadows, sky, day and night on the server's clock, rain and wet surfaces,
## light haze for depth (never thick: the whole map stays visible from a hill), global illumination, ambient
## occlusion, reflections, bloom, tone mapping and colour grading, and the picture quality presets.
## Loads before world/world.tscn; a frame later it gives the world's terrain, buildings, trees, rocks and water better materials.
## Command line, after `--`:  quality=low|medium|high|ultra  hour=18.5  rain=0.8  timescale=60  (for testing the look)

const SKY_UPDATE := 0.5          # seconds between sky refreshes (each one re-lights the reflections)
const RES := "res://graphics/shaders/"

var env: Environment
var sky_mat: ShaderMaterial
var sun: DirectionalLight3D
var rain: Node3D
var quality_name := "high"
var quality: Dictionary = {}
var hour := 9.0
var day := 1
var hour_override := -1.0
var rain_override := -1.0
var timescale := 1.0
var state: Dictionary = {}
var _sky_t := 0.0
var _noise: NoiseTexture2D
var _cloud_noise: NoiseTexture2D
var _mats: Dictionary = {}       # role -> Array of ShaderMaterials that follow the weather and the clock
var _swapped: Dictionary = {}    # original material -> ours
var _sky_time := 0.0
var _assets: WebAssets


func _ready() -> void:
	add_to_group("graphics")
	var picked := false
	for a in OS.get_cmdline_user_args():
		if a.begins_with("hour="): hour_override = float(a.substr(5))
		elif a.begins_with("rain="): rain_override = float(a.substr(5))
		elif a.begins_with("timescale="): timescale = float(a.substr(10))
		elif a.begins_with("quality="): quality_name = a.substr(8); picked = true
	if not picked:
		quality_name = GraphicsQuality.current(get_tree())
	hour = Game.hour if hour_override < 0.0 else hour_override
	day = Game.day
	_assets = WebAssets.new()
	_make_textures()
	_make_environment()
	_make_sun()
	rain = load("res://graphics/rain.gd").new(); rain.name = "Rain"; add_child(rain)
	Game.time_changed.connect(_on_time)
	var gs := GraphicsQuality.settings_node(get_tree())
	if gs != null and gs.has_signal("changed"): gs.changed.connect(_on_setting)
	# the world module and others finish building in their own _ready; take over their lighting and materials after that
	await get_tree().process_frame
	_take_over_lighting(get_tree().root)
	restyle(get_parent())
	set_quality(quality_name, false)
	_update(0.0, true)


## sets a picture preset by name ("low", "medium", "high", "ultra") and saves it
func set_quality(name: String, persist := true) -> void:
	if not GraphicsQuality.PRESETS.has(name):
		push_error("Unknown picture quality '%s'. Use one of %s." % [name, ", ".join(GraphicsQuality.NAMES)]); return
	quality_name = name
	quality = GraphicsQuality.PRESETS[name].duplicate()
	var gs := GraphicsQuality.settings_node(get_tree())
	if gs != null and gs.has_method("get_value"):
		# the player's own render scale wins over the preset's when they lowered it
		var rs := float(gs.get_value("render_scale"))
		if rs > 0.0 and rs < 0.99: quality.render_scale = minf(float(quality.render_scale), rs)
	GraphicsQuality.apply(quality, get_viewport(), env, sun)
	env.sky.process_mode = Sky.PROCESS_MODE_REALTIME if int(quality.sky_radiance) == Sky.RADIANCE_SIZE_256 else Sky.PROCESS_MODE_INCREMENTAL
	_configure_gi()
	rain.configure(int(quality.rain_drops), bool(quality.rain_collision))
	sky_mat.set_shader_parameter("cloud_steps", float(quality.cloud_steps))
	var detail := 0.0 if name == "low" else 1.0
	for m in _mats.get("terrain", []): m.set_shader_parameter("detail", detail)
	for m in _mats.get("foliage", []): m.set_shader_parameter("sway", detail)
	if persist:
		if gs != null and gs.has_method("set_value"): gs.set_value("quality", name)
		else: GraphicsQuality.save(name)
	_update(0.0, true)


func _on_setting(key: String) -> void:
	# GameSettings applies its own picture options first; ours follow on the next idle moment
	if key in ["quality", "render_scale", "msaa", "fxaa", "shadows", "ssao", "glow", "brightness"]:
		var gs := GraphicsQuality.settings_node(get_tree())
		var q := str(gs.get_value("quality")) if gs != null else quality_name
		call_deferred("set_quality", q if q in GraphicsQuality.NAMES else quality_name, false)


func _on_time(h: float, d: int) -> void:
	if hour_override >= 0.0: return
	day = d
	# small differences glide; a jump (joining, a long pause) snaps
	var diff := wrapf(h - hour, -12.0, 12.0)
	hour = h if absf(diff) > 0.25 else hour + diff * 0.5


func _process(dt: float) -> void:
	if env == null: return
	if hour_override < 0.0 or timescale != 1.0:
		hour = fposmod(hour + dt * SkyClock.HOURS_PER_SECOND * timescale, 24.0)
		if hour < 0.01: day += 1
	_update(dt, false)


func _update(dt: float, force: bool) -> void:
	var r := rain_override if rain_override >= 0.0 else SkyClock.rain_at(day, hour, World.seed)
	state = SkyClock.sample(hour, r)
	var s := state
	var night: float = s.night
	# --- sun by day, moon by night: one shadowing light, like the web build
	var ld: Vector3 = s.light_dir
	sun.basis = Basis.looking_at(-ld, Vector3.UP if absf(ld.y) < 0.98 else Vector3.FORWARD)
	var moon_col := Color(0.55, 0.65, 0.95)
	sun.light_color = (s.sun_color as Color).lerp(moon_col, night)
	sun.light_energy = lerpf(float(s.sun_strength) * 1.35, 0.16 * (1.0 - float(s.rain) * 0.7), night)
	sun.shadow_opacity = lerpf(1.0, 0.75, night)
	# --- ambient light from the sky, haze, exposure
	var amb: float = s.ambient
	env.ambient_light_sky_contribution = 1.0
	env.ambient_light_energy = lerpf(0.45, 0.8, clampf(amb, 0.0, 1.0)) * lerpf(1.0, 0.6, night)
	env.background_energy_multiplier = lerpf(1.0, 0.85, float(s.rain))
	var brightness := 1.0
	var gs := GraphicsQuality.settings_node(get_tree())
	if gs != null and gs.has_method("get_value"): brightness = float(gs.get_value("brightness"))
	env.tonemap_exposure = lerpf(1.0, 1.35, clampf((float(s.exposure) - 1.12) / 0.78, 0.0, 1.0)) * brightness
	var haze: Color = s.haze
	var glow: Color = s.haze_glow
	# light haze only: a fifth to a third of the far side of the map on a clear day, more in heavy rain
	env.fog_light_color = Color(haze.r * 1.2 + 0.02, haze.g * 1.2 + 0.03, haze.b * 1.2 + 0.05).lerp(Color(0.02, 0.03, 0.05), night * 0.6)
	env.fog_light_energy = lerpf(1.0, 0.5, night)
	env.fog_sun_scatter = clampf((glow.r + glow.g + glow.b) * 0.9, 0.0, 0.6)
	env.fog_density = lerpf(0.00016, 0.00075, float(s.rain)) * lerpf(1.0, 1.25, night)
	env.fog_height = 30.0; env.fog_height_density = lerpf(0.0006, 0.002, float(s.rain))
	env.volumetric_fog_density = lerpf(0.0025, 0.006, float(s.rain)) * lerpf(1.0, 0.6, night)
	env.volumetric_fog_albedo = Color(0.85, 0.87, 0.9)
	env.volumetric_fog_emission = Color(0.0, 0.0, 0.0)
	# --- grading: a touch of contrast, colour drains at night and in rain
	env.adjustment_saturation = lerpf(1.12, 0.75, maxf(night, float(s.rain) * 0.5))
	env.adjustment_contrast = lerpf(1.08, 1.0, night)
	env.glow_intensity = lerpf(0.3, 0.6, night)
	# --- materials that follow the weather and the clock
	for m in _mats.get("terrain", []): m.set_shader_parameter("wet", s.wet)
	for m in _mats.get("facade", []): m.set_shader_parameter("wet", s.wet)
	for m in _mats.get("glass", []): m.set_shader_parameter("night", smoothstep(0.3, 0.9, night + float(s.dusk) * 0.35))
	for m in _mats.get("foliage", []):
		m.set_shader_parameter("wet", s.wet); m.set_shader_parameter("wind", s.wind)
	for m in _mats.get("rock", []): m.set_shader_parameter("wet", s.wet)
	for m in _mats.get("water", []):
		m.set_shader_parameter("wind", s.wind); m.set_shader_parameter("rain", s.falling)
	# --- rain around the camera
	var cam := get_viewport().get_camera_3d()
	var drop_light := (Color(0.62, 0.66, 0.72) * lerpf(1.0, 0.08, night)).lerp(Color(0.06, 0.07, 0.09), night * 0.5)
	rain.update_rain(cam, float(s.falling), float(s.wind), drop_light)
	# --- the sky (not every frame: each change re-lights reflections)
	_sky_t += dt; _sky_time += dt
	if force or _sky_t >= SKY_UPDATE:
		_sky_t = 0.0
		sky_mat.set_shader_parameter("sun_dir", SkyClock.true_sun_dir(hour))
		sky_mat.set_shader_parameter("moon_dir", ld if s.is_moon else -SkyClock.true_sun_dir(hour))
		sky_mat.set_shader_parameter("sun_color", s.sun_color)
		sky_mat.set_shader_parameter("day_w", s.day); sky_mat.set_shader_parameter("dusk_w", s.dusk); sky_mat.set_shader_parameter("night_w", night)
		sky_mat.set_shader_parameter("overcast", s.overcast)
		sky_mat.set_shader_parameter("haze_color", haze)
		sky_mat.set_shader_parameter("wind", s.wind)
		sky_mat.set_shader_parameter("sky_time", _sky_time)


func _make_textures() -> void:
	_noise = NoiseTexture2D.new(); _noise.width = 512; _noise.height = 512; _noise.seamless = true; _noise.generate_mipmaps = true
	var fn := FastNoiseLite.new(); fn.frequency = 0.02; fn.fractal_octaves = 4; _noise.noise = fn
	_cloud_noise = NoiseTexture2D.new(); _cloud_noise.width = 512; _cloud_noise.height = 512; _cloud_noise.seamless = true; _cloud_noise.generate_mipmaps = true
	var cn := FastNoiseLite.new(); cn.noise_type = FastNoiseLite.TYPE_PERLIN; cn.frequency = 0.008; cn.fractal_octaves = 5; cn.fractal_gain = 0.55
	_cloud_noise.noise = cn


func _make_environment() -> void:
	sky_mat = ShaderMaterial.new(); sky_mat.shader = load(RES + "sky.gdshader")
	sky_mat.set_shader_parameter("cloud_noise", _cloud_noise)
	var sky := Sky.new(); sky.sky_material = sky_mat; sky.radiance_size = Sky.RADIANCE_SIZE_256
	env = Environment.new()
	env.background_mode = Environment.BG_SKY; env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_ACES; env.tonemap_white = 6.0
	env.fog_enabled = true; env.fog_mode = Environment.FOG_MODE_EXPONENTIAL
	env.fog_aerial_perspective = 0.5; env.fog_sky_affect = 0.0
	env.ssao_radius = 1.4; env.ssao_intensity = 2.2; env.ssao_power = 1.4; env.ssao_detail = 0.6
	env.ssao_light_affect = 0.15; env.ssao_ao_channel_affect = 0.0
	env.ssil_radius = 4.0; env.ssil_intensity = 0.8
	env.ssr_max_steps = 64; env.ssr_fade_in = 0.15; env.ssr_fade_out = 2.0; env.ssr_depth_tolerance = 0.3
	env.glow_bloom = 0.04; env.glow_hdr_threshold = 1.1; env.glow_strength = 0.9
	env.glow_blend_mode = Environment.GLOW_BLEND_MODE_SOFTLIGHT
	env.volumetric_fog_length = 160.0; env.volumetric_fog_anisotropy = 0.65; env.volumetric_fog_detail_spread = 2.0
	env.volumetric_fog_gi_inject = 0.5; env.volumetric_fog_sky_affect = 0.0; env.volumetric_fog_ambient_inject = 0.15
	env.adjustment_enabled = true; env.adjustment_brightness = 1.0
	var we := WorldEnvironment.new(); we.name = "WorldEnvironment"; we.environment = env; add_child(we)


func _make_sun() -> void:
	sun = DirectionalLight3D.new(); sun.name = "SunMoon"
	sun.shadow_enabled = true
	sun.shadow_bias = 0.03; sun.shadow_normal_bias = 1.2; sun.shadow_blur = 1.2
	sun.directional_shadow_blend_splits = true
	sun.directional_shadow_fade_start = 0.85
	sun.light_angular_distance = 0.5   # soft shadow edges, sharper near the caster
	sun.sky_mode = DirectionalLight3D.SKY_MODE_LIGHT_ONLY   # our sky draws its own sun and moon discs
	add_child(sun)


func _configure_gi() -> void:
	if not bool(quality.sdfgi): return
	env.sdfgi_use_occlusion = true
	env.sdfgi_read_sky_light = true
	env.sdfgi_y_scale = Environment.SDFGI_Y_SCALE_50_PERCENT
	env.sdfgi_cascades = 6 if quality_name == "ultra" else 4
	env.sdfgi_min_cell_size = 0.2 if quality_name == "ultra" else 0.4
	env.sdfgi_energy = 0.9
	RenderingServer.gi_set_use_half_resolution(quality_name != "ultra")
	RenderingServer.environment_set_sdfgi_ray_count(RenderingServer.ENV_SDFGI_RAY_COUNT_64 if quality_name == "ultra" else RenderingServer.ENV_SDFGI_RAY_COUNT_32)


## turns off any other module's sky and sun (the world module made placeholders) so ours are the only ones
func _take_over_lighting(n: Node) -> void:
	for c in n.get_children():
		if c == self: continue
		if c is WorldEnvironment:
			c.environment = null; print("graphics: replaced the sky and environment from ", c.get_parent().name)
		elif c is DirectionalLight3D:
			c.visible = false; print("graphics: replaced the sun from ", c.get_parent().name)
		else: _take_over_lighting(c)


## gives the world's terrain, buildings, trees, rocks and water our materials (call again after the world rebuilds)
func restyle(root: Node) -> void:
	var wb := _find_buildings(get_tree().root)
	if wb != null: _restyle_buildings(wb)
	_restyle_tree(root)


func _restyle_tree(root: Node) -> void:
	for c in root.get_children():
		if c == self: continue
		if c is MeshInstance3D: _restyle_mesh(c)
		elif c is MultiMeshInstance3D: _restyle_multimesh(c)
		if c.get_child_count() > 0 and not (c is Viewport): _restyle_tree(c)


func _restyle_mesh(mi: MeshInstance3D) -> void:
	if mi.mesh == null: return
	for i in mi.mesh.get_surface_count():
		var m := mi.get_active_material(i)
		var ours := _ours(m)
		if ours != null: mi.set_surface_override_material(i, ours)


func _restyle_multimesh(mmi: MultiMeshInstance3D) -> void:
	var mm := mmi.multimesh
	if mm == null or mm.mesh == null: return
	if mm.mesh.get_surface_count() == 1:
		var ours := _ours(mmi.material_override if mmi.material_override else mm.mesh.surface_get_material(0))
		if ours != null: mmi.material_override = ours
		return
	# several surfaces (bark and leaves): a copy of the mesh with our materials
	var changed := false
	var copy: Mesh = mm.mesh.duplicate()
	for i in copy.get_surface_count():
		var ours := _ours(copy.surface_get_material(i))
		if ours != null: copy.surface_set_material(i, ours); changed = true
	if changed: mm.mesh = copy


## our material for one of the world module's, by what it is; null for anything we don't know
func _ours(m: Material) -> Material:
	if m == null: return null
	if _swapped.has(m): return _swapped[m]
	var role := ""
	var out: ShaderMaterial = null
	if m is ShaderMaterial and m.shader != null:
		var p: String = m.shader.resource_path
		if p.ends_with("world/terrain.gdshader"):
			# the terrain task's own textured ground (it has a `tint` setting) stays as it is; only the old placeholder is replaced
			for u in m.shader.get_shader_uniform_list():
				if u.name == "tint": return null
			role = "terrain"; out = _shader("terrain.gdshader")
			for k in ["surf", "half_size", "map_size"]: out.set_shader_parameter(k, m.get_shader_parameter(k))
			out.set_shader_parameter("noise", _noise)
			_terrain_textures(out)
	elif m is StandardMaterial3D:
		var c: Color = m.albedo_color
		if m.transparency != BaseMaterial3D.TRANSPARENCY_DISABLED and c.b > c.r and c.a < 0.95:
			role = "water"; out = _shader("water.gdshader"); out.set_shader_parameter("noise", _noise)
		elif _near(c, Color(0.46, 0.44, 0.41)):
			role = "rock"; out = _shader("rock.gdshader"); out.set_shader_parameter("noise", _noise); out.set_shader_parameter("albedo", c)
		elif m.vertex_color_use_as_albedo and m.albedo_texture == null:
			# the world module's trees: leaves and needles are green, bark and dead wood are not
			var leafy := c.g > c.r * 1.15
			role = "foliage"; out = _shader("foliage.gdshader")
			out.set_shader_parameter("albedo", c * Color(1.1, 1.1, 1.0) if leafy else c)
			out.set_shader_parameter("leaf", 1.0 if leafy else 0.0)
	if out == null: return null
	_swapped[m] = out
	if not _mats.has(role): _mats[role] = []
	_mats[role].append(out)
	return out


## the web build's photo textures (npm run assets) for the ground, when they are there
func _terrain_textures(m: ShaderMaterial) -> void:
	var sets := {"grass": "grass", "dry": "grass_dry", "rock": "rock", "asphalt": "asphalt", "pave": "pavement", "gravel": "gravel"}
	for k in sets:
		var t := _ph(sets[k])
		if t.is_empty():
			m.set_shader_parameter("use_tex", false); return
		m.set_shader_parameter(k + "_a", t[0]); m.set_shader_parameter(k + "_n", t[1])
	m.set_shader_parameter("use_tex", true)


## [albedo, normal] of one of the web build's tiling textures by its name in tools/sources.mjs PH_TEXTURES, or []
func _ph(name: String) -> Array:
	if _assets == null or not _assets.ok: return []
	var tex: Dictionary = _assets.manifest.get("tex", {})
	if not tex.has(name): return []
	var e: Dictionary = tex[name]
	if not e.has("map") or not e.has("normal"): return []
	var a := _assets.texture(e.map, true); var n := _assets.texture(e.normal, false)
	return [] if a == null or n == null else [a, n]


func _find_buildings(n: Node) -> Node:
	var sc: Script = n.get_script()
	if sc != null and sc.get_global_name() == "WorldBuildings": return n
	for c in n.get_children():
		var f := _find_buildings(c)
		if f != null: return f
	return null


## the world module's building materials (outside walls, roofs, plinths, glass) become ours; the module keeps
## reusing them from its cache, so shells it rebuilds later (a door broken in) get them too
func _restyle_buildings(wb: Node) -> void:
	var cache = wb.get("_mat")
	if typeof(cache) != TYPE_DICTIONARY:
		push_error("graphics: the world's buildings no longer keep their materials in _mat; building materials stay as they are."); return
	for key in cache.keys():
		var old: Material = cache[key]
		var ours: Material = null
		if key == "glass": ours = _glass_material()
		elif str(key).begins_with("out") or key in ["roof", "plinth"]: ours = _facade_material(str(key), old)
		if ours != null:
			_swapped[old] = ours; cache[key] = ours


func _glass_material() -> ShaderMaterial:
	var g := _shader("glass.gdshader"); g.set_shader_parameter("storey", World.FLOOR_H)
	_add_role("glass", g)
	return g


## walls by colour: light plaster for pale walls, concrete for grey, brick for red, dark cladding for towers
func _facade_material(key: String, old: Material) -> ShaderMaterial:
	var f := _shader("facade.gdshader")
	var c := Color(0.7, 0.7, 0.7); var r := 0.88; var mt := 0.0
	if old is BaseMaterial3D: c = old.albedo_color; r = old.roughness; mt = old.metallic
	f.set_shader_parameter("tint", Color(c.r, c.g, c.b)); f.set_shader_parameter("rough", r); f.set_shader_parameter("metal", mt)
	f.set_shader_parameter("noise", _noise)
	var tex := "plaster"; var sc := 2.5
	if key == "roof": tex = "concrete_dirty"; sc = 3.0
	elif key == "plinth": tex = "concrete"
	elif c.r > c.g * 1.25: tex = "brick"; sc = 1.6
	elif c.v < 0.45 or mt > 0.1: tex = "metal"; sc = 2.0
	elif absf(c.r - c.b) < 0.04: tex = "concrete"; sc = 3.0
	var t := _ph(tex)
	if not t.is_empty():
		f.set_shader_parameter("use_tex", true); f.set_shader_parameter("albedo_tex", t[0]); f.set_shader_parameter("normal_tex", t[1])
		f.set_shader_parameter("scale", sc)
	_add_role("facade", f)
	return f


func _add_role(role: String, m: Material) -> void:
	if not _mats.has(role): _mats[role] = []
	_mats[role].append(m)


func _shader(file: String) -> ShaderMaterial:
	var s := ShaderMaterial.new(); s.shader = load(RES + file)
	return s


func _near(a: Color, b: Color) -> bool:
	return absf(a.r - b.r) + absf(a.g - b.g) + absf(a.b - b.b) < 0.03
