// z1 rocks and boulders: speckled stone in world space (so no two look alike), lichen on top, wet in rain.
shader_type spatial;
render_mode diffuse_burley;
uniform vec3 albedo : source_color = vec3(0.46, 0.44, 0.41);
uniform float wet = 0.22;
uniform sampler2D noise : filter_linear_mipmap, repeat_enable;
varying vec3 wp;
varying vec3 wn;

void vertex() {
	wp = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	wn = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
}

void fragment() {
	vec3 b = abs(normalize(wn)); b /= (b.x + b.y + b.z);
	float n = texture(noise, wp.yz * 0.4).r * b.x + texture(noise, wp.xz * 0.4).r * b.y + texture(noise, wp.xy * 0.4).r * b.z;
	float f = texture(noise, wp.xz * 2.1 + wp.y).r;
	vec3 col = albedo * (0.65 + 0.6 * n) * (0.9 + 0.2 * f);
	float lichen = smoothstep(0.55, 0.85, normalize(wn).y + (n - 0.5) * 0.6);
	col = mix(col, vec3(0.30, 0.33, 0.18) * (0.8 + 0.4 * f), lichen * 0.7);
	float w = smoothstep(0.22, 1.0, wet);
	ALBEDO = col * mix(1.0, 0.6, w);
	ROUGHNESS = mix(0.92, 0.4, w);
}
