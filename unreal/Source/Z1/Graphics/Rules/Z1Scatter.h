// Where grass, bushes, ferns, pebbles and dead wood grow, and what a clump of placeholder grass looks like.
// Worked out from the map alone, so the same ground always grows the same things. Looks only: nothing collides.
#pragma once
#include "Z1World.h"
#include <cstdint>
#include <vector>

namespace z1::scatter
{
constexpr double TILE = 12.0;  // metres

enum class Kind : uint8_t { Grass, Bush, Fern, Pebble, Deadfall, Count };

struct Item
{
	Kind What = Kind::Grass;
	double X = 0, Y = 0, Z = 0;  // game space
	double Yaw = 0, Scale = 1;
	uint32_t Variant = 0;        // any number: pick a mesh with it
};

/** triangles in game space, ready to hand to a renderer */
struct Mesh
{
	std::vector<double> Pos;     // x y z
	std::vector<float> UV;       // u, v (0 at the root, 1 at the tip)
	std::vector<float> Tint;     // one 0..1 brightness per vertex
	std::vector<int32_t> Index;
	int32_t Vertices() const { return static_cast<int32_t>(Pos.size() / 3); }
};

/** open natural ground: not road, water, rock face or inside a building. Surface is MAP_N*MAP_N, or null */
bool Growable(const World& W, const uint8_t* Surface, double X, double Z);
/** what grows in one tile; TileX = floor(x / TILE). Density 0..1 thins it out */
std::vector<Item> Grow(const World& W, const uint8_t* Surface, int32_t TileX, int32_t TileZ, double Density);
/** adds the blades of one clump of grass */
void Blades(const Item& Clump, Mesh& Out);
}
