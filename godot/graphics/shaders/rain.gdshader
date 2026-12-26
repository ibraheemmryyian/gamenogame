// Falling rain streaks: thin, faint, lit by the sky, fading out very close to the eye and far away.
shader_type spatial;
render_mode unshaded, blend_mix, depth_draw_never, cull_disabled, shadows_disabled;
uniform vec3 tint : source_color = vec3(0.7, 0.75, 0.8);
uniform float strength = 0.35;

void fragment() {
	float across = 1.0 - abs(UV.x * 2.0 - 1.0);
	float along = smoothstep(0.0, 0.3, UV.y) * smoothstep(1.0, 0.6, UV.y);
	float d = -VERTEX.z;
	float fade = smoothstep(0.4, 1.6, d) * (1.0 - smoothstep(18.0, 34.0, d));
	ALBEDO = tint;
	ALPHA = across * along * fade * strength;
}
