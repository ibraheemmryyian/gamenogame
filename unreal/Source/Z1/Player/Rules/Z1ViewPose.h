// First person: where the grip and the free fist sit, a port of the pose maths in client/src/render/viewmodel.js.
// All motion is procedural: bob with the footsteps, sway behind the mouse, recoil, reload, swings, throws,
// eating, raising a new item, lowering it at a wall, a jolt on a hit.
// Camera space in metres as on the web: x right, y up, z towards the viewer. Rotations: x up, y left, z roll (YXZ order).
#pragma once
#include <string>
#include "Z1PlayerItems.h"
#include "Z1PlayerMath.h"

namespace z1::player
{
	enum class PoseKind { Long, Short, Melee, Stab, Fist, Hold };
	PoseKind PoseKindOf(const ItemDef* d);

	struct ViewState
	{
		std::string item;
		double t = 0, yaw = 0, pitch = 0, aim = 0, run = 0, bob = 0, bobPh = 0;
		double shotAt = -9, swingAt = -9, swingDur = .5;
		double reload = -1, use = 0, block = 0;
		double guard = 0; // 1 with a hand weapon or fists raised to parry
	};

	struct ViewPose
	{
		Vec3 p, r;    // the right hand's grip
		Vec3 fistL;   // the left fist when empty handed
		PoseKind kind = PoseKind::Fist;
	};

	class ViewModelRules
	{
	public:
		/** how long the item reaches forward and up, from its mesh (placeholders report their own) */
		double tip = .3, top = .05;
		ViewPose Update(double dt, const ViewState& s);
		/** a confirmed hit: the hands feel it */
		void Hit(double k = 1) { joltV += 5 * k; }
		/** the camera left the head: forget the last look so the hands do not jump when it comes back */
		void Hide() { hasLast = false; }

	private:
		std::string itemId = "~";
		PoseKind kind = PoseKind::Fist;
		const ItemDef* def = nullptr;
		double swayX = 0, swayY = 0, lastYaw = 0, lastPitch = 0, kick = 0, kickV = 0, jolt = 0, joltV = 0;
		double equipT = 1, blockS = 0, runS = 0, aimS = 0, guardS = 0, lastShot = -9;
		bool hasLast = false;
	};
}
