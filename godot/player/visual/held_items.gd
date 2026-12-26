class_name HeldItems
extends RefCounted
## Stand-in models for what a person holds, built from boxes and cylinders so the module needs no asset files.
## Every model holds its grip at the origin with the barrel or blade along -Z (Godot's forward) and up along +Y.
## When the real props are imported (the web client uses Poly Haven models), swap make() for a scene lookup;
## keep the same grip convention and nothing else has to change.

const METAL := Color(0.16, 0.16, 0.17)
const DARK := Color(0.09, 0.09, 0.1)
const WOOD := Color(0.42, 0.27, 0.15)
const STEEL := Color(0.62, 0.63, 0.65)
const RED := Color(0.55, 0.12, 0.1)
const OLIVE := Color(0.3, 0.33, 0.22)

static var _mats: Dictionary = {}


static func _mat(c: Color, metal := 0.0) -> StandardMaterial3D:
	var k := "%s%f" % [c.to_html(), metal]
	if not _mats.has(k):
		var m := StandardMaterial3D.new()
		m.albedo_color = c; m.metallic = metal; m.roughness = 0.55 if metal > 0.0 else 0.85
		_mats[k] = m
	return _mats[k]


static func _box(root: Node3D, size: Vector3, at: Vector3, c: Color, metal := 0.0, rot := Vector3.ZERO) -> MeshInstance3D:
	var mi := MeshInstance3D.new()
	var b := BoxMesh.new(); b.size = size; b.material = _mat(c, metal)
	mi.mesh = b; mi.position = at; mi.rotation = rot
	root.add_child(mi); return mi


## a cylinder lying along -Z from z0 to z1 (z1 further forward, so more negative)
static func _rod(root: Node3D, r: float, z0: float, z1: float, c: Color, metal := 0.0, y := 0.0, r2 := -1.0) -> MeshInstance3D:
	var mi := MeshInstance3D.new()
	var m := CylinderMesh.new(); m.top_radius = r if r2 < 0.0 else r2; m.bottom_radius = r; m.height = absf(z1 - z0)
	m.radial_segments = 10; m.rings = 1; m.material = _mat(c, metal)
	mi.mesh = m; mi.rotation.x = -PI / 2; mi.position = Vector3(0, y, (z0 + z1) * 0.5)
	root.add_child(mi); return mi


## a handle held in the fist, running forward from the grip (melee weapons and tools, like the web client's models)
static func _handle(root: Node3D, r: float, length: float, c: Color) -> void:
	_rod(root, r, 0.08, -(length - 0.08), c)


static func make(id: String) -> Node3D:
	if id == "":
		return null
	var d := PlayerData.item(id)
	var root := Node3D.new(); root.name = "Held_" + id
	match id:
		"pistol":
			_box(root, Vector3(0.03, 0.11, 0.045), Vector3(0, -0.03, 0.01), DARK, 0.0, Vector3(0.25, 0, 0))
			_box(root, Vector3(0.032, 0.04, 0.2), Vector3(0, 0.035, -0.07), METAL, 0.6)
		"rifle":
			_rod(root, 0.012, -0.25, -0.95, METAL, 0.7, 0.04)
			_box(root, Vector3(0.05, 0.07, 0.55), Vector3(0, 0.02, -0.08), WOOD)
			_box(root, Vector3(0.045, 0.11, 0.22), Vector3(0, -0.02, 0.27), WOOD).name = "Stock"
			_rod(root, 0.018, -0.05, -0.3, DARK, 0.5, 0.1) # scope
		"carbine":
			_box(root, Vector3(0.05, 0.08, 0.42), Vector3(0, 0.03, -0.12), METAL, 0.4)
			_rod(root, 0.011, -0.33, -0.62, DARK, 0.6, 0.04)
			_box(root, Vector3(0.035, 0.14, 0.06), Vector3(0, -0.06, -0.12), DARK, 0.0, Vector3(-0.25, 0, 0))
			_box(root, Vector3(0.04, 0.1, 0.2), Vector3(0, 0.0, 0.2), DARK).name = "Stock"
			_box(root, Vector3(0.006, 0.03, 0.01), Vector3(0, 0.07, -0.58), DARK) # front sight
		"shotgun":
			_rod(root, 0.018, -0.15, -0.9, METAL, 0.6, 0.04)
			_rod(root, 0.022, -0.35, -0.6, WOOD, 0.0, 0.0) # pump
			_box(root, Vector3(0.05, 0.08, 0.2), Vector3(0, 0.02, -0.05), METAL, 0.4)
			_box(root, Vector3(0.045, 0.11, 0.3), Vector3(0, -0.02, 0.22), WOOD).name = "Stock"
		"bow":
			_box(root, Vector3(0.025, 0.12, 0.03), Vector3.ZERO, WOOD)
			_box(root, Vector3(0.02, 0.5, 0.025), Vector3(0, 0.3, 0.08), WOOD, 0.0, Vector3(-0.3, 0, 0))
			_box(root, Vector3(0.02, 0.5, 0.025), Vector3(0, -0.3, 0.08), WOOD, 0.0, Vector3(0.3, 0, 0))
		"knife":
			_handle(root, 0.014, 0.12, DARK)
			_box(root, Vector3(0.004, 0.03, 0.18), Vector3(0, 0, -0.15), STEEL, 0.8)
		"machete":
			_handle(root, 0.015, 0.14, DARK)
			_box(root, Vector3(0.004, 0.05, 0.45), Vector3(0, 0.005, -0.3), STEEL, 0.8)
		"bat":
			_rod(root, 0.016, 0.08, -0.77, WOOD, 0.0, 0.0, 0.035)
		"crowbar":
			_handle(root, 0.011, 0.75, Color(0.45, 0.1, 0.08))
			_box(root, Vector3(0.02, 0.09, 0.02), Vector3(0, 0.04, -0.66), Color(0.45, 0.1, 0.08), 0.5)
		"axe":
			_handle(root, 0.016, 0.72, WOOD)
			_box(root, Vector3(0.025, 0.17, 0.12), Vector3(0, 0.06, -0.58), METAL, 0.7)
		"sledge":
			_handle(root, 0.018, 0.85, WOOD)
			_box(root, Vector3(0.08, 0.22, 0.08), Vector3(0, 0, -0.74), METAL, 0.6)
		"hammer":
			_handle(root, 0.013, 0.32, WOOD)
			_box(root, Vector3(0.03, 0.12, 0.03), Vector3(0, 0.02, -0.23), METAL, 0.7)
		"flashlight":
			_rod(root, 0.018, 0.05, -0.15, DARK, 0.3, 0.0, 0.024)
		"grenade":
			_rod(root, 0.025, 0.04, -0.06, OLIVE)
			_handle(root, 0.012, 0.2, WOOD)
		"molotov":
			_handle(root, 0.032, 0.18, Color(0.3, 0.45, 0.25, 0.8))
			_box(root, Vector3(0.03, 0.03, 0.06), Vector3(0, 0, -0.15), Color(0.8, 0.75, 0.6))
		"log":
			_rod(root, 0.12, 0.6, -0.6, Color(0.36, 0.24, 0.14))
		_:
			var k := str(d.get("kind", ""))
			if k == "drink":
				_handle(root, 0.032, 0.14, Color(0.35, 0.55, 0.75, 0.9))
			elif k == "med":
				_box(root, Vector3(0.08, 0.05, 0.11), Vector3(0, 0.0, 0), Color(0.85, 0.85, 0.8))
				_box(root, Vector3(0.082, 0.02, 0.04), Vector3(0, 0.0, 0), RED)
			elif k == "food":
				_handle(root, 0.035, 0.1, Color(0.7, 0.55, 0.3))
			else:
				_box(root, Vector3(0.07, 0.07, 0.07), Vector3.ZERO, Color(0.4, 0.38, 0.33))
	for c in root.get_children():
		if c is MeshInstance3D: (c as MeshInstance3D).cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON
	return root


## the model's box in its own space, for sight lines and reach
static func bounds(root: Node3D) -> AABB:
	var box := AABB(); var first := true
	for mi in root.find_children("*", "MeshInstance3D", true, false):
		var m := mi as MeshInstance3D
		var b := m.transform * m.get_aabb()
		if first: box = b; first = false
		else: box = box.merge(b)
	return box


## where shots leave the item, in its own space
static func muzzle(d: Dictionary) -> Vector3:
	match str(d.get("id", "")):
		"pistol": return Vector3(0, 0.035, -0.18)
		"rifle": return Vector3(0, 0.04, -0.95)
		"carbine": return Vector3(0, 0.04, -0.62)
		"shotgun": return Vector3(0, 0.04, -0.9)
		"bow": return Vector3(0, 0.0, -0.1)
	return Vector3(0, 0, -0.1)


## how the view model and the body hold it: long guns, pistols, swung tools, short blades, fists, anything else
static func pose_kind(d: Dictionary) -> String:
	if d.is_empty(): return "fist"
	var k := str(d.get("kind", ""))
	if k == "weapon": return "short" if int(d.get("hands", 2)) == 1 else "long"
	if k == "melee": return "stab" if float(d.get("reach", 2.0)) < 1.8 else "melee"
	if d.get("build", false) or k == "tool": return "melee"
	return "hold"
