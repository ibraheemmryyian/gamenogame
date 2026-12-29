// Which model stands for which item of shared/items.js. Plain C++, checked by Tests/art_test.cpp
// against the files in ArtSource/Items, so that a renamed or missing model fails there and not in play.
#pragma once
#include <cstring>

namespace z1
{
namespace art
{
struct ItemModel
{
	const char* item;   // id in shared/items.js
	const char* model;  // SM_<model> in Content/Z1/{Art,Open}/Items
};

// several items share a model; an item that is not here keeps its placeholder shape
inline const ItemModel ItemModels[] = {
	{"pistol", "pistol"}, {"rifle", "rifle"}, {"carbine", "carbine"}, {"shotgun", "shotgun"},
	{"knife", "knife"}, {"machete", "machete"}, {"bat", "bat"}, {"bat_nailed", "bat"}, {"crowbar", "crowbar"},
	{"axe", "axe"}, {"sledge", "sledge"}, {"hammer", "hammer"}, {"flashlight", "flashlight"},
	{"grenade", "grenade"}, {"noisemaker", "noisemaker"},
	{"medkit", "medkit"}, {"bandage", "bandage"}, {"duct_tape", "bandage"}, {"poultice", "bandage"},
	{"beans", "beans"}, {"soda", "soda"}, {"tin", "tin"}, {"apple", "apple"}, {"potato", "potato"}, {"water", "water"},
	{"ammo_9mm", "ammo"}, {"ammo_762", "ammo"}, {"ammo_556", "ammo"}, {"ammo_12g", "ammo"}, {"ext_mag", "ammo"},
	{"bow", "bow"}, {"arrow", "arrow"}, {"molotov", "molotov"}, {"suppressor", "suppressor"}, {"plank", "plank"},
	{"painkillers", "painkillers"}, {"antibiotics", "antibiotics"}, {"nails", "nails"}, {"cloth", "cloth"}, {"jerky", "jerky"}, {"raw_meat", "jerky"}, {"cooked_meat", "jerky"},
	{"fuel", "fuel"}, {"repair_kit", "repair_kit"}, {"electronics", "electronics"}, {"schematic", "schematic"}, {"scrap", "scrap"},
};

inline const char* ModelFor(const char* item)
{
	for (const ItemModel& m : ItemModels)
	{
		if (std::strcmp(m.item, item) == 0) return m.model;
	}
	return nullptr;
}
}
}
