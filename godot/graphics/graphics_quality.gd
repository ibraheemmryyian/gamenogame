class_name GraphicsQuality
extends RefCounted
## Picture quality presets, low to ultra, and how each one sets up the renderer: shadows, ambient occlusion,
## global illumination, reflections, anti-aliasing, upscaling, rain density and detail distance.
## If the HUD task's GameSettings autoload is there, its "quality" setting picks the preset (it knows low, medium, high;
## "ultra" is added here). Otherwise the preset is saved in user://graphics.cfg.

const NAMES := ["low", "medium", "high", "ultra"]
const PATH := "user://graphics.cfg"

const PRESETS := {
	"low": {
		"shadow_size": 2048, "shadow_distance": 220.0, "shadow_splits": 2, "soft_shadows": RenderingServer.SHADOW_QUALITY_SOFT_VERY_LOW,
		"ssao": false, "ssao_quality": RenderingServer.ENV_SSAO_QUALITY_VERY_LOW, "ssil": false, "sdfgi": false, "ssr": false,
		"glow": true, "volumetric": false, "taa": false, "fxaa": true, "msaa": Viewport.MSAA_DISABLED,
		"upscaler": Viewport.SCALING_3D_MODE_FSR, "render_scale": 0.77, "lod_threshold": 2.0,
		"rain_drops": 2500, "rain_collision": false, "sky_radiance": Sky.RADIANCE_SIZE_64, "cloud_steps": 0,
	},
	"medium": {
		"shadow_size": 4096, "shadow_distance": 320.0, "shadow_splits": 4, "soft_shadows": RenderingServer.SHADOW_QUALITY_SOFT_LOW,
		"ssao": true, "ssao_quality": RenderingServer.ENV_SSAO_QUALITY_LOW, "ssil": false, "sdfgi": false, "ssr": false,
		"glow": true, "volumetric": false, "taa": true, "fxaa": false, "msaa": Viewport.MSAA_DISABLED,
		"upscaler": Viewport.SCALING_3D_MODE_FSR2, "render_scale": 0.85, "lod_threshold": 1.5,
		"rain_drops": 5000, "rain_collision": true, "sky_radiance": Sky.RADIANCE_SIZE_128, "cloud_steps": 1,
	},
	"high": {
		"shadow_size": 4096, "shadow_distance": 450.0, "shadow_splits": 4, "soft_shadows": RenderingServer.SHADOW_QUALITY_SOFT_MEDIUM,
		"ssao": true, "ssao_quality": RenderingServer.ENV_SSAO_QUALITY_MEDIUM, "ssil": true, "sdfgi": true, "ssr": true,
		"glow": true, "volumetric": true, "taa": true, "fxaa": false, "msaa": Viewport.MSAA_DISABLED,
		"upscaler": Viewport.SCALING_3D_MODE_FSR2, "render_scale": 1.0, "lod_threshold": 1.0,
		"rain_drops": 9000, "rain_collision": true, "sky_radiance": Sky.RADIANCE_SIZE_256, "cloud_steps": 2,
	},
	"ultra": {
		"shadow_size": 8192, "shadow_distance": 650.0, "shadow_splits": 4, "soft_shadows": RenderingServer.SHADOW_QUALITY_SOFT_HIGH,
		"ssao": true, "ssao_quality": RenderingServer.ENV_SSAO_QUALITY_HIGH, "ssil": true, "sdfgi": true, "ssr": true,
		"glow": true, "volumetric": true, "taa": true, "fxaa": false, "msaa": Viewport.MSAA_2X,
		"upscaler": Viewport.SCALING_3D_MODE_FSR2, "render_scale": 1.0, "lod_threshold": 0.6,
		"rain_drops": 16000, "rain_collision": true, "sky_radiance": Sky.RADIANCE_SIZE_256, "cloud_steps": 3,
	},
}


## the preset to use now: GameSettings "quality" if the HUD module is loaded, else the saved one, else from the graphics card
static func current(tree: SceneTree) -> String:
	var gs := settings_node(tree)
	if gs != null:
		var q := str(gs.get_value("quality")) if gs.has_method("get_value") else ""
		if q in NAMES: return q
	var cfg := ConfigFile.new()
	if cfg.load(PATH) == OK:
		var q2 := str(cfg.get_value("graphics", "quality", ""))
		if q2 in NAMES: return q2
	return guess()


static func save(name: String) -> void:
	if not name in NAMES:
		push_error("Unknown picture quality '%s'. Use one of %s." % [name, ", ".join(NAMES)]); return
	var cfg := ConfigFile.new(); cfg.load(PATH)
	cfg.set_value("graphics", "quality", name); cfg.save(PATH)


static func settings_node(tree: SceneTree) -> Node:
	if tree == null or tree.root == null: return null
	return tree.root.get_node_or_null("GameSettings")


## a first guess from the graphics card's video memory, for a player who never picked a preset
static func guess() -> String:
	var vram := RenderingServer.get_rendering_device().get_memory_usage(RenderingDevice.MEMORY_TOTAL) if RenderingServer.get_rendering_device() else 0
	var name := RenderingServer.get_video_adapter_name().to_lower()
	if name.contains("llvmpipe") or name.contains("swiftshader") or name.contains("lavapipe"): return "low"
	if name.contains("intel") and not name.contains("arc"): return "low"
	if vram > 0 and vram < 3 * 1024 * 1024 * 1024: return "medium"
	return "high"


## sets the renderer, the environment and the sun to a preset (a Dictionary from PRESETS, possibly with overrides)
static func apply(q: Dictionary, vp: Viewport, env: Environment, sun: DirectionalLight3D) -> void:
	RenderingServer.directional_shadow_atlas_set_size(int(q.shadow_size), true)
	RenderingServer.directional_soft_shadow_filter_set_quality(int(q.soft_shadows))
	RenderingServer.positional_soft_shadow_filter_set_quality(int(q.soft_shadows))
	if sun != null:
		sun.directional_shadow_max_distance = float(q.shadow_distance)
		sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS if int(q.shadow_splits) == 4 else DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
	if env != null:
		env.ssao_enabled = bool(q.ssao)
		RenderingServer.environment_set_ssao_quality(int(q.ssao_quality), true, 0.5, 2, 50.0, 300.0)
		env.ssil_enabled = bool(q.ssil)
		env.sdfgi_enabled = bool(q.sdfgi)
		env.ssr_enabled = bool(q.ssr)
		env.glow_enabled = bool(q.glow)
		env.volumetric_fog_enabled = bool(q.volumetric)
		if env.sky != null: env.sky.radiance_size = int(q.sky_radiance)
	if vp != null:
		vp.use_taa = bool(q.taa)
		vp.screen_space_aa = Viewport.SCREEN_SPACE_AA_FXAA if bool(q.fxaa) else Viewport.SCREEN_SPACE_AA_DISABLED
		vp.msaa_3d = int(q.msaa)
		vp.scaling_3d_mode = int(q.upscaler)
		vp.scaling_3d_scale = float(q.render_scale)
		vp.mesh_lod_threshold = float(q.lod_threshold)
		# FSR2 does its own anti-aliasing; TAA on top of it only blurs
		if int(q.upscaler) == Viewport.SCALING_3D_MODE_FSR2: vp.use_taa = false
