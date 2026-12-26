// z1 sky: day, dusk and night colours from the game clock, sun and moon discs, stars, drifting clouds that
// thicken with rain, and a ring of far hills on the horizon so the land seems to go on past the map's edge.
shader_type sky;
render_mode use_debanding;

uniform vec3 sun_dir = vec3(0.3, 0.6, 0.5);      // towards the sun, below the horizon at night
uniform vec3 moon_dir = vec3(-0.3, 0.5, -0.5);   // towards the moon
uniform vec3 sun_color : source_color = vec3(1.0, 0.95, 0.87);
uniform float day_w = 1.0;      // weights of day, dusk and night (env.js)
uniform float dusk_w = 0.0;
uniform float night_w = 0.0;
uniform float overcast = 0.25;  // 0.25 clear to 0.9 heavy rain
uniform float brightness = 1.0;
uniform vec3 haze_color : source_color = vec3(0.56, 0.59, 0.62);
uniform float cloud_steps = 2.0; // 0 = flat clouds, more = softer, lit clouds
uniform float wind = 0.4;
uniform float sky_time = 0.0;   // seconds, for drifting clouds (the sky avoids TIME so its reflections don't re-render every frame)
uniform sampler2D cloud_noise : filter_linear_mipmap, repeat_enable;

float hash13(vec3 p) { p = fract(p * 0.1031); p += dot(p, p.zyx + 31.32); return fract((p.x + p.y) * p.z); }

// far hills on the horizon: height above the horizon (radians) for a compass direction
float ridge(vec3 d) {
	float az = atan(d.x, d.z);
	float r = 0.012 + 0.010 * sin(az * 3.0 + 1.3) + 0.007 * sin(az * 7.0 + 0.4) + 0.004 * sin(az * 17.0 + 2.1) + 0.002 * sin(az * 41.0);
	return max(r, 0.004);
}

float cloud_density(vec2 p, float cover) {
	float n = texture(cloud_noise, p).r * 0.62 + texture(cloud_noise, p * 2.7 + 0.31).r * 0.28 + texture(cloud_noise, p * 7.1 - 0.17).r * 0.10;
	return smoothstep(1.0 - cover, 1.0 - cover + 0.32, n);
}

void sky() {
	vec3 d = EYEDIR;
	float y = d.y;
	float h = max(y, 0.0);
	vec3 sd = normalize(sun_dir);
	float mu = dot(d, sd);
	vec3 flat_d = normalize(vec3(d.x, 0.0, d.z) + 1e-5);
	float sun_side = dot(flat_d, normalize(vec3(sd.x, 0.0, sd.z) + 1e-5)) * 0.5 + 0.5;

	// --- clear sky colour: zenith to horizon for day, dusk and night
	vec3 zen_day = vec3(0.10, 0.26, 0.66), hor_day = vec3(0.52, 0.66, 0.86);
	vec3 zen_dusk = vec3(0.13, 0.17, 0.36), hor_dusk = mix(vec3(0.34, 0.30, 0.42), vec3(1.15, 0.52, 0.22), pow(sun_side, 3.0));
	vec3 zen_night = vec3(0.0035, 0.006, 0.016), hor_night = vec3(0.018, 0.026, 0.045);
	float g = pow(1.0 - h, 4.0);
	vec3 col = mix(zen_day, hor_day, g) * day_w + mix(zen_dusk, hor_dusk, pow(1.0 - h, 2.5)) * dusk_w + mix(zen_night, hor_night, g) * night_w;
	// glow around the sun (strong at dusk, faint at noon)
	float mie = pow(max(mu, 0.0), 8.0) * 0.35 + pow(max(mu, 0.0), 64.0) * 0.8;
	col += sun_color * mie * (day_w * 0.55 + dusk_w * 1.4) * smoothstep(-0.12, 0.05, sd.y);

	// --- overcast: the sky flattens to grey
	float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
	vec3 grey = vec3(lum) * vec3(0.95, 1.0, 1.05) + vec3(0.30, 0.32, 0.34) * (day_w + dusk_w * 0.5 + night_w * 0.02) * 0.6;
	float oc = smoothstep(0.3, 0.9, overcast);
	col = mix(col, grey, oc * 0.85);

	// --- stars and moon at night
	if (night_w > 0.01 && y > 0.0) {
		vec3 sp = d * 320.0; vec3 cell = floor(sp);
		float s = hash13(cell);
		float star = step(0.9965, s) * smoothstep(0.55, 0.0, length(fract(sp) - 0.5)) * (0.5 + 0.5 * fract(s * 97.0));
		col += vec3(0.75, 0.82, 1.0) * star * night_w * (1.0 - oc) * smoothstep(0.0, 0.25, y) * 2.2;
		vec3 md = normalize(moon_dir);
		float mm = dot(d, md);
		float disc = smoothstep(0.99955, 0.99975, mm);
		float craters = 0.82 + 0.18 * hash13(floor(d * 2400.0));
		col += vec3(0.95, 0.97, 1.0) * disc * craters * 3.0 * night_w * (1.0 - oc * 0.9);
		col += vec3(0.30, 0.38, 0.55) * pow(max(mm, 0.0), 120.0) * 0.18 * night_w;
	}

	// --- sun disc
	float disc = smoothstep(0.99962, 0.99985, mu);
	col += sun_color * disc * 40.0 * (1.0 - oc) * smoothstep(-0.02, 0.02, sd.y);

	// --- clouds on a flat layer
	if (y > 0.0) {
		vec2 uv = d.xz / (y + 0.09) * 0.045 + vec2(sky_time, sky_time * 0.4) * 0.0006 * (0.5 + wind);
		float cover = mix(0.34, 0.96, smoothstep(0.25, 0.9, overcast));
		float dens = cloud_density(uv, cover);
		float lit = 1.0;
		if (cloud_steps > 0.5 && !AT_CUBEMAP_PASS) {
			// march a little towards the sun: denser cloud in that direction means a darker underside
			vec2 st = sd.xz / (max(sd.y, 0.05) + 0.09) * 0.004;
			float shade = 0.0;
			for (int i = 1; i <= 3; i++) { if (float(i) > cloud_steps) break; shade += cloud_density(uv + st * float(i), cover); }
			lit = 1.0 - 0.55 * shade / max(cloud_steps, 1.0);
		}
		vec3 sun_lit = sun_color * (day_w * 1.05 + dusk_w * 0.9) + vec3(0.10, 0.13, 0.22) * night_w;
		vec3 amb = mix(hor_day, vec3(0.5), 0.5) * day_w * 0.55 + vec3(0.35, 0.25, 0.30) * dusk_w + vec3(0.012, 0.016, 0.028) * night_w;
		vec3 ccol = amb + sun_lit * lit * 0.75;
		ccol = mix(ccol, ccol * vec3(0.45, 0.47, 0.50), smoothstep(0.5, 0.95, overcast));   // rain clouds are dark
		ccol += sun_color * pow(max(mu, 0.0), 12.0) * (1.0 - dens) * 0.6 * (day_w + dusk_w);   // silver lining
		float fade = smoothstep(0.0, 0.12, y);
		col = mix(col, ccol, dens * fade * 0.95);
	}

	// --- far hills and haze at the horizon
	vec3 haze = mix(haze_color * 1.1, col, 0.5);
	float r = ridge(d);
	float hill = 1.0 - smoothstep(r - 0.002, r + 0.002, y);
	vec3 hill_col = mix(haze * vec3(0.70, 0.78, 0.86), haze, 0.55 + 0.3 * smoothstep(-0.15, r, y));
	col = mix(col, haze, exp(-abs(y) * 40.0) * 0.35);
	col = mix(col, hill_col, hill);

	COLOR = col * brightness;
}
