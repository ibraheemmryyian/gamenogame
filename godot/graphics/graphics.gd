extends Node3D
## Graphics: WorldEnvironment, sun and moon, sky, day and night from Game.hour, weather, post-processing, shared materials and quality presets.
## Starting point from the lead: a fixed mid-morning sky, sun and light haze (the web build's sky picture when its assets exist).


func _ready() -> void:
	_environment()


func _environment() -> void:
	var sky_mat := ProceduralSkyMaterial.new()
	sky_mat.sky_top_color = Color(0.32, 0.47, 0.68)
	sky_mat.sky_horizon_color = Color(0.70, 0.74, 0.78)
	sky_mat.ground_horizon_color = Color(0.62, 0.64, 0.66)
	sky_mat.ground_bottom_color = Color(0.25, 0.25, 0.24)
	var sky := Sky.new(); sky.sky_material = sky_mat
	var assets := WebAssets.new(); var day: Texture2D = assets.hdri("day") if assets.ok else null
	if day != null:
		var pano := PanoramaSkyMaterial.new(); pano.panorama = day; sky.sky_material = pano
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY; env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY; env.ambient_light_energy = 0.9
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_AGX; env.tonemap_exposure = 1.05
	# a light haze for depth: about a third at the far side of the map, so it still reads clearly
	env.fog_enabled = true; env.fog_mode = Environment.FOG_MODE_EXPONENTIAL
	env.fog_density = 0.00028; env.fog_light_color = Color(0.66, 0.70, 0.75)
	env.fog_aerial_perspective = 0.6; env.fog_sky_affect = 0.25
	env.ssao_enabled = true; env.ssao_radius = 1.5
	env.glow_enabled = true; env.glow_intensity = 0.25
	var we := WorldEnvironment.new(); we.environment = env; add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-38, -35, 0); sun.light_energy = 1.25; sun.light_color = Color(1.0, 0.95, 0.87)
	sun.shadow_enabled = true; sun.directional_shadow_max_distance = 350.0
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	add_child(sun)
