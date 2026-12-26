class_name Rng
extends RefCounted
## Port of shared/rng.js hash32, so variant choices (which tree model, which building look) match the web build.

static func _imul(a: int, b: int) -> int: return ((a & 0xFFFFFFFF) * (b & 0xFFFFFFFF)) & 0xFFFFFFFF

static func hash32(a: int, b := 0, c := 0) -> int:
	var h := _imul((a & 0xFFFFFFFF) ^ 0x9e3779b9, 0x85ebca6b)
	h = _imul(h ^ (h >> 13) ^ (b & 0xFFFFFFFF), 0xc2b2ae35)
	h = _imul(h ^ (h >> 16) ^ (c & 0xFFFFFFFF), 0x27d4eb2f)
	h ^= h >> 15
	return h & 0xFFFFFFFF
