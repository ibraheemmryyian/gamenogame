// What the picture may spend: how many of the small extras each quality level gets, and a governor that trades
// resolution for frame rate so a bigger world still moves smoothly on a small GPU. Plain C++.
#pragma once

namespace z1::budget
{
struct Extras
{
	int StreetLights;  // lamps lit at once, nearest first; none of them cast shadows
	int RoomLights;    // fill lights in the storey you stand in
	int Litter;        // leaves and dust blowing about
	int RoomShadows;   // how many of the room lights, nearest first, cast shadows
	int Landmarks;     // lights that mark the places on the map, nearest first
};
/** Level: 0 low, 1 medium, 2 high, 3 epic */
Extras For(int Level);

/** the frame time aimed at, seconds */
constexpr double TARGET = 1.0 / 60.0;
constexpr double LOWEST_SCALE = 0.5;

/** resolution scale: eases down when frames run long for a while, and back up to what the player asked for */
class Governor
{
public:
	/** one frame; Asked is the player's render scale. Returns the scale to draw at. */
	double Step(double Seconds, double Asked);
	double Scale() const { return Now; }

private:
	double Now = 0.0, Smooth = TARGET, Slow = 0.0, Fast = 0.0;
};
}
