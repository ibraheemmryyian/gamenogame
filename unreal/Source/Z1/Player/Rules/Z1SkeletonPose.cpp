#include "Z1SkeletonPose.h"

#include <cctype>

namespace z1::player
{
	namespace
	{
		Vec3 SkAdd(const Vec3& a, const Vec3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
		Vec3 SkSub(const Vec3& a, const Vec3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
		Vec3 SkScale(const Vec3& a, double k) { return { a.x * k, a.y * k, a.z * k }; }
		double SkDot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
		Vec3 SkCross(const Vec3& a, const Vec3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
		double SkLength(const Vec3& a) { return std::sqrt(SkDot(a, a)); }
		Vec3 SkUnit(const Vec3& a, const Vec3& otherwise)
		{
			const double l = SkLength(a);
			return l > 1e-9 ? SkScale(a, 1 / l) : otherwise;
		}

		Quat SkNormal(const Quat& q)
		{
			const double l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
			return l > 1e-12 ? Quat{ q.x / l, q.y / l, q.z / l, q.w / l } : Quat{};
		}

		/** halfway between no turn and this one */
		Quat SkHalf(const Quat& q)
		{
			const double sign = q.w < 0 ? -1 : 1;
			return SkNormal({ q.x * sign, q.y * sign, q.z * sign, q.w * sign + 1 });
		}

		Quat SkAxisAngle(const Vec3& axis, double angle)
		{
			const double s = std::sin(angle / 2);
			return { axis.x * s, axis.y * s, axis.z * s, std::cos(angle / 2) };
		}

		std::string SkPlain(const std::string& name)
		{
			std::string out;
			for (char c : name) out += c == '_' ? ' ' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			return out;
		}

		/** turns a bone (and so everything below it) about its own joint, by a turn given in mesh space */
		void SkSwing(const SkeletonMap& map, std::vector<BoneT>& local, std::vector<BoneT>& mesh, int bone, const Quat& turn)
		{
			const int p = map.parent[bone];
			const Quat above = p >= 0 ? mesh[p].q : Quat{};
			local[bone].q = SkNormal(Mul(Conj(above), Mul(turn, mesh[bone].q)));
			mesh = ComponentSpace(map, local);
		}

		/** two bones reach for `target`, the middle joint towards `pole` */
		void SkReach(const SkeletonMap& map, std::vector<BoneT>& local, std::vector<BoneT>& mesh, int root, int mid, int tip, const Vec3& target, const Vec3& pole)
		{
			const Vec3 s = mesh[root].t;
			const double a = SkLength(SkSub(mesh[mid].t, s)), b = SkLength(SkSub(mesh[tip].t, mesh[mid].t));
			if (a < 1e-6 || b < 1e-6) return;
			Vec3 end;
			const Vec3 joint = TwoBone(s, target, a, b, pole, end);
			SkSwing(map, local, mesh, root, Between(SkSub(mesh[mid].t, s), SkSub(joint, s)));
			SkSwing(map, local, mesh, mid, Between(SkSub(mesh[tip].t, mesh[mid].t), SkSub(end, mesh[mid].t)));
		}
	}

	Quat Mul(const Quat& a, const Quat& b)
	{
		return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
			a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
			a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
			a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
	}

	Quat Conj(const Quat& q) { return { -q.x, -q.y, -q.z, q.w }; }

	Vec3 Turn(const Quat& q, const Vec3& v)
	{
		const Vec3 u{ q.x, q.y, q.z };
		const Vec3 t = SkScale(SkCross(u, v), 2);
		return SkAdd(v, SkAdd(SkScale(t, q.w), SkCross(u, t)));
	}

	Quat Between(const Vec3& from, const Vec3& to)
	{
		const Vec3 a = SkUnit(from, { 0, 0, 1 }), b = SkUnit(to, { 0, 0, 1 });
		const double d = SkDot(a, b);
		if (d < -0.999999)
		{
			const Vec3 side = SkUnit(SkCross(std::fabs(a.x) < .9 ? Vec3{ 1, 0, 0 } : Vec3{ 0, 1, 0 }, a), { 0, 0, 1 });
			return { side.x, side.y, side.z, 0 };
		}
		const Vec3 c = SkCross(a, b);
		return SkNormal({ c.x, c.y, c.z, 1 + d });
	}

	bool SkeletonMap::Valid() const
	{
		const int count = static_cast<int>(parent.size());
		for (int i = 0; i < count; i++) if (parent[i] >= i) return false;
		for (int b : bone) if (b < 0 || b >= count) return false;
		auto below = [this](Limb child, Limb above)
		{
			for (int i = parent[At(child)]; i >= 0; i = parent[i]) if (i == At(above)) return true;
			return false;
		};
		const Limb chains[][2] = { { Limb::Spine1, Limb::Pelvis }, { Limb::Spine2, Limb::Spine1 },
			{ Limb::UpperR, Limb::Spine2 }, { Limb::ForeR, Limb::UpperR }, { Limb::HandR, Limb::ForeR },
			{ Limb::UpperL, Limb::Spine2 }, { Limb::ForeL, Limb::UpperL }, { Limb::HandL, Limb::ForeL },
			{ Limb::ThighR, Limb::Pelvis }, { Limb::CalfR, Limb::ThighR }, { Limb::FootR, Limb::CalfR },
			{ Limb::ThighL, Limb::Pelvis }, { Limb::CalfL, Limb::ThighL }, { Limb::FootL, Limb::CalfL } };
		for (const auto& c : chains) if (!below(c[0], c[1])) return false;
		return true;
	}

	SkeletonMap MapBones(const std::vector<std::string>& names, const std::vector<int>& parents)
	{
		static const char* Ends[static_cast<int>(Limb::Count)] = {
			"pelvis", "spine1", "spine2", "r upperarm", "r forearm", "r hand", "l upperarm", "l forearm", "l hand",
			"r thigh", "r calf", "r foot", "l thigh", "l calf", "l foot" };
		SkeletonMap map;
		map.parent = parents;
		for (int i = 0; i < static_cast<int>(names.size()) && i < static_cast<int>(parents.size()); i++)
		{
			const std::string plain = SkPlain(names[i]);
			auto ends = [&plain](const std::string& end)
			{
				if (plain.size() < end.size() || plain.compare(plain.size() - end.size(), end.size(), end) != 0) return false;
				return plain.size() == end.size() || plain[plain.size() - end.size() - 1] == ' ';
			};
			if (map.toeR < 0 && ends("r toe0")) map.toeR = i;
			if (map.toeL < 0 && ends("l toe0")) map.toeL = i;
			for (int l = 0; l < static_cast<int>(Limb::Count); l++)
			{
				if (map.bone[l] < 0 && ends(Ends[l])) map.bone[l] = i;
			}
		}
		return map;
	}

	std::vector<BoneT> ComponentSpace(const SkeletonMap& map, const std::vector<BoneT>& local)
	{
		std::vector<BoneT> mesh(local);
		for (size_t i = 0; i < mesh.size() && i < map.parent.size(); i++)
		{
			const int p = map.parent[i];
			if (p < 0) continue;
			const BoneT& above = mesh[p];
			mesh[i].q = Mul(above.q, local[i].q);
			mesh[i].t = SkAdd(above.t, Turn(above.q, SkScale(local[i].t, above.s)));
			mesh[i].s = above.s * local[i].s;
		}
		return mesh;
	}

	SkeletonAxes AxesOf(const SkeletonMap& map, const std::vector<BoneT>& reference)
	{
		SkeletonAxes axes;
		if (!map.Valid() || reference.size() != map.parent.size()) return axes;
		const std::vector<BoneT> mesh = ComponentSpace(map, reference);
		Vec3 across = SkSub(mesh[map.At(Limb::UpperR)].t, mesh[map.At(Limb::UpperL)].t);
		across.z = 0;
		axes.right = SkUnit(across, axes.right);
		axes.forward = SkUnit(SkCross(axes.right, axes.up), axes.forward);
		// a mirrored import swaps the names over: believe the toes about which way is ahead
		if (map.toeR >= 0 && map.toeL >= 0)
		{
			const Vec3 toes = SkAdd(SkSub(mesh[map.toeR].t, mesh[map.At(Limb::FootR)].t), SkSub(mesh[map.toeL].t, mesh[map.At(Limb::FootL)].t));
			if (SkDot(toes, axes.forward) < 0) axes.forward = SkScale(axes.forward, -1);
		}
		return axes;
	}

	bool Plausible(const SkeletonMap& map, const std::vector<BoneT>& reference)
	{
		if (!map.Valid() || reference.size() != map.parent.size()) return false;
		for (const BoneT& b : reference) if (!(b.s > 1e-6) || !std::isfinite(b.s)) return false;
		const std::vector<BoneT> mesh = ComponentSpace(map, reference);
		auto At = [&mesh, &map](Limb l) { return mesh[map.At(l)].t; };
		auto Span = [&At](Limb a, Limb b) { return SkLength(SkSub(At(b), At(a))); };
		const double height = At(Limb::UpperR).z - At(Limb::FootR).z;
		if (!(height > 0) || !std::isfinite(height)) return false;
		for (const Limb foot : { Limb::FootR, Limb::FootL })
			if (!(At(foot).z < At(Limb::Pelvis).z - height * .3)) return false;          // standing, feet down
		if (!(At(Limb::UpperR).z > At(Limb::Pelvis).z + height * .15)) return false;      // shoulders up
		Vec3 across = SkSub(At(Limb::UpperR), At(Limb::UpperL));
		across.z = 0;
		if (!(SkLength(across) > height * .1)) return false;
		const Limb bones[][2] = { { Limb::UpperR, Limb::ForeR }, { Limb::ForeR, Limb::HandR }, { Limb::UpperL, Limb::ForeL },
			{ Limb::ForeL, Limb::HandL }, { Limb::ThighR, Limb::CalfR }, { Limb::CalfR, Limb::FootR },
			{ Limb::ThighL, Limb::CalfL }, { Limb::CalfL, Limb::FootL } };
		for (const auto& b : bones)
		{
			const double length = Span(b[0], b[1]);
			if (!(length > height * .08 && length < height * .6)) return false;
		}
		return true;
	}

	ArmWeights ArmsOf(const RigInput& in)
	{
		const double w = in.gesture ? Clamp(in.weight, 0, 1) : 0;
		ArmWeights arms;
		arms.right = in.carrying ? 1 : in.keepRight ? 0 : w;
		arms.left = in.gestureLeft || in.leftOnTool ? w : 0;
		if (in.reload >= 0 && (in.kind == PoseKind::Long || in.kind == PoseKind::Short)) arms.left = std::max(arms.left, ReloadReach(in.reload));
		return arms;
	}

	bool PoseSkeleton(const SkeletonMap& map, const SkeletonAxes& axes, const Rig& base, const Rig& act,
		const ArmWeights& arms, std::vector<BoneT>& posed)
	{
		if (!map.Valid() || posed.size() != map.parent.size()) return false;
		std::vector<BoneT> local = posed;
		// the rig's x right, y up, z forward, in the mesh's space
		auto M = [&axes](const Vec3& v) { return SkAdd(SkScale(axes.right, v.x), SkAdd(SkScale(axes.up, v.y), SkScale(axes.forward, v.z))); };
		std::vector<BoneT> mesh = ComponentSpace(map, local);
		auto At = [&mesh, &map](Limb l) { return mesh[map.At(l)].t; };
		auto Span = [&At](Limb a, Limb b) { return SkLength(SkSub(At(b), At(a))); };

		// hips: sink or shift them as far as the gesture does, feet staying where the clip put them
		const double legs = (Span(Limb::ThighR, Limb::CalfR) + Span(Limb::CalfR, Limb::FootR)) / (Thigh + Shin);
		Vec3 shift = SkScale(M(SkSub(act.pelvis, base.pelvis)), legs);
		// never further than a deep crouch, whatever the rig asks
		const double most = legs * (Thigh + Shin) * .5;
		if (SkLength(shift) > most) shift = SkScale(shift, most / SkLength(shift));
		const Vec3 stoodR = At(Limb::FootR), stoodL = At(Limb::FootL);
		if (SkLength(shift) > legs * 1e-4)
		{
			const Vec3 footR = At(Limb::FootR), footL = At(Limb::FootL);
			const int pelvis = map.At(Limb::Pelvis), p = map.parent[pelvis];
			const Quat above = p >= 0 ? mesh[p].q : Quat{};
			const double scale = p >= 0 ? mesh[p].s : 1;
			local[pelvis].t = SkAdd(local[pelvis].t, SkScale(Turn(Conj(above), shift), scale != 0 ? 1 / scale : 1));
			mesh = ComponentSpace(map, local);
			SkReach(map, local, mesh, map.At(Limb::ThighR), map.At(Limb::CalfR), map.At(Limb::FootR), footR, axes.forward);
			SkReach(map, local, mesh, map.At(Limb::ThighL), map.At(Limb::CalfL), map.At(Limb::FootL), footL, axes.forward);
		}

		// trunk: the bend first, then the turn of the shoulders about the bent trunk, shared between two joints
		const Vec3 up0 = M(SkSub(base.chest, base.pelvis)), up1 = SkUnit(M(SkSub(act.chest, act.pelvis)), axes.up);
		const Quat bend = Between(up0, up1);
		Vec3 a = Turn(bend, M(SkSub(base.shoulderR, base.shoulderL))), b = M(SkSub(act.shoulderR, act.shoulderL));
		a = SkSub(a, SkScale(up1, SkDot(a, up1)));
		b = SkSub(b, SkScale(up1, SkDot(b, up1)));
		const Quat twist = SkAxisAngle(up1, std::atan2(SkDot(SkCross(a, b), up1), SkDot(a, b)));
		const Quat half = SkHalf(Mul(twist, bend));
		SkSwing(map, local, mesh, map.At(Limb::Spine1), half);
		SkSwing(map, local, mesh, map.At(Limb::Spine2), half);

		// arms: from wherever the clip has them towards the rig's hands, measured from the shoulder
		auto Arm = [&](Limb upper, Limb fore, Limb hand, const Vec3& shoulder, const Vec3& elbow, const Vec3& wrist, double w)
		{
			w = Clamp(w, 0, 1);
			if (w <= 0) return;
			const double k = (Span(upper, fore) + Span(fore, hand)) / (UpperArm + ForeArm);
			const Vec3 s = At(upper);
			const Vec3 target = SkAdd(s, SkScale(M(SkSub(wrist, shoulder)), k));
			const Vec3 goal = SkAdd(At(hand), SkScale(SkSub(target, At(hand)), w));
			const Vec3 had = SkSub(At(fore), s), want = SkScale(M(SkSub(elbow, shoulder)), k);
			const Vec3 pole = SkAdd(had, SkScale(SkSub(want, had), w));
			SkReach(map, local, mesh, map.At(upper), map.At(fore), map.At(hand), goal, pole);
		};
		Arm(Limb::UpperR, Limb::ForeR, Limb::HandR, act.shoulderR, act.elbowR, act.handR, arms.right);
		Arm(Limb::UpperL, Limb::ForeL, Limb::HandL, act.shoulderL, act.elbowL, act.handL, arms.left);

		// anything that came out wrong is not shown
		for (const BoneT& bone : mesh)
			if (!std::isfinite(bone.t.x + bone.t.y + bone.t.z + bone.q.x + bone.q.y + bone.q.z + bone.q.w)) return false;
		const double drift = legs * (Thigh + Shin) * .25;
		if (SkLength(SkSub(At(Limb::FootR), stoodR)) > drift || SkLength(SkSub(At(Limb::FootL), stoodL)) > drift) return false;
		posed = local;
		return true;
	}
}
