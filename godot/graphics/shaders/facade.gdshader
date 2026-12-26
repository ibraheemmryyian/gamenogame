// Outside walls, roofs and plinths of buildings: the wall colour with real surface detail (plaster, concrete or brick
// photo textures from the web build's assets, or a built-in pattern without them), rain streaks and grime that
// gather lower down, a sheen on tower cladding, and walls that darken and shine in rain.
shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx;
uniform vec3 tint : source_color = vec3(0.75, 0.73, 0.70);
uniform float rough = 0.88;
uniform float metal = 0.0;
uniform float wet = 0.22;
uniform float scale = 2.0;         // metres one texture repeat covers
uniform float detail_mix = 0.8;    // how much the texture's own colour shows through the tint
uniform bool use_tex = false;
uniform float flip_green = 1.0;
uniform sampler2D albedo_tex : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D normal_tex : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D noise : filter_linear_mipmap, repeat_enable;
varying vec3 wp;
varying vec3 wn;

void vertex() {
	wp = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	wn = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
}

void fragment() {
	vec3 n = normalize(wn);
	bool up = abs(n.y) > 0.7;
	// project the texture on the wall's own plane (walls face x or z, roofs face up)
	vec2 uv = up ? wp.xz : (abs(n.x) > abs(n.z) ? vec2(wp.z * sign(n.x), wp.y) : vec2(-wp.x * sign(n.z), wp.y));
	vec3 tangent = up ? vec3(1.0, 0.0, 0.0) : (abs(n.x) > abs(n.z) ? vec3(0.0, 0.0, sign(n.x)) : vec3(-sign(n.z), 0.0, 0.0));
	vec3 bitangent = up ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
	float big = texture(noise, wp.xz * 0.013 + wp.y * 0.007).r;
	vec3 col = tint;
	vec3 nm = vec3(0.0, 0.0, 1.0);
	if (use_tex) {
		vec3 t = texture(albedo_tex, uv / scale).rgb;
		float l = dot(t, vec3(0.299, 0.587, 0.114));
		col = mix(tint, tint * t / max(0.25, l) * 0.9, detail_mix) * mix(0.85, 1.0, l);
		nm = texture(normal_tex, uv / scale).rgb * 2.0 - 1.0;
		nm.y *= mix(1.0, -1.0, flip_green);
	} else {
		float g = texture(noise, uv * 0.35).r * 0.7 + texture(noise, uv * 1.3).r * 0.3;
		col = tint * (0.93 + 0.12 * g);
	}
	// rain streaks running down from ledges, and grime that thickens over the years in patches
	float streak = texture(noise, vec2(uv.x * 0.9, uv.y * 0.03)).r;
	col *= 1.0 - 0.10 * smoothstep(0.55, 0.85, streak) * (up ? 0.0 : 1.0);
	col *= 0.9 + 0.18 * big;
	float w = smoothstep(0.22, 1.0, wet);
	col *= mix(1.0, 0.72, w);
	vec3 world_n = normalize(tangent * nm.x + bitangent * nm.y + n * nm.z);
	NORMAL = normalize((VIEW_MATRIX * vec4(world_n, 0.0)).xyz);
	ALBEDO = col;
	ROUGHNESS = mix(rough, rough * 0.5, w);
	METALLIC = metal;
}
