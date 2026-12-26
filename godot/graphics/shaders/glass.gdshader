// Window glass seen from outside and in: reflects the sky by day (towers read as glass from across the map),
// lets you see into the rooms up close, and lights up room by room at night in warm and cool tones.
shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx, cull_disabled, depth_draw_opaque;
uniform vec3 tint : source_color = vec3(0.16, 0.21, 0.26);
uniform float night = 0.0;     // 0 day to 1 night
uniform float lit_share = 0.35; // share of rooms with a light on at night
uniform float storey = 3.2;
varying vec3 wp;

void vertex() { wp = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz; }

float h31(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yzx + 33.33); return fract((p.x + p.y) * p.z); }

void fragment() {
	vec3 room = floor(vec3(wp.x / 4.0, wp.y / storey, wp.z / 4.0));
	float r = h31(room);
	float dist = length(wp - CAMERA_POSITION_WORLD);
	ALBEDO = tint * (0.85 + 0.3 * h31(room + 5.0));
	ROUGHNESS = 0.03 + 0.06 * h31(room + 9.0);
	METALLIC = 0.0;
	SPECULAR = 1.0;
	// close by, you can see in; far off the glass is a mirror for the sky
	ALPHA = mix(0.7, 0.97, smoothstep(12.0, 90.0, dist));
	float on = step(1.0 - lit_share, r) * night;
	vec3 lamp = mix(vec3(1.0, 0.70, 0.40), vec3(0.78, 0.88, 1.0), step(0.8, h31(room + 2.0)));
	EMISSION = lamp * on * (1.4 + 1.2 * h31(room + 3.0));
	ALPHA = max(ALPHA, on);
}
