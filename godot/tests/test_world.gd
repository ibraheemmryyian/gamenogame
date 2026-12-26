## World module checks: the hash port and the web build asset reader (on a tiny props.json in tests/fixtures/assets).

static func run(t) -> void:
	var ex: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://tests/fixtures/expect.json"))
	var R = load("res://core/rng.gd")
	for h in ex.hash32:
		t.check(R.hash32(int(h[0]), int(h[1]), int(h[2])) == int(h[3]), "hash32(%d, %d, %d)" % [int(h[0]), int(h[1]), int(h[2])])
	var A = load("res://core/web_assets.gd")
	var none = A.new("/nowhere/at/all")
	t.check(not none.ok and none.prop("box").is_empty(), "missing asset folder is reported as not ok")
	var a = A.new(ProjectSettings.globalize_path("res://tests/fixtures/assets"))
	t.check(a.ok and a.has_prop("box") and not a.has_prop("nope"), "asset manifest loads")
	var p: Dictionary = a.prop("box")
	t.check(p.lods.size() == 2 and is_equal_approx(p.lods[1].dist, 30.0), "prop has both levels of detail")
	var m: ArrayMesh = p.lods[0].mesh
	t.check(m.get_surface_count() == 2, "one surface per material group")
	var arr := m.surface_get_arrays(0)
	var v: PackedVector3Array = arr[Mesh.ARRAY_VERTEX]; var idx: PackedInt32Array = arr[Mesh.ARRAY_INDEX]
	t.check(idx.size() == 6, "first group has two triangles")
	# winding flipped for Godot: the triangle's normal from its vertices must point the way the mesh normal does (+z), seen clockwise
	var a0 := v[idx[0]]; var a1 := v[idx[1]]; var a2 := v[idx[2]]
	t.check((a1 - a0).cross(a2 - a0).z < 0.0, "triangles are wound clockwise for Godot")
	var nr: PackedVector3Array = arr[Mesh.ARRAY_NORMAL]
	t.check(nr[idx[0]].distance_to(Vector3(0, 0, 1)) < 1e-3, "normals decode from int16: %s" % str(nr[idx[0]]))
	var cols: PackedColorArray = arr[Mesh.ARRAY_COLOR]
	t.check(cols.size() > 0, "baked occlusion colours kept")
	var m1 := m.surface_get_material(1) as BaseMaterial3D
	t.check(m1 != null and m1.transparency == BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR and m1.cull_mode == BaseMaterial3D.CULL_DISABLED, "leaf material is alpha tested and two-sided")
	t.check(m1.albedo_texture != null and m1.albedo_texture.get_width() == 4, "texture loads from the asset folder")
