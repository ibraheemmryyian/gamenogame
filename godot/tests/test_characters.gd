## Checks for the people (player/characters): the library loads, every body builds, the clips the animation code asks
## for exist, a composed pose puts an aimed rifle forward, and the horde turns snapshots into batched instances.
extends RefCounted

const NEED := ["s_idle", "s_walk", "s_run", "s_sneak", "s_crouch_idle", "s_aim_idle", "s_aim_pistol", "s_reload", "s_melee", "s_use", "s_die",
	"z_idle", "z_walk1", "z_walk2", "z_limp", "z_jog", "z_run", "z_crawl", "z_attack1", "z_attack2", "z_stagger", "z_die1", "z_die2", "z_fall", "z_getup", "z_lunge"]


static func run(t) -> void:
	var H := Humans.shared()
	t.check(H != null and H.ok, "the people library loads")
	if H == null: return
	t.check(H.bone_names.size() == 33 and H.parent[0] == -1, "33 bones, hips at the root")
	for n in NEED: t.check(H.clips.has(n), "clip %s exists" % n)
	t.check(H.of_kind("zombie").size() >= 8 and H.of_kind("survivor").size() >= 4, "at least 8 zombie and 4 survivor looks")
	for vi in H.variants.size():
		var lods: Array = H.meshes(vi)
		t.check(lods.size() == 4 and (lods[0] as ArrayMesh).get_surface_count() == 1, "%s builds 4 levels of detail" % H.variants[vi].id)
		var a: Array = (lods[0] as ArrayMesh).surface_get_arrays(0)
		t.check((a[Mesh.ARRAY_CUSTOM0] as PackedByteArray).size() == (a[Mesh.ARRAY_VERTEX] as PackedVector3Array).size() * 4, "%s has skin indices per vertex" % H.variants[vi].id)
	# a frame decoded from the clip texture: the hips stand at about hip height
	var p := H.pose(int(H.clips.s_idle.row))
	t.check(p.hips.y > 0.8 and p.hips.y < 1.1, "idle hips at %.2f m" % p.hips.y)
	# an aimed rifle points where the body faces (+z for the skeleton)
	var b := HumanBody.new(H, H.of_kind("survivor")[0], 1)
	var item := Node3D.new(); b.hold(item, false)
	for i in 20: b.update(1.0 / 30, {"anim": PlayerMath.ANIM.AIM, "held": "rifle", "aim": true, "speed": 0.0, "yaw": 0.0}, 0.0, false)
	var barrel := b.item_mount.transform.basis * Vector3(0, 0, -1)
	t.check(barrel.normalized().z > 0.9, "an aimed rifle points forward (%s)" % barrel)
	t.check(b.item_mount.transform.origin.y > 1.1 and b.item_mount.transform.origin.y < 1.5, "at chest height (%.2f)" % b.item_mount.transform.origin.y)
	b.free()
	# the horde: a snapshot of zombies becomes live zombies with clips; a death message leaves a corpse
	var hz := ZombieHorde.new(); hz._ready()
	t.check(hz.ok, "the horde has batches")
	var s := {"time": 10.0, "full": true, "count": 3, "id": PackedInt32Array([1, 2, 3]), "pos": PackedVector3Array([Vector3(0, 0, 5), Vector3(2, 0, 5), Vector3(4, 0, 5)]),
		"yaw": PackedFloat32Array([0, 0, 0]), "speed": PackedFloat32Array([0.7, 3.8, 0.0]), "state": PackedByteArray([1, 3, 4]), "type": PackedByteArray([0, 1, 0]), "flags": PackedByteArray([0, 0, 0])}
	hz.apply(s)
	t.check(hz.live.size() == 3, "three zombies tracked")
	for o in hz.live.values(): o.vsp = o.sp; hz._choose(o)
	t.check(hz.live[1].cn.begins_with("z_walk") or hz.live[1].cn == "z_limp", "a slow walker shambles (%s)" % hz.live[1].cn)
	t.check(hz.live[2].cn == "z_jog" or hz.live[2].cn == "z_run", "a runner runs (%s)" % hz.live[2].cn)
	t.check(hz.live[3].cn.begins_with("z_attack"), "an attacker attacks (%s)" % hz.live[3].cn)
	hz.dead({"id": 2, "x": 2.0, "y": 0.0, "z": 5.0})
	t.check(hz.corpses.has(2) and not hz.live.has(2) and hz.corpses[2].cn.begins_with("z_die"), "a killed zombie falls and stays")
	var buf := ZombieHorde._put(PackedFloat32Array(), 0, Vector3(1, 2, 3), 0.0, 1.0, {"bl": 0.0, "seed": 0.5, "r0": 7.0, "r1": 8.0, "rt": 0.25, "rp": 7.0})
	t.check(buf.size() >= 20 and buf[3] == 1.0 and buf[7] == 2.0 and buf[11] == 3.0 and buf[16] == 7.0 and buf[18] == 0.25, "instance data: transform, then colour, then the clip rows")
	# a lunge flag starts the lunge once and tells audio
	var heard := [0]
	hz.lunged.connect(func(_id, _at): heard[0] += 1)
	hz.live[1].fl = ZombieHorde.LUNGE; hz._choose(hz.live[1]); hz._choose(hz.live[1])
	t.check(hz.live[1].cn == "z_lunge" and heard[0] == 1, "a lunge plays z_lunge and snarls once (%s, %d)" % [hz.live[1].cn, heard[0]])
	# SWARM frames decode to cell centres and flows
	var sw := PackedByteArray(); sw.resize(12 + 6)
	sw[0] = 3; sw[1] = 8; sw.encode_u16(2, 1); sw.encode_double(4, 5.0); sw[12] = 100; sw[13] = 120; sw[14] = 40; sw[15] = 10; sw.encode_s8(16, 16); sw.encode_s8(17, -8)
	var f := ZombieHorde.decode_swarm(sw)
	t.check(f.cells.size() == 1 and is_equal_approx(f.cells[0][0], 100.5 * 8.0 - 768.0) and f.cells[0][2] == 40 and is_equal_approx(f.cells[0][4], 1.0) and is_equal_approx(f.cells[0][5], -0.5), "a SWARM cell decodes to its centre, bodies and flow")
	hz.free()
