// Where a find lies decides how good it is. A port of shared/loot.js and the rolls in server/game/loot.js.
#pragma once
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "Z1Inventory.h"
#include "../../Core/Rules/Z1Rng.h"

namespace z1
{
namespace loot
{
constexpr int CityX0 = 606 + 256, CityZ0 = 526 + 256, CityBlock = 64, CityStreet = 12, CityN = 5;
constexpr int CitySize = CityN * CityBlock + (CityN + 1) * CityStreet;

/** a building as far as loot cares: where worldgen put it */
struct LootBuilding { std::string type, site; int x = 0, z = 0; };
std::string ZoneOf(const LootBuilding& b);
/** zone of a spot in the open (cars): cell coordinates */
std::string ZoneAt(double cx, double cz);

double HeightLuck(int floor);
double FillOf(const std::string& zone, int floor = 0);
/** weighted list for one table in one zone and storey */
std::vector<std::pair<LootEntry, double>> Entries(const std::string& table, const std::string& zone, int floor = 0);

/** shared/rng.js pick: an index below count */
inline int PickIndex(Rng& rng, int count) { return static_cast<int>(std::floor(rng.Next() * count)); }

struct Find
{
	std::string item;
	int n = 0;
	bool hasMeta = false;
	Meta meta;
};
Find Roll(Rng& rng, const std::string& table, const std::string& zone, int floor = 0);
/** what a loot spot holds in an epoch; empty when the spot holds nothing */
std::optional<Find> SpotRoll(uint32_t seed, int spot, int epoch, const std::string& table, const std::string& zone, int floor);

/** condition of a weapon in hand: 100 unless worn */
double CondOf(const Meta* meta);
const char* CondWord(double c);
/** one shot or landed blow: the new condition */
double Worn(double cond, double wear);
/** a broken blade or bat still hits, at half strength */
double BladeScale(const Stack& held);
}
}
