// A stand-in for the imported skeleton (docs/unreal/ART-SKELETON.md), posed by every gesture: bones keep their
// lengths, the hands arrive where the rig's hands are, the feet stay on the ground.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "Player/Rules/Z1SkeletonPose.h"

using namespace z1::player;

static int passed = 0, failed = 0;
#define CHECK(cond, what) do { if (cond) passed++; else { failed++; if (failed < 30) std::printf("FAILED line %d: %s\n", __LINE__, std::string(what).c_str()); } } while (0)

static double Dist(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

struct Body
{
	std::vector<std::string> names;
	std::vector<int> parents;
	std::vector<BoneT> local;
};

// built from mesh-space joint places (cm): the mesh faces +y, so its right is -x. Every joint gets an odd
// rotation of its own, as an imported rig has
static Body MakeBody(double size, double rootScale, bool underscores)
{
	struct J { const char* name; int parent; Vec3 at; };
	const J joints[] = {
		{ "Armature", -1, { 0, 0, 0 } },
		{ "Bip01 Pelvis", 0, { 0, 0, 95 } },          // 1
		{ "Bip01 Spine", 1, { 0, 0, 105 } },          // 2
		{ "Bip01 Spine1", 2, { 0, -1, 118 } },        // 3
		{ "Bip01 Spine2", 3, { 0, -1, 130 } },        // 4
		{ "Bip01 Neck", 4, { 0, 0, 148 } },           // 5
		{ "Bip01 Head", 5, { 0, 1, 160 } },           // 6
		{ "Bip01 L Clavicle", 4, { 4, 0, 143 } },     // 7
		{ "Bip01 L UpperArm", 7, { 19, 0, 143 } },    // 8
		{ "Bip01 L Forearm", 8, { 33, -2, 117 } },    // 9
		{ "Bip01 L Hand", 9, { 45, 0, 93 } },         // 10
		{ "Bip01 L Finger0", 10, { 47, 2, 88 } },
		{ "Bip01 R Clavicle", 4, { -4, 0, 143 } },    // 12
		{ "Bip01 R UpperArm", 12, { -19, 0, 143 } },  // 13
		{ "Bip01 R Forearm", 13, { -33, -2, 117 } },  // 14
		{ "Bip01 R Hand", 14, { -45, 0, 93 } },       // 15
		{ "Bip01 R Finger0", 15, { -47, 2, 88 } },
		{ "Bip01 L Thigh", 2, { 10, 0, 93 } },        // 17
		{ "Bip01 L Calf", 17, { 11, 2, 51 } },        // 18
		{ "Bip01 L Foot", 18, { 12, -2, 9 } },        // 19
		{ "Bip01 R Thigh", 2, { -10, 0, 93 } },       // 20
		{ "Bip01 R Calf", 20, { -11, 2, 51 } },       // 21
		{ "Bip01 R Foot", 21, { -12, -2, 9 } },       // 22
	};
	Body body;
	std::vector<BoneT> mesh;
	int i = 0;
	for (const J& j : joints)
	{
		std::string name = j.name;
		if (underscores) for (char& c : name) if (c == ' ') c = '_';
		body.names.push_back(name);
		body.parents.push_back(j.parent);
		BoneT m;
		const double half = .37 * i++;
		const double axis = std::sqrt(1.0 / 3);
		m.q = { axis * std::sin(half), axis * std::sin(half), axis * std::sin(half), std::cos(half) };
		if (j.parent < 0) m.q = {};
		m.t = { j.at.x * size, j.at.y * size, j.at.z * size };
		m.s = rootScale;
		mesh.push_back(m);
		BoneT l = m;
		if (j.parent >= 0)
		{
			const BoneT& p = mesh[j.parent];
			l.q = Mul(Conj(p.q), m.q);
			l.t = Turn(Conj(p.q), { m.t.x - p.t.x, m.t.y - p.t.y, m.t.z - p.t.z });
			l.t = { l.t.x / p.s, l.t.y / p.s, l.t.z / p.s };
			l.s = m.s / p.s;
		}
		body.local.push_back(l);
	}
	return body;
}

int main()
{
	{
		const Quat q = Between({ 1, 0, 0 }, { 0, 0, 3 });
		CHECK(Dist(Turn(q, { 2, 0, 0 }), { 0, 0, 2 }) < 1e-9, "shortest turn");
		CHECK(Dist(Turn(Between({ 0, 0, 1 }, { 0, 0, -1 }), { 0, 0, 1 }), { 0, 0, -1 }) < 1e-9, "turning right round");
		CHECK(Dist(Turn(Between({ 1, 0, 0 }, { -1, 0, 0 }), { 1, 0, 0 }), { -1, 0, 0 }) < 1e-9, "turning right round along x");
	}

	const struct { double size, root; bool underscores; } kinds[] = { { 1.0, 1.0, false }, { .9, 1.0, true }, { 1.1, 100.0, true } };
	for (const auto& kind : kinds)
	{
		const Body body = MakeBody(kind.size, kind.root, kind.underscores);
		const SkeletonMap map = MapBones(body.names, body.parents);
		CHECK(map.Valid(), "every limb found");
		if (!map.Valid()) continue;
		CHECK(map.At(Limb::HandR) == 15 && map.At(Limb::HandL) == 10 && map.At(Limb::Spine1) == 3 && map.At(Limb::Pelvis) == 1, "the right bones");
		const SkeletonAxes axes = AxesOf(map, body.local);
		CHECK(Plausible(map, body.local), "a standing person");
		CHECK(Dist(axes.right, { -1, 0, 0 }) < .02 && Dist(axes.forward, { 0, 1, 0 }) < .02, "which way it faces");
		const std::vector<BoneT> still = ComponentSpace(map, body.local);

		// no gesture, no change
		{
			RigInput in;
			const Rig rig = BuildRig(in);
			std::vector<BoneT> local = body.local;
			PoseSkeleton(map, axes, rig, rig, { 0, 0 }, local);
			const std::vector<BoneT> mesh = ComponentSpace(map, local);
			for (size_t i = 0; i < mesh.size(); i++) CHECK(Dist(mesh[i].t, still[i].t) < .01, "stands as the clip has it");
		}

		for (int k = 1; k < static_cast<int>(GestureKind::Count); k++)
		{
			const GestureKind gk = static_cast<GestureKind>(k);
			const GestureDef& def = GestureOf(gk);
			const std::string name = "gesture " + std::to_string(k);
			GesturePlayer player;
			player.Start(gk);
			std::vector<GestureEvent> events;
			for (int frame = 0; frame < 90; frame++)
			{
				player.Update(1.0 / 60, events);
				if (!player.Active()) break;
				const GesturePose pose = player.Pose();
				RigInput in;
				const Rig base = BuildRig(in);
				in.gesture = &pose; in.weight = player.Weight(); in.gestureLeft = def.useLeft; in.leftOnTool = def.leftOnTool;
				const Rig act = BuildRig(in);
				const ArmWeights arms{ player.Weight(), (def.useLeft || def.leftOnTool) ? player.Weight() : 0.0 };
				std::vector<BoneT> local = body.local;
				PoseSkeleton(map, axes, base, act, arms, local);
				const std::vector<BoneT> mesh = ComponentSpace(map, local);
				for (size_t i = 0; i < mesh.size(); i++)
				{
					CHECK(std::isfinite(mesh[i].t.x + mesh[i].t.y + mesh[i].t.z + mesh[i].q.w), name + " finite");
					const int p = body.parents[i];
					if (p >= 0 && i != 1) CHECK(std::fabs(Dist(mesh[i].t, mesh[p].t) - Dist(still[i].t, still[p].t)) < .01 * kind.size, name + " bones keep their lengths");
				}
				for (const Limb foot : { Limb::FootR, Limb::FootL })
					CHECK(Dist(mesh[map.At(foot)].t, still[map.At(foot)].t) < 2.0 * kind.size, name + " feet stay put");
				// at full weight the right hand is where the rig's is, measured from the shoulder and scaled
				if (player.Weight() > .999)
				{
					const Vec3 s = mesh[map.At(Limb::UpperR)].t, h = mesh[map.At(Limb::HandR)].t;
					const double arm = Dist(still[map.At(Limb::UpperR)].t, still[map.At(Limb::ForeR)].t) + Dist(still[map.At(Limb::ForeR)].t, still[map.At(Limb::HandR)].t);
					const double reach = arm / (UpperArm + ForeArm);
					const Vec3 d{ (act.handR.x - act.shoulderR.x) * reach, (act.handR.y - act.shoulderR.y) * reach, (act.handR.z - act.shoulderR.z) * reach };
					const Vec3 want{ s.x - d.x, s.y + d.z, s.z + d.y };
					// the rig's arm is at most fully stretched, and so is this one
					CHECK(Dist(h, want) < 3.0 * kind.size, name + " hand arrives (" + std::to_string(Dist(h, want)) + " cm short)");
				}
			}
		}
	}

	// bodies that are not what was expected are refused, so that only their clips play
	{
		const Body body = MakeBody(1, 1, false);
		const SkeletonMap good = MapBones(body.names, body.parents);
		{
			std::vector<std::string> names = body.names;
			names[15] = "Bip01 R Paw";
			const SkeletonMap map = MapBones(names, body.parents);
			CHECK(!map.Valid() && !Plausible(map, body.local), "a hand missing");
			Rig rig = BuildRig(RigInput{});
			std::vector<BoneT> local = body.local;
			CHECK(!PoseSkeleton(map, SkeletonAxes{}, rig, rig, { 1, 1 }, local), "not posed without it");
		}
		{
			std::vector<int> parents = body.parents;
			parents[15] = 4; // the hand hangs from the chest, not the forearm
			CHECK(!MapBones(body.names, parents).Valid(), "a hand that does not hang from its arm");
		}
		{
			std::vector<BoneT> lying = body.local; // everything in one spot
			for (BoneT& b : lying) b.t = { 0, 0, 0 };
			CHECK(!Plausible(good, lying), "no lengths");
			std::vector<BoneT> squashed = body.local;
			squashed[14].s = -1;
			CHECK(!Plausible(good, squashed), "a mirrored bone");
		}
		{
			std::vector<BoneT> broken = body.local;
			broken[14].t.x = std::nan("");
			RigInput in;
			const Rig base = BuildRig(in);
			std::vector<BoneT> local = broken;
			CHECK(!PoseSkeleton(good, AxesOf(good, body.local), base, base, { 1, 1 }, local), "nonsense is not shown");
		}
		{
			// toes say which way is ahead, even if left and right were named the wrong way round
			std::vector<std::string> names = body.names;
			std::vector<int> parents = body.parents;
			std::vector<BoneT> local = body.local;
			const std::vector<BoneT> mesh = ComponentSpace(good, body.local);
			for (const int foot : { 19, 22 })
			{
				names.push_back(foot == 19 ? "Bip01 L Toe0" : "Bip01 R Toe0");
				parents.push_back(foot);
				BoneT toe;
				toe.t = Turn(Conj(mesh[foot].q), { 0, 12, 0 });
				local.push_back(toe);
			}
			for (std::string& n : names)
			{
				const size_t l = n.find(" L "), r = n.find(" R ");
				if (l != std::string::npos) n.replace(l, 3, " R ");
				else if (r != std::string::npos) n.replace(r, 3, " L ");
			}
			const SkeletonMap swapped = MapBones(names, parents);
			CHECK(swapped.Valid() && swapped.toeR >= 0 && swapped.toeL >= 0, "toes found");
			const SkeletonAxes axes = AxesOf(swapped, local);
			CHECK(Dist(axes.forward, { 0, 1, 0 }) < .05, "ahead is where the toes point");
		}
	}

	std::printf("skeleton: %d passed, %d failed\n", passed, failed);
	return failed ? 1 : 0;
}
