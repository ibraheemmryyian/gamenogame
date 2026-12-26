// z1 lake and river water: dark and deep in the middle, clear at the shore, small waves that the wind roughens, sky and
// sun reflections that brighten at a low angle, and rain rings on the surface.
shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx, cull_disabled;
uniform vec3 deep : source_color = vec3(0.02, 0.05, 0.05);
uniform vec3 shallow : source_color = vec3(0.10, 0.16, 0.13);
uniform float wind = 0.4;
uniform float rain = 0.0;    // falling rain 0 to 1: ripples
uniform sampler2D noise : filter_linear_mipmap, repeat_enable;
uniform sampler2D depth_tex : hint_depth_texture, filter_linear;
varying vec3 wp;

void vertex() { wp = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz; }

float h21(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }

void fragment() {
	vec2 p = wp.xz;
	float t = TIME;
	float a = texture(noise, p * 0.035 + vec2(t * 0.012, t * 0.007) * (0.5 + wind)).r;
	float b = texture(noise, p * 0.11 - vec2(t * 0.02, -t * 0.015) * (0.5 + wind)).r;
	float c = texture(noise, (p + vec2(0.37, 0.0)) * 0.11 - vec2(t * 0.02, -t * 0.015) * (0.5 + wind)).r;
	float d = texture(noise, (p + vec2(0.0, 0.37)) * 0.11 - vec2(t * 0.02, -t * 0.015) * (0.5 + wind)).r;
	vec2 slope = vec2(c - b, d - b) * (1.5 + wind * 2.0) + vec2(a - 0.5) * 0.15;
	// rain rings: one expanding ring per cell, at a random time
	if (rain > 0.01) {
		vec2 cell = floor(p * 1.6); vec2 f = fract(p * 1.6) - 0.5;
		vec2 o = vec2(h21(cell), h21(cell + 7.7)) - 0.5;
		float ph = fract(t * 1.3 + h21(cell + 3.1));
		float r = length(f - o * 0.5);
		float ring = sin((r - ph * 0.5) * 60.0) * smoothstep(0.0, 0.05, r) * (1.0 - smoothstep(ph * 0.5 - 0.06, ph * 0.5, r)) * (1.0 - ph);
		slope += normalize(f - o * 0.5 + 1e-4) * ring * rain * 0.35;
	}
	NORMAL_MAP = normalize(vec3(-slope, 1.0)) * 0.5 + 0.5;
	// how deep the water is here, from the depth buffer, for the clear shore edge
	float depth = textureLod(depth_tex, SCREEN_UV, 0.0).r;
	vec4 up = INV_PROJECTION_MATRIX * vec4(SCREEN_UV * 2.0 - 1.0, depth, 1.0);
	float behind = -up.z / up.w - (-VERTEX.z);
	float clear = 1.0 - smoothstep(0.0, 3.5, behind);
	ALBEDO = mix(deep, shallow, clear * 0.7);
	ALPHA = mix(0.93, 0.35, clear);
	ROUGHNESS = 0.03 + 0.05 * wind;
	METALLIC = 0.0;
	SPECULAR = 0.6;
}
