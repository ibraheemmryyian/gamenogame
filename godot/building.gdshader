// Placeholder buildings: a box per building, tinted per type, with rows of windows one storey apart.
shader_type spatial;
varying vec3 wp;
varying vec3 wn;
varying vec3 tint;

void vertex() {
	wp = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	wn = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
	tint = COLOR.rgb;
}

void fragment() {
	vec3 n = normalize(wn);
	float along = abs(n.x) > 0.5 ? wp.z : wp.x;
	float storey = fract(wp.y / 3.2), bay = fract(along / 3.0);
	float win = step(0.35, storey) * step(storey, 0.78) * step(0.22, bay) * step(bay, 0.78) * (1.0 - step(0.9, abs(n.y)));
	vec3 col = tint * (0.85 + 0.15 * fract(sin(floor(along / 3.0) * 12.9898 + floor(wp.y / 3.2) * 78.233) * 43758.5));
	ALBEDO = mix(col, vec3(0.07, 0.08, 0.09), win);
	ROUGHNESS = mix(0.9, 0.15, win);
	METALLIC = 0.0;
}
