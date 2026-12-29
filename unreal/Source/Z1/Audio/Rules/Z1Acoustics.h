// How sound gets about in three pitch bands, through and round buildings, as plain C++. The same thing as shared/acoustics.js, which is what the dead hear with;
// unreal/Tests/acoustics_test.cpp checks the two agree. Positions are the server's: metres, y up.
#pragma once

#include "Z1World.h"

#include <cstdint>
#include <string>
#include <vector>

namespace z1::audio
{
constexpr double Booming = 90;   // from this radius up a sound goes through buildings as a whole

struct SoundPoint { double X = 0, Y = 0, Z = 0; int32_t Node = 0; };

struct Heard
{
	bool Reached = false;
	bool Shaped = false;         // a building was in the way, or around: false means plain open air
	double Length = 0;           // metres the sound travelled
	double Through = 1;          // share of its reach that got through
	double Clear = 1;            // high notes left against low: 1 crisp, 0 a dull thud
	double FromX = 0, FromY = 0, FromZ = 0;   // where it seems to come from: the doorway or window it last passed
};

// One sound of radius R and kind (heard by ears no keener than Reach) from Source, as it arrives at Listener.
Heard Trace(const World& W, const SoundPoint& Source, double R, double Reach, const SoundPoint& Listener, const std::string& Kind = std::string());

// share of a noise's reach a listener keeps in rain and wind (each 0..1): shared/weather.js weatherHearing
double WeatherHearing(double Rain, double Wind, bool Indoors, double Radius);

// the room you are in, measured from where you stand
struct RoomShape
{
	bool Indoors = false;
	double Volume = 0;           // cubic metres
	double Surface = 0;          // square metres of floor, ceiling and walls
	double Absorb = 1;           // share of a sound the surfaces take, doorways and windows you can see out of counted as all of it
	double Open = 0;             // share of the ways round you that lead out of the building
	double Rt60 = 0;             // seconds to die away: Sabine's formula
	double Delay = 0;            // seconds between one wall and the next
	double Damp = 0;             // Hz above which the echo has lost its edge
};
RoomShape MeasureRoom(const World& W, const SoundPoint& Ears);

// a reflection off a building front: where it bounces and how far it travelled in all
struct Echo { double X = 0, Y = 0, Z = 0, Length = 0; };
// the nearest few first reflections that arrive late enough to be heard apart from the sound itself; open air only
std::vector<Echo> Echoes(const World& W, const SoundPoint& Source, const SoundPoint& Listener, int32_t Max = 2);
}
