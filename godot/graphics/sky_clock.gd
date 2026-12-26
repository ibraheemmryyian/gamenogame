class_name SkyClock
extends RefCounted
## The web game's time of day and weather, ported from client/src/render/env.js and client/src/main.js,
## so both clients show the same sky at the same moment: sun and moon path, light colour and strength,
## ambient level, haze colour, exposure, and the rain that everyone sees (it depends only on the clock).

## hour keys from env.js: weights of [day, dusk, night], ambient level, sun colour, sun strength, haze colour, haze glow, exposure
const KEYS := [
	{"h": 0.0, "w": [0, 0, 1], "amb": 0.055, "sun": [0.42, 0.55, 0.85], "si": 0.10, "fog": [0.012, 0.016, 0.024], "glow": [0.004, 0.006, 0.010], "ex": 1.9},
	{"h": 4.8, "w": [0, 0, 1], "amb": 0.06, "sun": [0.42, 0.55, 0.85], "si": 0.09, "fog": [0.014, 0.019, 0.028], "glow": [0.004, 0.006, 0.010], "ex": 1.9},
	{"h": 6.2, "w": [0, 1, 0], "amb": 0.34, "sun": [1.0, 0.62, 0.40], "si": 0.5, "fog": [0.20, 0.205, 0.225], "glow": [0.24, 0.13, 0.06], "ex": 1.35},
	{"h": 8.0, "w": [0.8, 0.2, 0], "amb": 0.75, "sun": [1.0, 0.88, 0.74], "si": 1.0, "fog": [0.45, 0.475, 0.50], "glow": [0.17, 0.13, 0.09], "ex": 1.2},
	{"h": 12.0, "w": [1, 0, 0], "amb": 0.95, "sun": [1.0, 0.95, 0.87], "si": 1.25, "fog": [0.56, 0.59, 0.62], "glow": [0.10, 0.09, 0.07], "ex": 1.12},
	{"h": 16.5, "w": [1, 0, 0], "amb": 0.85, "sun": [1.0, 0.90, 0.76], "si": 1.15, "fog": [0.50, 0.52, 0.54], "glow": [0.16, 0.12, 0.08], "ex": 1.18},
	{"h": 18.8, "w": [0.1, 0.9, 0], "amb": 0.40, "sun": [1.0, 0.60, 0.36], "si": 0.6, "fog": [0.23, 0.215, 0.22], "glow": [0.26, 0.13, 0.05], "ex": 1.3},
	{"h": 20.5, "w": [0, 0.25, 0.75], "amb": 0.10, "sun": [0.45, 0.56, 0.85], "si": 0.10, "fog": [0.028, 0.034, 0.048], "glow": [0.01, 0.01, 0.015], "ex": 1.75},
	{"h": 24.0, "w": [0, 0, 1], "amb": 0.055, "sun": [0.42, 0.55, 0.85], "si": 0.10, "fog": [0.012, 0.016, 0.024], "glow": [0.004, 0.006, 0.010], "ex": 1.9},
]
const DAY_SECONDS := 1800.0   # shared/constants.js: one in-game day in real seconds
const HOURS_PER_SECOND := 24.0 / DAY_SECONDS
const M32 := 0xFFFFFFFF


static func _sstep(a: float, b: float, x: float) -> float:
	var t := clampf((x - a) / (b - a), 0.0, 1.0)
	return t * t * (3.0 - 2.0 * t)


static func _mix3(a: Array, b: Array, t: float) -> Color:
	return Color(lerpf(a[0], b[0], t), lerpf(a[1], b[1], t), lerpf(a[2], b[2], t))


## everything env.js apply() works out for an hour (0-24) and a rain amount (0-1)
static func sample(hour: float, rain: float) -> Dictionary:
	var h := fposmod(hour, 24.0); var r := clampf(rain, 0.0, 1.0)
	var i := 0
	while i < KEYS.size() - 2 and float(KEYS[i + 1].h) <= h: i += 1
	var a: Dictionary = KEYS[i]; var b: Dictionary = KEYS[i + 1]
	var t := _sstep(a.h, b.h, h)
	var w := _mix3(a.w, b.w, t)
	var night := clampf(w.b, 0.0, 1.0)
	var glow := _mix3(a.glow, b.glow, t) * (1.0 - 0.8 * r)
	var fog := _mix3(a.fog, b.fog, t) * lerpf(1.0, 0.8, r)
	var day := h > 5.6 and h < 19.6
	var p := (h - 5.6) / 14.0 if day else ((h + 24.0 if h < 12.0 else h) - 19.6) / 10.0
	var sun_fade := _sstep(0.0, 0.06, minf(p, 1.0 - p))
	return {
		"hour": h, "rain": r, "day": w.r, "dusk": w.g, "night": night,
		"ambient": lerpf(a.amb, b.amb, t) * lerpf(1.0, 0.72, r),
		"sun_color": _mix3(a.sun, b.sun, t), "sun_strength": lerpf(a.si, b.si, t) * lerpf(1.15, 0.25, r) * sun_fade,
		"haze": Color(fog.r, fog.g, fog.b), "haze_glow": Color(glow.r, glow.g, glow.b),
		"exposure": lerpf(a.ex, b.ex, t),
		"wet": lerpf(0.22, 1.0, _sstep(0.2, 0.75, r)), "falling": _sstep(0.55, 0.9, r), "wind": lerpf(0.4, 1.3, r),
		"overcast": lerpf(0.25, 0.9, r) * (1.0 - night * 0.6),
		"light_dir": light_dir(h), "is_moon": not day,
	}


## direction towards the sun by day and the moon by night, never lower than ~12 degrees so shadows stay finite (env.js)
static func light_dir(hour: float) -> Vector3:
	var h := fposmod(hour, 24.0)
	var day := h > 5.6 and h < 19.6
	var p := (h - 5.6) / 14.0 if day else ((h + 24.0 if h < 12.0 else h) - 19.6) / 10.0
	var el := maxf(0.2, sin(p * PI) * (0.95 if day else 0.8))
	var az := lerpf(-1.9, 1.9, p) + 0.5
	return Vector3(sin(az) * cos(el), sin(el), cos(az) * cos(el)).normalized()


## where the sun really is, below the horizon at night, for the sky's sun disc and glow (the light itself uses light_dir)
static func true_sun_dir(hour: float) -> Vector3:
	var p := (fposmod(hour, 24.0) - 5.6) / 14.0   # 0 at sunrise, 1 at sunset, past both at night
	var el := sin(p * PI) * 0.95
	var az := lerpf(-1.9, 1.9, clampf(p, -0.4, 1.4)) + 0.5
	return Vector3(sin(az) * cos(el), sin(el), cos(az) * cos(el)).normalized()


## rain everyone sees at once (client/src/main.js): clamp((noise2(h / 3.4, 7, seed) - .62) / .2, 0, 1), h = day * 24 + hour
static func rain_at(day: int, hour: float, seed: int) -> float:
	var h := float(day) * 24.0 + hour
	return clampf((noise2(h / 3.4, 7.0, seed) - 0.62) / 0.2, 0.0, 1.0)


## Math.imul for 32-bit values, without overflowing 64-bit ints
static func imul(a: int, b: int) -> int:
	a &= M32; b &= M32
	return ((a & 0xFFFF) * b + ((((a >> 16) * b) & 0xFFFF) << 16)) & M32


## shared/rng.js hash32, bit for bit
static func hash32(a: int, b := 0, c := 0) -> int:
	var h := imul((a & M32) ^ 0x9e3779b9, 0x85ebca6b)
	h = imul(h ^ (h >> 13) ^ (b & M32), 0xc2b2ae35)
	h = imul(h ^ (h >> 16) ^ (c & M32), 0x27d4eb2f)
	h ^= h >> 15
	return h & M32


## shared/rng.js noise2: smooth value noise
static func noise2(x: float, y: float, seed: int) -> float:
	var xi := int(floor(x)); var yi := int(floor(y))
	var fu := x - xi; var fv := y - yi
	var u := fu * fu * (3.0 - 2.0 * fu); var v := fv * fv * (3.0 - 2.0 * fv)
	var a := hash32(xi, yi, seed) / 4294967296.0; var b := hash32(xi + 1, yi, seed) / 4294967296.0
	var c := hash32(xi, yi + 1, seed) / 4294967296.0; var d := hash32(xi + 1, yi + 1, seed) / 4294967296.0
	return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v
