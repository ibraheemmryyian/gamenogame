// People skinned on the GPU from a bone-matrix texture, the same scheme as the web client (client/src/render/skin.js).
// Each texture row is one pose: three texels per bone hold its 3x4 skinning matrix. A vertex blends up to three rows:
// two neighbouring frames of the current clip (r0, r1, t) and the pose it is fading out of (rp, weight bl).
//   crowd = true  (a MultiMesh of zombies): INSTANCE_CUSTOM = (r0, r1, t, rp), instance COLOR = (bl, unused, seed, 1);
//                 rp < 0 marks a far-crowd body whose clip loops in the shader: (first row, frames, phase, -fps)
//   crowd = false (one person):             instance uniforms pose = (r0, r1, t, rp), extra = (bl, unused, seed, 0)
// Mesh: CUSTOM0 = four bone indices (bytes), CUSTOM1 = their weights (bytes summing to 255).
shader_type spatial;
render_mode cull_back, depth_draw_opaque;

uniform sampler2D bones : filter_nearest, repeat_disable;
uniform bool crowd = false;
uniform bool zombie = false;
uniform sampler2D albedo_tex : source_color, filter_linear_mipmap_anisotropic, repeat_disable;
uniform sampler2D normal_tex : hint_normal, filter_linear_mipmap, repeat_disable;
uniform sampler2D arm_tex : hint_default_white, filter_linear_mipmap, repeat_disable;
uniform float normal_strength = 1.0;
instance uniform vec4 pose = vec4(0.0);
instance uniform vec4 extra = vec4(0.0);

varying vec3 rest_pos;
varying float seed;
varying float blood_k;

void add_bone(inout vec4 a, inout vec4 b, inout vec4 c, int bone, int row, float w) {
	int x = bone * 3;
	a += texelFetch(bones, ivec2(x, row), 0) * w;
	b += texelFetch(bones, ivec2(x + 1, row), 0) * w;
	c += texelFetch(bones, ivec2(x + 2, row), 0) * w;
}

void add_row(inout vec4 a, inout vec4 b, inout vec4 c, float row, float w, ivec4 si, vec4 sw) {
	if (w < 0.004) return;
	int r = int(row + 0.5);
	vec4 k = sw * w;
	add_bone(a, b, c, si.x, r, k.x);
	if (k.y > 0.0) add_bone(a, b, c, si.y, r, k.y);
	if (k.z > 0.0) add_bone(a, b, c, si.z, r, k.z);
	if (k.w > 0.0) add_bone(a, b, c, si.w, r, k.w);
}

void vertex() {
	vec4 p = crowd ? INSTANCE_CUSTOM : pose;
	vec4 e = crowd ? COLOR : extra;
	if (p.w < 0.0) {
		// a far crowd body: the clip loops here from TIME. p = (first row, frames, phase, -frames per second)
		float f = mod(TIME * -p.w + p.z, p.y);
		float a0 = floor(f);
		p = vec4(p.x + a0, p.x + mod(a0 + 1.0, p.y), f - a0, p.x + a0);
	}
	ivec4 si = ivec4(CUSTOM0 * 255.0 + 0.5);
	vec4 sw = CUSTOM1;
	sw /= max(0.001, sw.x + sw.y + sw.z + sw.w);
	vec4 a = vec4(0.0), b = vec4(0.0), c = vec4(0.0);
	float bl = e.x;
	add_row(a, b, c, p.x, (1.0 - p.z) * (1.0 - bl), si, sw);
	add_row(a, b, c, p.y, p.z * (1.0 - bl), si, sw);
	add_row(a, b, c, p.w, bl, si, sw);
	vec4 v = vec4(VERTEX, 1.0);
	rest_pos = VERTEX;
	VERTEX = vec3(dot(a, v), dot(b, v), dot(c, v));
	NORMAL = normalize(vec3(dot(a.xyz, NORMAL), dot(b.xyz, NORMAL), dot(c.xyz, NORMAL)));
	seed = e.z;
	COLOR = vec4(1.0);
}

float hash31(vec3 p) { p = fract(p * 0.3183099 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float vnoise(vec3 x) {
	vec3 i = floor(x); vec3 f = fract(x); f = f * f * (3.0 - 2.0 * f);
	return mix(mix(mix(hash31(i), hash31(i + vec3(1, 0, 0)), f.x), mix(hash31(i + vec3(0, 1, 0)), hash31(i + vec3(1, 1, 0)), f.x), f.y),
		mix(mix(hash31(i + vec3(0, 0, 1)), hash31(i + vec3(1, 0, 1)), f.x), mix(hash31(i + vec3(0, 1, 1)), hash31(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}

void fragment() {
	vec3 col = texture(albedo_tex, UV).rgb;
	vec3 arm = texture(arm_tex, UV).rgb;
	float rough = arm.g;
	if (zombie) {
		// every zombie a little different: tint, brightness and extra blood from its seed
		float s1 = fract(seed * 7.31), s2 = fract(seed * 13.7), s3 = fract(seed * 29.1);
		float cl = dot(col, vec3(0.3, 0.6, 0.1));
		vec3 tn = mix(vec3(1.1, 1.0, 0.9), vec3(0.88, 0.97, 1.1), s1);
		col = mix(vec3(cl), col, 0.62 + 0.3 * s2) * tn * (0.72 + 0.26 * s3);
		vec3 bp = rest_pos * vec3(9.0, 4.5, 9.0) + seed * 17.0;
		float bn = vnoise(bp) * 0.6 + vnoise(bp * 3.1) * 0.4;
		float zone = max(smoothstep(0.34, 0.0, length(vec3(rest_pos.x, (rest_pos.y - 1.38) * 0.75, rest_pos.z - 0.14))) * 0.9, smoothstep(0.55, 0.9, abs(rest_pos.x) * 2.0) * 0.35);
		float bl = smoothstep(0.80 - 0.22 * zone * s2, 0.86 - 0.2 * zone * s2, bn) * 0.7;
		col = mix(col, vec3(0.16, 0.025, 0.018) * (0.5 + bn), bl);
		rough = mix(rough, 0.32, bl * 0.8);
		col *= mix(vec3(1.0), vec3(0.6, 0.55, 0.47), smoothstep(0.9, 0.05, rest_pos.y) * 0.6);
	}
	ALBEDO = col;
	ROUGHNESS = rough;
	METALLIC = arm.b;
	AO = arm.r;
	AO_LIGHT_AFFECT = 0.6;
	// normal map without stored tangents: build the frame from screen-space derivatives
	vec3 nm = texture(normal_tex, UV).xyz * 2.0 - 1.0;
	nm.xy *= normal_strength;
	vec3 n = normalize(NORMAL);
	vec3 dp1 = dFdx(VERTEX), dp2 = dFdy(VERTEX);
	vec2 du1 = dFdx(UV), du2 = dFdy(UV);
	vec3 dp2p = cross(dp2, n), dp1p = cross(n, dp1);
	vec3 t = dp2p * du1.x + dp1p * du2.x;
	vec3 bt = dp2p * du1.y + dp1p * du2.y;
	float im = inversesqrt(max(1e-12, max(dot(t, t), dot(bt, bt))));
	NORMAL = normalize(mat3(t * im, bt * im, n) * normalize(nm));
}
