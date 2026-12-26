// Terrain colour from the game's own surface map (streets, highways, dirt tracks, pavement) plus slope rock and shore mud.
shader_type spatial;
uniform sampler2D surf : filter_nearest;
uniform sampler2D noise : filter_linear_mipmap, repeat_enable;
uniform float half_size = 768.0;
uniform float map_size = 1536.0;
varying vec3 wp;
varying vec3 wn;

void vertex() {
	wp = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	wn = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
}

float hit(ivec2 t, float code) {
	int last = int(map_size) - 1;
	float c = texelFetch(surf, clamp(t, ivec2(0), ivec2(last)), 0).r * 255.0;
	return 1.0 - step(0.5, abs(c - code));
}

// soft edges: bilinear blend of the 1 m cells that carry this surface
float mask(vec2 p, float code) {
	vec2 g = p - 0.5; ivec2 i = ivec2(floor(g)); vec2 f = fract(g);
	return mix(mix(hit(i, code), hit(i + ivec2(1, 0), code), f.x), mix(hit(i + ivec2(0, 1), code), hit(i + ivec2(1, 1), code), f.x), f.y);
}

void fragment() {
	vec2 cp = wp.xz + half_size;
	float n1 = texture(noise, cp * 0.0035).r, n2 = texture(noise, cp * 0.031).r, n3 = texture(noise, cp * 0.23).r;
	vec3 grass = mix(vec3(0.19, 0.25, 0.09), vec3(0.37, 0.33, 0.16), smoothstep(0.35, 0.72, n1)) * (0.78 + 0.44 * n2);
	float slope = 1.0 - normalize(wn).y;
	vec3 col = mix(grass, vec3(0.43, 0.41, 0.38) * (0.72 + 0.56 * n3), smoothstep(0.17, 0.34, slope + (n2 - 0.5) * 0.12));
	col = mix(col, vec3(0.30, 0.27, 0.20) * (0.8 + 0.4 * n3), 1.0 - smoothstep(0.3, 2.2, wp.y + (n2 - 0.5) * 1.5));
	float road = clamp(mask(cp, 1.0) + mask(cp, 2.0), 0.0, 1.0), dirt = mask(cp, 3.0), pave = mask(cp, 4.0);
	col = mix(col, vec3(0.33, 0.29, 0.23) * (0.78 + 0.44 * n3), dirt);
	col = mix(col, vec3(0.50, 0.49, 0.46) * (0.86 + 0.28 * n3), pave);
	col = mix(col, vec3(0.12, 0.12, 0.125) * (0.82 + 0.36 * n2), road);
	ALBEDO = col;
	ROUGHNESS = mix(0.96, 0.78, max(road, pave));
}
