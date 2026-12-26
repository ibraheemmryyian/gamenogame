class_name SoundBank
extends RefCounted
## Every sound the web build synthesises, rendered to files by tools/export-sounds.mjs. Names match the recipes in
## client/src/audio/synth.js ('pistol', 'step_grass', 'loop:wind' ...). pick() never repeats the variant it gave last.

const DIR := "res://audio/sfx/"

var manifest: Dictionary = {}
var streams: Dictionary = {}  # name -> Array[AudioStream]
var _last: Dictionary = {}


func _init(dir := DIR) -> void:
	var txt := FileAccess.get_file_as_string(dir + "manifest.json")
	var m = JSON.parse_string(txt) if txt != "" else null
	if not (m is Dictionary):
		push_warning("[audio] no sound manifest at %s; run node tools/export-sounds.mjs" % dir); return
	manifest = m
	for name in manifest.sounds:
		var e: Dictionary = manifest.sounds[name]; var list: Array = []
		for f in e.files:
			var s := _load(dir + str(f))
			if s == null: continue
			if e.get("loop", false): _set_loop(s)
			list.append(s)
		if not list.is_empty(): streams[name] = list


static func _load(path: String) -> AudioStream:
	if ResourceLoader.exists(path):
		var r = load(path)
		if r is AudioStream: return r
	# not imported (a fresh checkout before the editor has opened it): read the file directly
	if not FileAccess.file_exists(path): return null
	if path.ends_with(".ogg"): return AudioStreamOggVorbis.load_from_file(path)
	if path.ends_with(".wav"): return AudioStreamWAV.load_from_file(path)
	return null


static func _set_loop(s: AudioStream) -> void:
	if s is AudioStreamOggVorbis: s.loop = true
	elif s is AudioStreamWAV:
		s.loop_mode = AudioStreamWAV.LOOP_FORWARD; s.loop_begin = 0
		s.loop_end = int(s.get_length() * s.mix_rate)


func has(name: String) -> bool:
	return streams.has(name)


func count(name: String) -> int:
	return streams.get(name, []).size()


## a variant, never the one this sound played last time: repeats are what make synthesised sound read as fake
func pick(name: String) -> AudioStream:
	var v: Array = streams.get(name, [])
	if v.is_empty(): return null
	var i := randi() % v.size()
	if v.size() > 1 and i == _last.get(name, -1): i = (i + 1 + randi() % (v.size() - 1)) % v.size()
	_last[name] = i
	return v[i]
