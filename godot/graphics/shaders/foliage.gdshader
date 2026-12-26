// z1 trees: bark, needles and leaves that sway with the wind (harder in rain), light through the leaves when the sun
// is behind them, a per-tree colour from the instance, and wet bark in rain.
shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx;
uniform vec3 albedo : source_color = vec3(0.26, 0.34, 0.15);
uniform float leaf = 1.0;      // 1 for leaves and needles, 0 for bark and dead wood
uniform float wind = 0.4;      // 0.4 calm to 1.3 storm (env.js uWind.z)
uniform float wet = 0.22;
uniform float sway = 1.0;      // 0 on low quality
varying float tip;

void vertex() {
	vec3 origin = MODEL_MATRIX[3].xyz;
	float ph = origin.x * 0.13 + origin.z * 0.17;
	float hgt = max(VERTEX.y, 0.0);
	tip = clamp(hgt / 16.0, 0.0, 1.0);
	float bend = pow(tip, 1.7) * wind * sway;
	float t = TIME;
	vec2 gust = vec2(sin(t * 0.9 + ph) + 0.35 * sin(t * 2.3 + ph * 1.7), cos(t * 0.7 + ph * 1.3) * 0.6);
	VERTEX.xz += gust * bend * 0.35;
	// leaves flutter on top of the bend
	VERTEX += leaf * sway * wind * 0.04 * vec3(sin(t * 6.0 + VERTEX.y * 2.1 + ph), 0.0, cos(t * 5.3 + VERTEX.x * 1.9 + ph));
}

void fragment() {
	vec3 col = albedo * COLOR.rgb;
	col *= mix(0.78, 1.08, tip * leaf + (1.0 - leaf) * 0.5);   // darker inside the crown
	float w = smoothstep(0.22, 1.0, wet);
	col *= mix(1.0, mix(0.7, 0.88, leaf), w);
	ALBEDO = col;
	ROUGHNESS = mix(mix(0.92, 0.75, leaf), 0.45, w * (1.0 - leaf * 0.5));
	SPECULAR = 0.35;
	BACKLIGHT = col * leaf * 0.55;
}
