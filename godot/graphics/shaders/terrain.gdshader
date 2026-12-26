// z1 terrain: the game's own surface map (streets, highways, dirt tracks, pavement) drawn with the web build's
// photo textures when `npm run assets` has been run (grass, dry grass, rock, asphalt, paving, gravel), or with
// built-in noise patterns when it hasn't. Grass changes across the fields, rock takes over on steep slopes, roads
// get white edge lines and a dashed centre line, and rain darkens the ground and leaves puddles on hard surfaces.
// Takes the same parameters as world/terrain.gdshader, plus the ones below.
shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx;
uniform sampler2D surf : filter_nearest;
uniform sampler2D noise : filter_linear_mipmap, repeat_enable;
uniform float half_size = 768.0;
uniform float map_size = 1536.0;
uniform float wet = 0.22;      // 0.22 dry to 1.0 soaked (env.js uWet)
uniform float detail = 1.0;    // 0 on low quality: no close-up bumps or road markings
uniform bool use_tex = false;  // photo textures present
uniform float flip_green = 1.0; // the web build stores normal maps with green flipped
uniform sampler2D grass_a : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D grass_n : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D dry_a : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D dry_n : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D rock_a : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D rock_n : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D asphalt_a : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D asphalt_n : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D pave_a : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D pave_n : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D gravel_a : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D gravel_n : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
varying vec3 wp;
varying vec3 wn;

void vertex() {
	wp = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	wn = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
}

float code_at(ivec2 t) {
	int last = int(map_size) - 1;
	return texelFetch(surf, clamp(t, ivec2(0), ivec2(last)), 0).r * 255.0;
}
float hit(ivec2 t, float code) { return 1.0 - step(0.5, abs(code_at(t) - code)); }
float is_road(ivec2 t) { float c = code_at(t); return step(0.5, c) * step(c, 2.5); }

float mask(vec2 p, float code) {
	vec2 g = p - 0.5; ivec2 i = ivec2(floor(g)); vec2 f = smoothstep(0.0, 1.0, fract(g));
	return mix(mix(hit(i, code), hit(i + ivec2(1, 0), code), f.x), mix(hit(i + ivec2(0, 1), code), hit(i + ivec2(1, 1), code), f.x), f.y);
}

// a tiling texture with its repeats broken up: two scales, the second turned, mixed by large-scale noise
vec3 tex2(sampler2D t, vec2 p, float m, float k) {
	vec3 a = texture(t, p / m).rgb;
	vec2 q = mat2(vec2(0.8, 0.6), vec2(-0.6, 0.8)) * p / (m * 2.7) + 0.37;
	return mix(a, texture(t, q).rgb, k * 0.5);
}
vec3 nrm2(sampler2D t, vec2 p, float m) {
	vec3 n = texture(t, p / m).rgb * 2.0 - 1.0;
	n.y *= mix(1.0, -1.0, flip_green);
	return n;
}

// road markings: across-road position from how far the road reaches each way, for straight streets
vec3 markings(vec2 cp, float road, float near_f, out float paint) {
	paint = 0.0;
	if (road < 0.5 || near_f < 0.01) return vec3(0.0);
	ivec2 c = ivec2(floor(cp));
	float l = 0.0, r = 0.0, d = 0.0, u = 0.0;
	for (int i = 1; i <= 9; i++) {
		if (l == float(i - 1) && is_road(c + ivec2(-i, 0)) > 0.5) l += 1.0;
		if (r == float(i - 1) && is_road(c + ivec2(i, 0)) > 0.5) r += 1.0;
		if (d == float(i - 1) && is_road(c + ivec2(0, -i)) > 0.5) d += 1.0;
		if (u == float(i - 1) && is_road(c + ivec2(0, i)) > 0.5) u += 1.0;
	}
	float wx = l + r + 1.0, wz = d + u + 1.0;
	bool along_z = wx < wz && wx <= 14.0 && wz >= 17.0;   // narrow across x, long along z
	bool along_x = wz < wx && wz <= 14.0 && wx >= 17.0;
	if (!(along_z || along_x)) return vec3(0.0);           // junctions, wide areas and curves get no lines
	vec2 f = fract(cp);
	float across = along_z ? (f.x + l) - wx * 0.5 : (f.y + d) - wz * 0.5;   // metres from the middle
	float half_w = (along_z ? wx : wz) * 0.5;
	float run = along_z ? cp.y : cp.x;
	float centre = (1.0 - smoothstep(0.06, 0.1, abs(across))) * step(0.45, fract(run / 6.0));
	float edge = (1.0 - smoothstep(0.06, 0.1, abs(abs(across) - (half_w - 0.55)))) * step(6.0, half_w * 2.0);
	paint = max(centre, edge) * near_f;
	return mix(vec3(0.85, 0.84, 0.80), vec3(0.88, 0.72, 0.25), step(0.5, centre) * step(9.0, half_w * 2.0));
}

void fragment() {
	vec2 cp = wp.xz + half_size;
	float dist = length(wp - CAMERA_POSITION_WORLD);
	float near_f = (1.0 - smoothstep(30.0, 110.0, dist)) * detail;
	float n0 = texture(noise, cp * 0.0009).r;
	float n1 = texture(noise, cp * 0.0035).r, n2 = texture(noise, cp * 0.031).r, n3 = texture(noise, cp * 0.23).r;
	float slope = 1.0 - normalize(wn).y;
	float rock_m = smoothstep(0.27, 0.45, slope + (n2 - 0.5) * 0.16);
	float dry_m = smoothstep(0.38, 0.72, n1 + (n0 - 0.5) * 0.4);
	float shore = 1.0 - smoothstep(0.3, 2.2, wp.y + (n2 - 0.5) * 1.5);
	float road = clamp(mask(cp, 1.0) + mask(cp, 2.0), 0.0, 1.0), dirt = mask(cp, 3.0), pave = mask(cp, 4.0);
	float hard = max(road, pave);

	vec3 grass, dry, rock, asphalt, paving, gravel;
	vec3 nm = vec3(0.0, 0.0, 1.0);
	if (use_tex) {
		float k = n1;
		grass = tex2(grass_a, cp, 3.0, k) * mix(vec3(0.9, 1.0, 0.85), vec3(1.05, 1.0, 0.9), n2);
		dry = tex2(dry_a, cp, 3.5, k);
		vec3 bw = abs(normalize(wn)); bw = pow(bw, vec3(4.0)); bw /= (bw.x + bw.y + bw.z);
		rock = (texture(rock_a, wp.zy / 6.0).rgb * bw.x + texture(rock_a, wp.xz / 6.0).rgb * bw.y + texture(rock_a, wp.xy / 6.0).rgb * bw.z);
		asphalt = tex2(asphalt_a, cp, 4.0, k * 0.6);
		paving = texture(pave_a, cp / 2.0).rgb;
		gravel = tex2(gravel_a, cp, 3.0, k);
		vec3 ng = nrm2(grass_n, cp, 3.0), nr = nrm2(rock_n, wp.xz, 6.0), na = nrm2(asphalt_n, cp, 4.0), np = nrm2(pave_n, cp, 2.0), nv = nrm2(gravel_n, cp, 3.0);
		vec3 n = mix(ng, nrm2(dry_n, cp, 3.5), dry_m);
		n = mix(n, nr, rock_m); n = mix(n, nv, dirt); n = mix(n, np, pave); n = mix(n, na, road);
		nm = normalize(vec3(n.xy * mix(0.35, 1.0, (1.0 - smoothstep(20.0, 160.0, dist))), 1.0));
	} else {
		float n4 = mix(0.5, texture(noise, cp * 1.37).r, near_f);
		grass = mix(vec3(0.16, 0.24, 0.075), vec3(0.14, 0.20, 0.07), smoothstep(0.62, 0.85, n0)) * (0.80 + 0.40 * n2) * (0.88 + 0.24 * n4);
		dry = vec3(0.30, 0.29, 0.14) * (0.80 + 0.40 * n2) * (0.88 + 0.24 * n4);
		rock = mix(vec3(0.20, 0.20, 0.19), vec3(0.30, 0.29, 0.26), n2) * (0.75 + 0.5 * n3) * (0.9 + 0.2 * n4);
		asphalt = vec3(0.10, 0.10, 0.105) * (0.80 + 0.36 * n2) * (0.85 + 0.3 * n4);
		paving = vec3(0.44, 0.43, 0.40) * (0.84 + 0.3 * n3) * (0.9 + 0.2 * step(0.06, fract(cp.x / 1.5)) * step(0.06, fract(cp.y / 1.5)));
		gravel = vec3(0.31, 0.27, 0.21) * (0.74 + 0.5 * n3) * (0.85 + 0.3 * n4);
		if (near_f > 0.001) {
			float e = 0.08;
			float hx = texture(noise, (cp + vec2(e, 0.0)) * 1.37).r - texture(noise, (cp - vec2(e, 0.0)) * 1.37).r;
			float hz = texture(noise, (cp + vec2(0.0, e)) * 1.37).r - texture(noise, (cp - vec2(0.0, e)) * 1.37).r;
			float s = near_f * mix(1.6, 0.6, hard);
			nm = normalize(vec3(-hx * s, -hz * s, 1.0));
		}
	}
	// far away, keep the land's colours from going flat: large patches of greener and browner ground
	vec3 col = mix(grass, dry, dry_m);
	col *= mix(vec3(0.92, 1.03, 0.92), vec3(1.06, 0.98, 0.9), n0);
	col = mix(col, col * vec3(0.78, 0.74, 0.66), smoothstep(0.12, 0.27, slope));   // steep grass: thinner, earth shows
	col = mix(col, rock, rock_m);
	col = mix(col, gravel * vec3(0.8, 0.76, 0.7), shore);
	col = mix(col, gravel, dirt);
	col = mix(col, paving, pave);
	col = mix(col, asphalt, road);
	float paint;
	vec3 line = markings(cp, road, near_f, paint);
	col = mix(col, line * (0.85 + 0.15 * n3), paint * (0.75 + 0.25 * n2));
	float rough = mix(mix(0.95, 0.88, rock_m), 0.8, hard);

	// rain: everything darkens and turns glossy; puddles collect in low spots on roads, tracks and paving
	float w = smoothstep(0.22, 1.0, wet);
	float puddle = smoothstep(0.62, 0.72, n2 * 0.6 + n3 * 0.4 + w * 0.12) * max(max(road, dirt), pave) * smoothstep(0.35, 0.9, wet);
	col *= mix(1.0, 0.62, w * (1.0 - rock_m * 0.3));
	rough = mix(rough, mix(0.55, 0.3, hard), w);
	col = mix(col, col * 0.45, puddle);
	rough = mix(rough, 0.03, puddle);
	nm = normalize(mix(nm, vec3(0.0, 0.0, 1.0), puddle));
	// the terrain has no tangents: build them from the world axes (texture u runs along x, v along z)
	vec3 N = normalize(wn);
	vec3 T = normalize(vec3(1.0, 0.0, 0.0) - N * N.x);
	vec3 B = cross(T, N);   // (0, 0, 1) on flat ground
	NORMAL = normalize((VIEW_MATRIX * vec4(normalize(T * nm.x + B * nm.y + N * nm.z), 0.0)).xyz);
	ALBEDO = col;
	ROUGHNESS = rough;
	SPECULAR = mix(0.35, 0.5, w);
}
