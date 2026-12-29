#include "Z1Landmark.h"
#include <cmath>

namespace z1::places
{
namespace
{
	struct Entry { const char* Kind; Light Mark; };

	const Entry Marks[] = {
		{"camp",       {{1.00, 0.45, 0.12}, 160.0, 3.0,  Motion::Fire}},
		{"raiders",    {{1.00, 0.16, 0.08}, 220.0, 5.0,  Motion::Fire}},
		{"settlement", {{1.00, 0.70, 0.35}, 300.0, 8.0,  Motion::Steady}},
		{"village",    {{1.00, 0.76, 0.45}, 220.0, 7.0,  Motion::Steady}},
		{"farm",       {{1.00, 0.80, 0.52}, 140.0, 6.0,  Motion::Steady}},
		{"orchard",    {{0.85, 1.00, 0.55}, 120.0, 6.0,  Motion::Steady}},
		{"lumber",     {{1.00, 0.58, 0.20}, 180.0, 8.0,  Motion::Steady}},
		{"works",      {{1.00, 0.50, 0.10}, 420.0, 12.0, Motion::Steady}},
		{"quarry",     {{1.00, 0.86, 0.30}, 260.0, 10.0, Motion::Steady}},
		{"gas",        {{0.70, 0.92, 1.00}, 320.0, 5.0,  Motion::Steady}},
		{"station",    {{0.90, 0.95, 1.00}, 260.0, 7.0,  Motion::Steady}},
		{"hospital",   {{0.55, 1.00, 0.72}, 360.0, 11.0, Motion::Steady}},
		{"military",   {{0.82, 0.88, 1.00}, 520.0, 12.0, Motion::Steady}},
		{"airfield",   {{1.00, 0.10, 0.08}, 500.0, 14.0, Motion::Beacon}},
		{"motel",      {{1.00, 0.28, 0.62}, 240.0, 6.0,  Motion::Steady}},
		{"landing",    {{0.35, 0.62, 1.00}, 180.0, 5.0,  Motion::Steady}},
	};
}

bool LightFor(const std::string& Kind, Light& Out)
{
	for (const Entry& E : Marks)
	{
		if (Kind == E.Kind)
		{
			Out = E.Mark;
			return true;
		}
	}
	return false;
}

double Beat(Motion Move, double Seconds)
{
	if (Move == Motion::Fire) return 0.78 + 0.14 * std::sin(Seconds * 9.1) + 0.08 * std::sin(Seconds * 23.7);
	// a flash every two seconds, never quite dark
	if (Move == Motion::Beacon) return std::fmod(Seconds, 2.0) < 0.35 ? 1.0 : 0.08;
	return 1.0;
}
}
