// What the crosshair rests on: rayCapsules, aimPoint and the melee direction, as in the web client.
#pragma once
#include <vector>
#include "Z1Motor.h"

namespace z1::player
{
	/** an upright capsule a shot or a blow can land on: a zombie or a person, from the newest snapshot */
	struct Target
	{
		int id = 0;
		double x = 0, y = 0, z = 0, h = 1.85, r = 0.42;
	};

	struct RayHit
	{
		bool hit = false;
		double t = 0;
		Target target;
	};

	struct AimResult
	{
		Vec3 p;
		double t = 0;
		bool hitBody = false;
		Target target;
	};

	RayHit RayCapsules(const Vec3& o, const Vec3& d, double maxT, const std::vector<Target>& items);
	AimResult AimPoint(const IWorld& world, const CameraOut& cam, const std::vector<Target>& bodies, double maxT = 300);
	/** where to aim a blow: the body under the crosshair if it is in reach, otherwise straight ahead */
	double MeleeYaw(const IWorld& world, const CameraOut& cam, const std::vector<Target>& bodies, double reach, const Vec3& feet, double yaw);
}
