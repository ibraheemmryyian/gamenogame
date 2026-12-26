// Items, loot tables, recipes, zones and the road of ranks. The data itself is generated from shared/
// by tools/unreal-gen-building.mjs into Z1Tables.cpp: change it there, not here.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace z1
{
namespace loot
{
enum class ItemKind { Weapon, Melee, Ammo, Food, Drink, Med, Tool, Material, Attach, Throw, Repair, Note, Misc };

struct ItemDef
{
	const char* id;
	const char* name;
	ItemKind kind;
	double weight;
	int stack;
	const char* model;
	// weapons and melee
	const char* ammo;  // null when none
	const char* noise; // null when none
	int mag, pellets, hands;
	double dmg, rpm, range, spread, reload, recoil, wear, reach, rate, stamina, arc;
	bool is_auto, suppressible, stealthKill, knock, pry, chop;
	// consumables, tools, attachments
	double food, water, heal, use, repair, magX, light, fuse, lasts, radius, burn, fuel;
	bool stopsBleed, cures, build;
	std::vector<const char*> fits;
};

struct LootEntry { const char* item; double weight; int min, max; };
struct LootTable { const char* id; std::vector<LootEntry> entries; };
struct Amount { const char* item; int n; };
struct Recipe
{
	const char* id;
	Amount out;
	std::vector<Amount> in;
	double time;
	const char* noise; // null when quiet
	bool bench, learn;
};

struct Zone { const char* id; const char* name; double fill, luck; int condMin, condMax; std::vector<LootEntry> extra; };
struct Skill { const char* id; const char* name; const char* does; const char* per; };
struct Milestone { const char* id; const char* text; const char* counts; int goal; };
struct Stage { const char* rank; const char* about; std::vector<Amount> kit; std::vector<Milestone> milestones; };

const std::vector<ItemDef>& Items();          // in shared/items.js order: the network names held items by this index
const ItemDef* FindItem(const std::string& id);
const std::vector<LootTable>& LootTables();
const LootTable* FindLootTable(const std::string& id);
const std::vector<Recipe>& Recipes();
const Recipe* FindRecipe(const std::string& id);
const std::vector<std::string>& Learnable();
const std::vector<Zone>& Zones();
const Zone* FindZone(const std::string& id);
const std::vector<LootEntry>& HighEntries();
int TierOf(const std::string& item);
const std::vector<Skill>& Skills();
const std::vector<int>& Levels();
const std::vector<Stage>& Stages();
/** what a skilled searcher may find on top, by zone */
const std::vector<const char*>& BonusFinds(const std::string& zone);
double MaxWeight();
const std::vector<std::string>& RarityNames();
}
}
