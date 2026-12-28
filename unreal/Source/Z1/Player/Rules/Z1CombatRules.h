// What a fight looks and sounds like from outside: thrown things in flight, shots passing close, a blast's
// jolt. A port of the matching parts of client/src/main.js and client/src/render/fx.js. Drawing them is
// Weapons/Z1CombatFx's job.
#pragma once
#include "Z1PlayerWorld.h"

namespace z1::player
{
	/** a grenade, bottle or rigged clock on its way, as everyone sees it (the server decides what it does) */
	struct Flying
	{
		Vec3 p, v;
		double t = 0, life = 4;
		bool molotov = false, rest = false;
	};

	/** one frame of flight and bouncing; false once it is gone */
	bool StepFlying(const IWorld& world, Flying& thrown, double dt);

	/** does a shot from o along d, ending at hit, pass close to someone whose feet are at me? `at` is where it passes */
	bool Whizz(const Vec3& me, const Vec3& o, const Vec3& d, const Vec3& hit, Vec3& at);

	/** camera shake from an explosion this far away along the ground */
	double BoomShake(double distance);
}
