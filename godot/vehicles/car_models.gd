## Stand-in car bodies built from the web game's car shapes (tools/models/cars.mjs SPECS, copied into
## vehicles/data/cars.json): the side profile of the body, a glass cabin, four tyres and a roof.
## Proper models come with the art milestone (glTF from the asset pipeline); the sizes and wheel
## positions already match, so carPose and collisions stay right when the art changes.
extends RefCounted

## [width, height, length]: what carPose and the collision box use
static func size_of(spec: Dictionary) -> Array:
	return [spec.W * 2.0, spec.cab.top, spec.L]


## {paint: ArrayMesh surface 0 painted (takes the instance colour), then glass, tyres, trim}
static func build(spec: Dictionary) -> ArrayMesh:
	var mesh := ArrayMesh.new()
	_body(mesh, spec)
	_cabin(mesh, spec)
	_tyres(mesh, spec)
	_trim(mesh, spec)
	return mesh


static func materials() -> Dictionary:
	var paint := StandardMaterial3D.new()
	paint.vertex_color_use_as_albedo = true; paint.roughness = 0.62; paint.metallic = 0.35
	var glass := StandardMaterial3D.new()
	glass.albedo_color = Color(0.07, 0.09, 0.1); glass.roughness = 0.12; glass.metallic = 0.6
	var tyre := StandardMaterial3D.new()
	tyre.albedo_color = Color(0.045, 0.045, 0.045); tyre.roughness = 0.95
	var trim := StandardMaterial3D.new()
	trim.albedo_color = Color(0.11, 0.105, 0.1); trim.roughness = 0.8
	for m in [paint, glass, tyre, trim]: m.cull_mode = BaseMaterial3D.CULL_DISABLED # stand-in geometry, both faces drawn
	return {"paint": paint, "glass": glass, "tyre": tyre, "trim": trim}


static func _body(mesh: ArrayMesh, s: Dictionary) -> void:
	var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES); st.set_color(Color.WHITE)
	var deck: Array = s.deck; var w: float = s.W * 0.98; var sill: float = s.sill
	# side profile: the deck line from rear to front, closed along the sill
	var prof := PackedVector2Array()
	for p in deck: prof.append(Vector2(p[0], p[1]))
	prof.append(Vector2(deck[deck.size() - 1][0] - 0.06, sill)); prof.append(Vector2(deck[0][0] + 0.06, sill))
	var tri := Geometry2D.triangulate_polygon(prof)
	for side in [-1.0, 1.0]:
		var n := Vector3(side, 0, 0)
		for i in range(0, tri.size(), 3):
			var idx := [tri[i], tri[i + 1], tri[i + 2]] if side > 0 else [tri[i], tri[i + 2], tri[i + 1]]
			for j in idx:
				st.set_normal(n); st.add_vertex(Vector3(side * w, prof[j].y, prof[j].x))
	# the skin over the top, front and back, and the floor: a strip around the profile
	for i in prof.size():
		var a := prof[i]; var b := prof[(i + 1) % prof.size()]
		var t := (b - a).normalized(); var n := Vector3(0, -t.x, t.y).normalized()
		# outward is to the left of the direction of travel (the profile runs rear -> front over the top)
		var q := [Vector3(-w, a.y, a.x), Vector3(w, a.y, a.x), Vector3(w, b.y, b.x), Vector3(-w, b.y, b.x)]
		for j in [0, 2, 1, 0, 3, 2]:
			st.set_normal(-n); st.add_vertex(q[j])
	st.commit(mesh)


static func _cabin(mesh: ArrayMesh, s: Dictionary) -> void:
	var c: Dictionary = s.cab; var bw: float = s.W * 0.93; var tw: float = s.W - c.inset
	var y0 := _deck_at(s, (c.b[0] + c.b[1]) / 2.0) - 0.02; var y1: float = c.top - 0.04
	var b := [Vector3(-bw, y0, c.b[1]), Vector3(bw, y0, c.b[1]), Vector3(bw, y0, c.b[0]), Vector3(-bw, y0, c.b[0])]
	var t := [Vector3(-tw, y1, c.r[1]), Vector3(tw, y1, c.r[1]), Vector3(tw, y1, c.r[0]), Vector3(-tw, y1, c.r[0])]
	var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for i in 4: # glass all round
		var j := (i + 1) % 4; _quad(st, b[i], b[j], t[j], t[i])
	st.generate_normals(); st.commit(mesh)
	var roof := SurfaceTool.new(); roof.begin(Mesh.PRIMITIVE_TRIANGLES); roof.set_color(Color.WHITE)
	var lift := Vector3(0, 0.05, 0)
	_quad(roof, t[0] + lift, t[1] + lift, t[2] + lift, t[3] + lift, true)
	for i in 4: _quad(roof, t[i], t[(i + 1) % 4], t[(i + 1) % 4] + lift, t[i] + lift)
	roof.generate_normals()
	# the roof is painted: append it to the paint surface by committing into a separate mesh and merging
	_append_to_surface(mesh, 0, roof.commit_to_arrays())


static func _tyres(mesh: ArrayMesh, s: Dictionary) -> void:
	var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES)
	var r: float = s.R; var w: float = s.W * 0.86; var seg := 14; var tw := 0.22
	for az in s.axle:
		for side in [-1.0, 1.0]:
			var cx: float = side * w
			for i in seg:
				var a0 := TAU * i / seg; var a1 := TAU * (i + 1) / seg
				var p0 := Vector3(0, r * cos(a0), r * sin(a0)); var p1 := Vector3(0, r * cos(a1), r * sin(a1))
				var o := Vector3(cx, r, az)
				var i0 := o + p0 + Vector3(-tw / 2, 0, 0); var i1 := o + p1 + Vector3(-tw / 2, 0, 0)
				var e0 := o + p0 + Vector3(tw / 2, 0, 0); var e1 := o + p1 + Vector3(tw / 2, 0, 0)
				_quad(st, i0, i1, e1, e0)
				var hub_out := o + Vector3(side * tw / 2, 0, 0)
				if side > 0: st.add_vertex(hub_out); st.add_vertex(e0); st.add_vertex(e1)
				else: st.add_vertex(hub_out); st.add_vertex(i1); st.add_vertex(i0)
	st.generate_normals(); st.commit(mesh)


static func _trim(mesh: ArrayMesh, s: Dictionary) -> void:
	# bumpers and the dark band along the sill
	var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES)
	var w: float = s.W; var L2: float = s.L / 2.0; var sill: float = s.sill
	_box(st, Vector3(0, sill + 0.14, L2 - 0.05), Vector3(w * 0.98, 0.1, 0.09))
	_box(st, Vector3(0, sill + 0.14, -L2 + 0.05), Vector3(w * 0.98, 0.1, 0.09))
	for side in [-1.0, 1.0]: _box(st, Vector3(side * w * 0.985, sill + 0.03, 0), Vector3(0.02, 0.05, L2 * 0.62))
	st.generate_normals(); st.commit(mesh)


static func _deck_at(s: Dictionary, z: float) -> float:
	var deck: Array = s.deck
	for i in range(1, deck.size()):
		if z <= deck[i][0]:
			var t: float = (z - deck[i - 1][0]) / (deck[i][0] - deck[i - 1][0]); return lerpf(deck[i - 1][1], deck[i][1], t)
	return deck[deck.size() - 1][1]


static func _quad(st: SurfaceTool, a: Vector3, b: Vector3, c: Vector3, d: Vector3, up := false) -> void:
	if up: # counter-clockwise seen from above
		for v in [a, c, b, a, d, c]: st.add_vertex(v)
	else:
		for v in [a, b, c, a, c, d]: st.add_vertex(v)


static func _box(st: SurfaceTool, c: Vector3, h: Vector3) -> void:
	var p := []
	for i in 8: p.append(c + Vector3(h.x if i & 1 else -h.x, h.y if i & 2 else -h.y, h.z if i & 4 else -h.z))
	for f in [[0, 1, 3, 2], [4, 6, 7, 5], [0, 4, 5, 1], [2, 3, 7, 6], [0, 2, 6, 4], [1, 5, 7, 3]]:
		for j in [0, 1, 2, 0, 2, 3]: st.add_vertex(p[f[j]])


## add triangles to an existing surface of the mesh (used to paint the roof with the body)
static func _append_to_surface(mesh: ArrayMesh, surface: int, extra: Array) -> void:
	var base := mesh.surface_get_arrays(surface)
	var out := []; out.resize(Mesh.ARRAY_MAX)
	for k in [Mesh.ARRAY_VERTEX, Mesh.ARRAY_NORMAL, Mesh.ARRAY_COLOR]:
		var a = base[k]; var b = extra[k]
		if a == null or b == null: continue
		var m = a.duplicate(); m.append_array(b); out[k] = m
	var surfaces := []
	for i in mesh.get_surface_count():
		surfaces.append(out if i == surface else mesh.surface_get_arrays(i))
	mesh.clear_surfaces()
	for arr in surfaces: mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
