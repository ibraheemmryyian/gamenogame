#include "Z1Fell.h"
#include <algorithm>
#include <cmath>

namespace z1::player
{
	namespace
	{
		constexpr double FellPi = 3.14159265358979323846;
		constexpr double FellLeanFrom = 0.6, FellLeanMost = 6.0;
	}

	double TreeLean(double left)
	{
		const double gone = std::clamp((FellLeanFrom - left) / FellLeanFrom, 0.0, 1.0);
		return FellLeanMost * gone * gone;
	}

	double TreeShudder(double age, double left)
	{
		if (age < 0 || age > 1.2) return 0;
		return std::exp(-age * 4.0) * std::sin(age * 21.0) * (0.6 + (1.0 - std::clamp(left, 0.0, 1.0)) * 0.9);
	}

	double NotchHeight(double left)
	{
		return 0.05 + (1.0 - std::clamp(left, 0.0, 1.0)) * 0.22;
	}

	bool TreeCreaks(double before, double after)
	{
		for (const double mark : { 0.5, 0.22 })
			if (before > mark && after <= mark) return true;
		return false;
	}

	double TreeFallAngle(double u, double from)
	{
		if (u <= 0) return from;
		if (u < 1.0) return from + (90.0 - from) * std::pow(u, 2.4); // slow to start, then all at once
		if (u < 1.25) return 90.0 - 4.0 * std::sin((u - 1.0) / 0.25 * FellPi); // one small bounce off the ground
		return 90.0;
	}
}
