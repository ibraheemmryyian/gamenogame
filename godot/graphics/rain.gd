extends Node3D
## Rain that falls around the camera: thin streaks blown by the wind, stopped by roofs and the ground
## (a height map of what is under the camera), as heavy as the shared weather says.

var particles: GPUParticles3D
var collider: GPUParticlesCollisionHeightField3D
var shader_mat: ShaderMaterial
var process: ParticleProcessMaterial
var max_drops := 9000


func _ready() -> void:
	process = ParticleProcessMaterial.new()
	process.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_BOX
	process.emission_box_extents = Vector3(32, 1, 32)
	process.direction = Vector3(0, -1, 0); process.spread = 3.0
	process.initial_velocity_min = 16.0; process.initial_velocity_max = 20.0
	process.gravity = Vector3(0, -9.8, 0)
	process.collision_mode = ParticleProcessMaterial.COLLISION_HIDE_ON_CONTACT
	process.particle_flag_align_y = true
	particles = GPUParticles3D.new()
	particles.process_material = process
	particles.lifetime = 1.6; particles.preprocess = 1.6
	particles.local_coords = false
	particles.transform_align = GPUParticles3D.TRANSFORM_ALIGN_Z_BILLBOARD_Y_TO_VELOCITY
	particles.visibility_aabb = AABB(Vector3(-40, -40, -40), Vector3(80, 70, 80))
	particles.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	var quad := QuadMesh.new(); quad.size = Vector2(0.012, 0.55)
	shader_mat = ShaderMaterial.new(); shader_mat.shader = load("res://graphics/shaders/rain.gdshader")
	quad.material = shader_mat
	particles.draw_pass_1 = quad
	particles.amount = max_drops; particles.amount_ratio = 0.0; particles.emitting = false
	add_child(particles)
	collider = GPUParticlesCollisionHeightField3D.new()
	collider.size = Vector3(80, 80, 80)
	collider.resolution = GPUParticlesCollisionHeightField3D.RESOLUTION_256
	collider.update_mode = GPUParticlesCollisionHeightField3D.UPDATE_MODE_WHEN_MOVED
	collider.follow_camera_enabled = true
	add_child(collider)


## drops: most drops at full rain; colliding: stop at roofs and ground (off on low quality)
func configure(drops: int, colliding: bool) -> void:
	if drops != max_drops:
		max_drops = drops; particles.amount = drops
	collider.visible = colliding
	process.collision_mode = ParticleProcessMaterial.COLLISION_HIDE_ON_CONTACT if colliding else ParticleProcessMaterial.COLLISION_DISABLED


## falling: 0 to 1 (env.js uRain), wind: 0.4 to 1.3, light: colour of the light on the drops
func update_rain(cam: Camera3D, falling: float, wind: float, light: Color) -> void:
	var on := falling > 0.01 and cam != null
	particles.emitting = on
	if not on: return
	particles.amount_ratio = falling
	# drops start above and a little upwind of the camera, so they land around it
	var gust := Vector3(0.8, 0, 0.5) * wind * 3.0
	particles.global_position = cam.global_position + Vector3(0, 18, 0) - gust * 0.9
	process.gravity = Vector3(gust.x, -9.8, gust.z)
	shader_mat.set_shader_parameter("tint", light)
	shader_mat.set_shader_parameter("strength", lerpf(0.18, 0.4, falling))
