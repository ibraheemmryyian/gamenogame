// The game's own conventions, kept exactly as in client/src/player.js so positions and angles mean the same
// on every client and on the server: metres, +y up, yaw 0 faces +z and grows towards +x, pitch up is positive.
// No Unreal types here: this folder also compiles and runs outside the engine (see Tests/).
#pragma once
#include <algorithm>
#include <cmath>

namespace z1::player
{
	constexpr double Pi = 3.14159265358979323846;

	struct Vec3
	{
		double x = 0, y = 0, z = 0;
	};
	struct Vec2
	{
		double x = 0, z = 0;
	};

	inline double Clamp(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
	inline double Lerp(double a, double b, double t) { return a + (b - a) * t; }
	/** how much of the way to go this frame when closing at `rate` per second */
	inline double Ease(double rate, double dt) { return 1.0 - std::exp(-dt * rate); }
	inline Vec2 Forward(double yaw) { return { std::sin(yaw), std::cos(yaw) }; }
	inline Vec2 RightOf(double yaw) { return { -std::cos(yaw), std::sin(yaw) }; }
	inline Vec3 LookDir(double yaw, double pitch) { return { std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch) }; }
	inline double WrapAngle(double a) { return std::atan2(std::sin(a), std::cos(a)); }
	inline Vec3 DirTo(const Vec3& a, const Vec3& b)
	{
		const double x = b.x - a.x, y = b.y - a.y, z = b.z - a.z;
		double l = std::sqrt(x * x + y * y + z * z);
		if (l == 0) l = 1;
		return { x / l, y / l, z / l };
	}
}
