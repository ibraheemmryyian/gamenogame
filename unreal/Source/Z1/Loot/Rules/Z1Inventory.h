// Inventory transactions, a port of server/game/inv.js. A container is a fixed number of slots.
// Every function applies completely or reports exactly how much it moved: nothing is created or lost here.
#pragma once
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "Z1Tables.h"

namespace z1
{
namespace loot
{
constexpr int Slots = 24, BeltSlots = 6;

struct Meta
{
	std::optional<int> mag;
	std::optional<double> cond;
	bool sup = false, ext = false;
	std::string r; // the recipe a schematic teaches
};
struct Stack
{
	std::string id; // empty = nothing in this slot
	int n = 0;
	bool hasMeta = false;
	Meta meta;
	bool Empty() const { return id.empty(); }
};
using Inventory = std::vector<Stack>;

Inventory Empty(int n = Slots);
bool SlotOk(const Inventory& inv, int i);
int Count(const Inventory& inv, const std::string& id);
double Weight(const Inventory& inv);
/** add up to n; returns the number that did NOT fit (space or weight). maxW < 0: no weight limit */
int Add(Inventory& inv, const std::string& id, int n, const Meta* meta = nullptr, double maxW = 42);
/** remove exactly n of an item, or nothing */
bool Take(Inventory& inv, const std::string& id, int n);
/** remove n from one slot; empty if the request is impossible */
std::optional<Stack> TakeAt(Inventory& inv, int i, int n);
/** drag between slots: merge, split or swap. n < 0: the whole stack */
bool Move(Inventory& inv, int from, int to, int n = -1);
/** move n from a slot of src into dst; returns how many really moved */
int Transfer(Inventory& src, int i, int n, Inventory& dst, double maxW = 42);
/** craft one recipe atomically */
bool Craft(Inventory& inv, const Recipe& recipe, double maxW = 42);
/** swap two selections of {slot, count} between containers atomically (trading) */
bool Exchange(Inventory& a, const std::vector<std::pair<int, int>>& give, Inventory& b, const std::vector<std::pair<int, int>>& get, double maxA = 42, double maxB = -1);
/** is this a sane saved container? */
bool Valid(const Inventory& inv);
/** rounds a gun holds, with its fittings */
int MagOf(const std::string& id, const Meta* meta);
}
}
