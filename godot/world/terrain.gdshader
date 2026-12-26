// Terrain surface: grass, dirt, rock, gravel tracks, asphalt and pavement, chosen from the game's own surface map
// (streets, highways, dirt tracks, pavement) and from the slope and height of the ground, and blended by each
// texture's height so grass grows between stones instead of fading into them.
// Textures: godot/world/assets/terrain (made by tools/make_textures.py), layers in WorldTerrain.LAYERS order.
// Each layer is sampled twice at different sizes and angles so the tiling doesn't show, rock is projected from three
// sides so steep banks don't stretch, and big soft colour changes across the map keep far ground from looking flat.
shader_type spatial;
render_mode diffuse_burley;

uniform sampler2D surf : filter_nearest;
uniform sampler2D noise : filter_linear_mipmap, repeat_enable;
uniform sampler2DArray albedo : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2DArray normals : filter_linear_mipmap_anisotropic, repeat_enable;
uniform float half_size = 768.0;
uniform float map_size = 1536.0;
// metres per tile for grass, dirt, rock, gravel, asphalt, concrete
const float TILE[6] = float[](2.6, 3.2, 7.0, 2.8, 4.5, 3.5);
uniform float tile_scale = 1.0;
uniform float normal_strength = 1.0;
uniform float rock_slope = 0.23;     // 1 - cos(slope angle) where bare rock starts (0.23 is about 40 degrees)
uniform vec3 tint : source_color = vec3(1.0);  // for the graphics module: overall colour grade of the ground
uniform float far_fade = 420.0;      // beyond this the fine bumps fade out (no shimmer)

varying vec3 wp;
varying vec3 wn;

const int GRASS = 0;
const int DIRT = 1;
const int ROCK = 2;
const int GRAVEL = 3;
const int ASPHALT = 4;
const int CONCRETE = 5;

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

// one layer seen from above: two samples at different sizes and angles, mixed by a slow noise
void top(int l, vec2 xz, float mixk, out vec4 a, out vec4 n) {
	vec2 uv = xz / (TILE[l] * tile_scale);
	vec2 uv2 = mat2(vec2(0.8, 0.6), vec2(-0.6, 0.8)) * uv * 0.37 + vec2(0.31, 0.17);
	vec4 a1 = texture(albedo, vec3(uv, float(l))), a2 = texture(albedo, vec3(uv2, float(l)));
	vec4 n1 = texture(normals, vec3(uv, float(l))), n2 = texture(normals, vec3(uv2, float(l)));
	a = mix(a1, a2, mixk); n = mix(n1, n2, mixk * 0.5);
}

// tangent-space normal (x right, y down the texture, z out) to a world-space offset on a surface facing `axis`
vec3 bend(vec4 t, int axis) {
	vec2 d = (t.xy * 2.0 - 1.0);
	if (axis == 1) return vec3(d.x, 0.0, d.y);   // ground seen from above
	if (axis == 0) return vec3(0.0, d.y, d.x);   // facing x
	return vec3(d.x, d.y, 0.0);                  // facing z
}

void fragment() {
	vec2 cp = wp.xz + half_size;
	float dist = length(wp - CAMERA_POSITION_WORLD);
	float n0 = texture(noise, cp * 0.0011).r, n1 = texture(noise, cp * 0.0047).r, n2 = texture(noise, cp * 0.023).r, n3 = texture(noise, cp * 0.11).r;
	vec3 gn = normalize(wn);
	float slope = 1.0 - gn.y;
	float mixk = smoothstep(0.3, 0.7, n2);

	// what the ground is made of here, before the textures' own heights decide the edges
	float w[6];
	w[GRASS] = 1.0;
	w[DIRT] = max(max(smoothstep(0.58, 0.78, n1 * 0.6 + n3 * 0.4) * 0.9, smoothstep(0.08, 0.17, slope + (n2 - 0.5) * 0.08) * 0.85),
		1.0 - smoothstep(0.4, 2.2, wp.y + (n2 - 0.5) * 1.5));
	w[ROCK] = smoothstep(rock_slope - 0.04, rock_slope + 0.06, slope + (n2 - 0.5) * 0.1 + (n3 - 0.5) * 0.04);
	float road = clamp(mask(cp, 1.0) + mask(cp, 2.0), 0.0, 1.0), track = mask(cp, 3.0), pave = mask(cp, 4.0);
	w[GRAVEL] = track;
	w[ASPHALT] = road;
	w[CONCRETE] = pave;
	// roads and pavement win over the natural ground under them; rock wins over grass and dirt on steep banks
	float made = max(max(road, pave), track);
	w[GRASS] *= (1.0 - w[ROCK]) * (1.0 - made);
	w[DIRT] *= (1.0 - w[ROCK]) * (1.0 - made) * 1.6;
	w[ROCK] *= 1.0 - made;

	vec4 A[6]; vec4 N[6];
	float best = 0.0;
	for (int l = 0; l < 6; l++) {
		A[l] = vec4(0.0); N[l] = vec4(0.0, 0.0, 0.0, 0.9);
		if (w[l] < 0.01) { w[l] = 0.0; continue; }
		if (l == ROCK) {
			// three projections, weighted by how much the ground faces each way
			vec3 bw = pow(abs(gn), vec3(4.0)); bw /= bw.x + bw.y + bw.z;
			vec4 ax, nx, ay, ny, az, nz;
			float s = 1.0 / (TILE[ROCK] * tile_scale);
			ax = texture(albedo, vec3(wp.zy * s, float(ROCK))); nx = texture(normals, vec3(wp.zy * s, float(ROCK)));
			top(ROCK, wp.xz, mixk, ay, ny);
			az = texture(albedo, vec3(wp.xy * s, float(ROCK))); nz = texture(normals, vec3(wp.xy * s, float(ROCK)));
			A[l] = ax * bw.x + ay * bw.y + az * bw.z;
			N[l] = vec4(bend(nx, 0) * bw.x + bend(ny, 1) * bw.y + bend(nz, 2) * bw.z, nx.a * bw.x + ny.a * bw.y + nz.a * bw.z);
		} else {
			top(l, wp.xz, mixk, A[l], N[l]);
			N[l] = vec4(bend(N[l], 1), N[l].a);
		}
		best = max(best, A[l].a + w[l]);
	}
	// height blend: only the layers whose texture height plus weight comes near the top show, so edges follow stones and tufts
	vec3 col = vec3(0.0); vec3 off = vec3(0.0); float rough = 0.0; float sum = 0.0;
	for (int l = 0; l < 6; l++) {
		if (w[l] <= 0.0) continue;
		float k = max(A[l].a + w[l] - (best - 0.25), 0.0);
		col += A[l].rgb * k; off += N[l].xyz * k; rough += N[l].a * k; sum += k;
	}
	col /= max(sum, 1e-4); off /= max(sum, 1e-4); rough /= max(sum, 1e-4);

	// slow colour changes across the map: drier and greener patches, darker damp hollows
	float dry = smoothstep(0.35, 0.75, n0);
	col *= mix(vec3(0.92, 1.0, 0.9), vec3(1.08, 1.02, 0.86), dry) * (0.88 + 0.24 * n1);
	// far away the fine detail averages out: keep the colour, drop the bumps
	float fade = smoothstep(far_fade * 0.5, far_fade, dist);
	vec3 nw = normalize(gn + off * normal_strength * (1.0 - fade * 0.8));
	ALBEDO = col * tint;
	NORMAL = normalize((VIEW_MATRIX * vec4(nw, 0.0)).xyz);
	ROUGHNESS = rough;
	SPECULAR = 0.35;
}
