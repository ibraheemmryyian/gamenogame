#include "Z1CombatRules.h"

namespace z1::player
{
	bool StepFlying(const IWorld& world, Flying& q, double dt)
	{
		q.t += dt;
		Vec3& p = q.p;
		if (!q.rest)
		{
			q.v.y -= 9.8 * dt;
			const double nx = p.x + q.v.x * dt, ny = p.y + q.v.y * dt, nz = p.z + q.v.z * dt;
			if (world.Raycast(p, { nx, p.y, nz }) < 1) { q.v.x *= -.35; q.v.z *= -.35; }
			else { p.x = nx; p.z = nz; }
			p.y = ny;
			const double floor = world.NodeY(world.NodeAt(p.x, p.z, p.y + .4), p.x, p.z) + .05;
			if (p.y < floor)
			{
				p.y = floor;
				if (q.molotov) q.t = 1e9;
				q.v.y *= -.32; q.v.x *= .55; q.v.z *= .55;
				if (std::sqrt(q.v.x * q.v.x + q.v.y * q.v.y + q.v.z * q.v.z) < .7) q.rest = true;
			}
		}
		return !(q.t > q.life);
	}

	bool Whizz(const Vec3& me, const Vec3& o, const Vec3& d, const Vec3& hit, Vec3& at)
	{
		const double t = (me.x - o.x) * d.x + (me.y + 1.5 - o.y) * d.y + (me.z - o.z) * d.z;
		const double dx = hit.x - o.x, dy = hit.y - o.y, dz = hit.z - o.z;
		const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
		if (t < 4 || t > len) return false;
		at = { o.x + d.x * t, o.y + d.y * t, o.z + d.z * t };
		const double ax = at.x - me.x, ay = at.y - me.y - 1.5, az = at.z - me.z;
		return std::sqrt(ax * ax + ay * ay + az * az) < 2.4;
	}

	double BoomShake(double distance) { return Clamp(3 - distance / 14, 0, 3); }
}
