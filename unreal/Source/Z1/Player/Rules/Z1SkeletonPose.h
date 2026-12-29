// Lays a gesture over the walking, standing or crouching clip of a real character: the difference between the
// jointed rig (Z1Rig.h) with and without the gesture turns the trunk and sinks the hips, and the arms reach for
// where the rig's hands are, scaled to this body's own arm length. Works on the bones by name
// (docs/unreal/ART-SKELETON.md). Plain C++ so the arithmetic is checked without Unreal (Tests/skeleton_test.cpp).
#pragma once
#include "Z1Rig.h"

namespace z1::player
{
	struct Quat
	{
		double x = 0, y = 0, z = 0, w = 1;
	};
	/** a * b turns by b first, then by a */
	Quat Mul(const Quat& a, const Quat& b);
	Quat Conj(const Quat& q);
	Vec3 Turn(const Quat& q, const Vec3& v);
	/** the shortest turn that lays `from` along `to` */
	Quat Between(const Vec3& from, const Vec3& to);

	/** one bone, relative to its parent (or, after ComponentSpace, to the mesh) */
	struct BoneT
	{
		Quat q;
		Vec3 t;
		double s = 1;
	};

	enum class Limb
	{
		Pelvis, Spine1, Spine2, UpperR, ForeR, HandR, UpperL, ForeL, HandL,
		ThighR, CalfR, FootR, ThighL, CalfL, FootL, Count
	};

	struct SkeletonMap
	{
		std::vector<int> parent;                      // by bone, a parent always before its children
		int bone[static_cast<int>(Limb::Count)];
		int toeR = -1, toeL = -1;                     // not needed; they say which way the feet point
		SkeletonMap() { for (int& b : bone) b = -1; }
		int At(Limb l) const { return bone[static_cast<int>(l)]; }
		/** every limb found, every parent before its child, and each limb hanging from the one above it */
		bool Valid() const;
	};

	/** finds the limbs by the end of their names ("Bip01 R Hand", "Bip01_R_Hand", any prefix, any case) */
	SkeletonMap MapBones(const std::vector<std::string>& names, const std::vector<int>& parents);

	/** which way the body's right, up and forward lie in the mesh's own space (Unreal: z up, left-handed) */
	struct SkeletonAxes
	{
		Vec3 right{ -1, 0, 0 }, up{ 0, 0, 1 }, forward{ 0, 1, 0 };
	};
	SkeletonAxes AxesOf(const SkeletonMap& map, const std::vector<BoneT>& reference);

	std::vector<BoneT> ComponentSpace(const SkeletonMap& map, const std::vector<BoneT>& local);
	/** whether the rest pose is a person standing upright with arms and legs of real length, evenly scaled.
	    A body that is not is left to its clips */
	bool Plausible(const SkeletonMap& map, const std::vector<BoneT>& reference);

	/** how much of the arms is taken over, 0..1 each */
	struct ArmWeights
	{
		double right = 0, left = 0;
	};

	/** which arms this moment takes from the clip */
	ArmWeights ArmsOf(const RigInput& in);

	/** `base` is the rig without the gesture and `act` with it; `local` is this frame's clip, changed in place.
	    False, with `local` untouched, if the result would be broken: then show the clip */
	bool PoseSkeleton(const SkeletonMap& map, const SkeletonAxes& axes, const Rig& base, const Rig& act,
		const ArmWeights& arms, std::vector<BoneT>& local);
}
