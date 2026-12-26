extends RefCounted
## Checks the graphics module's ports of the web game's clock and weather (shared/rng.js, client/src/render/env.js,
## client/src/main.js) against answers from the JavaScript, and that every picture preset sets every option.

const HASH := [[0, 0, 0, 2746606380], [1, 7, 1337, 4285007109], [-3, 7, 1337, 1529708158], [123456, 7, 1337, 1681987891], [4000000000, 5, 99, 1437446744]]
const NOISE := [[9.0, 0.7525364354435459], [13.5, 0.8658761613262139], [33.2, 0.4580681676467978], [57.8, 0.21441875654272735], [100.1, 0.5770405448250755], [250.75, 0.7097470376611454]]
# rain for seed 1337, days 1 to 6, every 1.5 hours (node, shared/rng.js noise2 with main.js's formula)
const RAIN := [0, 0.373931, 0.952547, 0, 0, 0, 0, 0, 0.38109, 0.937579, 0.673359, 0.369106, 0.62744, 1, 1, 0.527965, 0.191373, 0, 0, 0, 0.90842, 0.269045, 0, 0, 0, 0.124, 0, 0, 0, 0.991058, 0.325271, 0, 0, 0, 0.725418, 0, 0, 0, 0.394659, 0.446338, 0, 0, 0, 0, 0, 0, 0, 0.51244, 0.42171, 0, 0, 0.062697, 0.713828, 0.866682, 1, 0.284491, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.276119, 0.615421, 0.657041, 0.690627, 1, 1, 0.262421, 0, 0, 0, 0.441417, 0, 0, 0, 0, 0, 0, 0.056984, 1, 1, 0.412972, 0, 0.315053, 1, 1, 1, 0.949619, 0.079412, 0, 0.244629, 0.725119]


static func run(t) -> void:
	var C = load("res://graphics/sky_clock.gd")
	for h in HASH: t.check(C.hash32(h[0], h[1], h[2]) == h[3], "hash32(%d, %d, %d) matches shared/rng.js" % [h[0], h[1], h[2]])
	for n in NOISE: t.check(absf(C.noise2(n[0] / 3.4, 7.0, 1337) - n[1]) < 1e-9, "noise2 at hour %.2f matches shared/rng.js" % n[0])
	var i := 0
	for d in range(1, 7):
		var hh := 0.0
		while hh < 24.0:
			t.check(absf(C.rain_at(d, hh, 1337) - RAIN[i]) < 2e-6, "rain on day %d at %.1f h matches the web build" % [d, hh])
			i += 1; hh += 1.5
	# env.js keys: noon is full day, midnight full night, dusk in between
	var noon: Dictionary = C.sample(12.0, 0.0)
	t.check(is_equal_approx(noon.day, 1.0) and is_equal_approx(noon.night, 0.0) and absf(noon.ambient - 0.95) < 1e-6 and absf(noon.exposure - 1.12) < 1e-6, "noon sky values")
	var mid: Dictionary = C.sample(0.0, 0.0)
	t.check(is_equal_approx(mid.night, 1.0) and mid.is_moon, "midnight is night and lit by the moon")
	var dusk: Dictionary = C.sample(19.0, 0.0)
	t.check(dusk.dusk > 0.5, "7 PM is dusk")
	var wet: Dictionary = C.sample(12.0, 1.0)
	t.check(absf(wet.wet - 1.0) < 1e-6 and absf(wet.falling - 1.0) < 1e-6 and absf(wet.wind - 1.3) < 1e-6, "heavy rain: soaked, falling, windy")
	t.check(wet.sun_strength < noon.sun_strength * 0.3, "rain dims the sun")
	# the light never drops below ~11.5 degrees, so shadows stay finite (env.js)
	var lowest := 1.0
	for k in 96: lowest = minf(lowest, C.light_dir(k * 0.25).y)
	t.check(lowest >= sin(0.2) - 1e-4, "sun and moon stay at least 0.2 rad up")
	t.check(C.true_sun_dir(0.0).y < 0.0 and C.true_sun_dir(12.6).y > 0.75, "the sky's sun is below the horizon at midnight and high at noon")
	# presets: all have the same options, and get heavier from low to ultra
	var Q = load("res://graphics/graphics_quality.gd")
	var keys: Array = Q.PRESETS.low.keys(); keys.sort()
	for n in Q.NAMES:
		var k2: Array = Q.PRESETS[n].keys(); k2.sort()
		t.check(k2 == keys, "preset %s sets every option" % n)
	t.check(Q.PRESETS.low.shadow_distance < Q.PRESETS.medium.shadow_distance and Q.PRESETS.high.shadow_distance < Q.PRESETS.ultra.shadow_distance, "shadow reach grows with quality")
	t.check(Q.PRESETS.low.rain_drops < Q.PRESETS.ultra.rain_drops, "more rain drops on higher quality")
