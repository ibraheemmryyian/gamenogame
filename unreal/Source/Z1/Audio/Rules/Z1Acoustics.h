// How sound gets through buildings, as plain C++. The same thing as shared/acoustics.js, which is what the dead hear with;
// unreal/Tests/acoustics_test.cpp checks the two agree. Positions are the server's: metres, y up.
#pragma once

#include "Z1World.h"

#include <cstdint>
#include <vector>

namespace z1::audio
{
constexpr double Booming = 90;   // from this radius up a sound goes through buildings as a whole

struct SoundPoint { double X = 0, Y = 0, Z = 0; int32_t Node = 0; };

struct Heard
{
	bool Reached = false;
	bool Indoors = false;        // a building was in the way, or around: false means plain open air
	double Length = 0;           // metres the sound travelled
	double Through = 1;          // share of its reach that got through
	double FromX = 0, FromY = 0, FromZ = 0;   // where it seems to come from: the doorway or window it last passed
};

// One sound of radius R (heard by ears no keener than Reach) from Source, as it arrives at Listener.
Heard Trace(const World& W, const SoundPoint& Source, double R, double Reach, const SoundPoint& Listener);
}
