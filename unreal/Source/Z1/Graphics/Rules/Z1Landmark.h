// The light that marks each place on the map after dark, so that a hospital, a camp and an airfield can be told apart
// from far off. Plain C++.
#pragma once
#include <string>

namespace z1::places
{
enum class Motion { Steady, Fire, Beacon };

struct Light
{
	double Color[3];
	double Candela;
	double Height;  // metres over the ground
	Motion Move;
};

/** false for a kind that gets none (the city has its street lamps) */
bool LightFor(const std::string& Kind, Light& Out);
/** how bright it is at this second, 0..1 */
double Beat(Motion Move, double Seconds);
}
