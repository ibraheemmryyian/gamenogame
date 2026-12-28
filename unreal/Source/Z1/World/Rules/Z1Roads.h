// Roads as smooth ribbons laid on the ground: rounded corners, gravel shoulders with ragged edges, lane lines,
// crossings in the city, ruts on dirt tracks (the kerbs are Graphics/Z1Street's). Look only: nobody stands on anything but the rules' ground.
// Plain C++.
#pragma once
#include <cstdint>
#include <vector>

namespace z1 { class World; }

namespace z1::roads
{
enum class Kind : uint8_t { Street, Highway, Dirt };
/** a road's centre line as the server generates it: game x, z pairs, and half its width in metres */
struct Line
{
	Kind Type = Kind::Highway;
	double Half = 5.0;
	std::vector<double> Xz;
};

enum class Paint : uint8_t { Asphalt, Gravel, Verge, Earth, Rut, Tuft, White, Yellow, Count };

/** one flat piece. Corners in game x, z, ordered so that triangles 0-1-2 and 2-1-3 face up (as the terrain's do) */
struct Quad
{
	float X[4];
	float Z[4];
	float Lift;    // metres above the ground
	Paint Colour;
	bool bFar;     // also drawn on distant ground
};

/** pieces are cut smaller where the ground bulges, so it does not show through */
std::vector<Quad> Build(const std::vector<Line>& Lines, const World& Map);

/** the height of the ground as it is drawn: Z1Terrain's triangles, Step metres on a side */
double GroundY(const World& Map, double X, double Z, int32_t Step);

/** smooth value noise 0..1, one feature per unit */
double Noise(double X, double Z);
}
