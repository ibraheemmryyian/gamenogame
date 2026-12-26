#include "Z1Aim.h"

namespace z1::player
{
	RayHit RayCapsules(const Vec3& o, const Vec3& d, double maxT, const std::vector<Target>& items)
	{
		RayHit best;
		for (const Target& it : items)
		{
			const double ox = it.x - o.x, oz = it.z - o.z, hd = d.x * d.x + d.z * d.z;
			if (hd < 1e-6) continue;
			const double t = (ox * d.x + oz * d.z) / hd;
			if (t < 0 || t > maxT || (best.hit && t > best.t)) continue;
			const double mx = o.x + d.x * t - it.x, mz = o.z + d.z * t - it.z, y = o.y + d.y * t;
			if (mx * mx + mz * mz < it.r * it.r && y > it.y - .1 && y < it.y + it.h) { best.hit = true; best.t = t; best.target = it; }
		}
		return best;
	}

	AimResult AimPoint(const IWorld& world, const CameraOut& cam, const std::vector<Target>& bodies, double maxT)
	{
		const Vec3 o = cam.pos, d = cam.dir;
		const double skip = std::sqrt((o.x - cam.eye.x) * (o.x - cam.eye.x) + (o.y - cam.eye.y) * (o.y - cam.eye.y) + (o.z - cam.eye.z) * (o.z - cam.eye.z));
		const Vec3 s = { o.x + d.x * skip, o.y + d.y * skip, o.z + d.z * skip }; // start level with the player, never behind
		double t = world.Raycast(s, { s.x + d.x * maxT, s.y + d.y * maxT, s.z + d.z * maxT }) * maxT;
		const RayHit hit = RayCapsules(s, d, t, bodies);
		if (hit.hit) t = hit.t;
		t = std::max(t, 1.0);
		AimResult r;
		r.p = { s.x + d.x * t, s.y + d.y * t, s.z + d.z * t };
		r.t = t; r.hitBody = hit.hit; r.target = hit.target;
		return r;
	}

	double MeleeYaw(const IWorld& world, const CameraOut& cam, const std::vector<Target>& bodies, double reach, const Vec3& feet, double yaw)
	{
		const AimResult a = AimPoint(world, cam, bodies, reach + 1.6);
		if (a.hitBody)
		{
			const double x = a.target.x - feet.x, z = a.target.z - feet.z, d = std::hypot(x, z);
			if (d < reach + .6 && d > .2) return std::atan2(x, z);
		}
		return yaw;
	}
}
