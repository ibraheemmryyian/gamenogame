// Player construction from blueprints: what can be built, what it covers and what a hammer blow takes.
// The data is generated from shared/buildables.js by tools/unreal-gen-building.mjs.
#pragma once
#include <array>
#include <string>
#include <utility>
#include <vector>

namespace z1
{
namespace build
{
enum class Place { Edge, Cell, Open };
struct Cost { const char* item; int n; };

struct Buildable
{
	const char* id;
	const char* name;
	Place place;
	std::vector<Cost> cost; // in the order materials go in
	double hp;
	int len, w, d, tier, store;
	double h, hazard, light, deckY, shock, fuelUse;
	int needs, power;
	bool gate, blocks, spawn, cook, bench, climb, tin, recruits;
	const char* grows;  // item, or null
	const char* gives;  // item, or null
	const char* noise;  // noise kind while running, or null
	const char* convertsFrom;
	const char* convertsTo;
	int convertsN;
	int logs; // whole logs a holder takes
	int trap; // damage when it goes off
	const char* dries; // item hung up to dry, or null
};

const std::vector<Buildable>& Buildables();
const Buildable* Find(const std::string& id);

/** cells covered by a 'cell' buildable; x,z = min corner; rot 0/2 keeps w x d, 1/3 swaps */
std::vector<std::array<int, 2>> Footprint(const Buildable& def, int x, int z, int rot);
/** edges covered by an 'edge' buildable: {cellX, cellZ, dir} */
std::vector<std::array<int, 3>> EdgeRun(const Buildable& def, int x, int z, int rot);
/** metres a noise carries (shared/noise.js) */
int NoiseRadius(const std::string& kind);
/** units of material in the whole thing, which is also the number of hammer blows */
int Units(const Buildable& def);
}
}
