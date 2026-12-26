## Loot lying on the ground (server messages loot {L} and lootGone {id}), drawn as small stand-in
## shapes, and the Take / Steal prompt the web client gives (client/src/player.js findTarget).
## Picking up sends interact {kind: "loot", id}.
extends Node3D

const COLORS := {"weapon": Color(0.2, 0.2, 0.22), "ammo": Color(0.6, 0.48, 0.2), "food": Color(0.55, 0.35, 0.2), "med": Color(0.85, 0.85, 0.8),
	"material": Color(0.5, 0.45, 0.38), "tool": Color(0.45, 0.42, 0.4)}

var items := {}       # item id -> {name, ...} (building/data/buildables.json)
var loot := {}        # id -> L
var _nodes := {}
var _mesh: BoxMesh


func _ready() -> void:
	_mesh = BoxMesh.new(); _mesh.size = Vector3(0.28, 0.12, 0.2)


func on_message(t: String, m: Dictionary) -> bool:
	if t == "loot": set_loot(m); return true
	if t == "lootGone": remove(int(m.id)); return true
	return false


func set_loot(L: Dictionary) -> void:
	L.id = int(L.id); remove(L.id); loot[L.id] = L
	var mi := MeshInstance3D.new(); mi.mesh = _mesh
	var m := StandardMaterial3D.new(); m.albedo_color = _colour(str(L.item)); m.roughness = 0.8; mi.material_override = m
	var h := hash(str(L.id))
	mi.transform = Transform3D(Basis(Vector3.UP, float(h % 628) / 100.0), Vector3(float(L.x), float(L.y) + 0.06, float(L.z)))
	add_child(mi); _nodes[L.id] = mi


func _colour(item: String) -> Color:
	var k: String = items.get(item, {}).get("kind", "")
	return COLORS.get(k, Color(0.55, 0.5, 0.42))


func remove(id: int) -> void:
	loot.erase(id)
	var n = _nodes.get(id)
	if n != null: n.queue_free(); _nodes.erase(id)


func clear() -> void:
	for id in _nodes.keys(): remove(id)


## the loot the crosshair offers, scored like findTarget; {} for none
func target(eye: Vector3, cam: Vector3, dir: Vector3, player: Dictionary, clear_line := Callable()) -> Dictionary:
	var best := {}
	for L in loot.values():
		if absf(L.x - player.x) >= 3 or absf(L.z - player.z) >= 3: continue
		var at := Vector3(L.x, L.y + 0.1, L.z)
		var s := _score(eye, cam, dir, at, 2.4, 0.55)
		if s < 0 or (not best.is_empty() and s >= best.score): continue
		if clear_line.is_valid() and clear_line.call(eye, at) < 0.9: continue
		var it: Dictionary = items.get(str(L.item), {}); var n := int(L.get("n", 1))
		var name: String = (str(it.name) + (" x%d" % n if n > 1 else "")) if it.has("name") else str(L.item)
		var e := {"kind": "loot", "id": L.id, "name": name, "point": at, "score": s}
		if L.get("own"): e.merge({"verb": "Steal", "steal": true, "hold": 0.6, "detail": "This belongs to Haven. It only counts if someone sees you"})
		else: e.merge({"verb": "Take", "hold": 0.25})
		best = e
	return best


static func _score(eye: Vector3, cam: Vector3, dir: Vector3, at: Vector3, reach: float, slack: float) -> float:
	var v := at - eye
	if Vector2(v.x, v.z).length() > reach or absf(v.y) > 2.6: return -1.0
	var c := at - cam; var along := c.dot(dir)
	if along <= 0: return -1.0
	var off := sqrt(maxf(0.0, c.length_squared() - along * along))
	if off > slack: return -1.0
	return off / slack + v.length() * 0.12
