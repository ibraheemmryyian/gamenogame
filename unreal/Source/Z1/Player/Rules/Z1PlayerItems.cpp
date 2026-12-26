#include "Z1PlayerItems.h"
#include <cmath>
#include <cstring>

namespace z1::player
{
#include "Z1PlayerItemsGen.inl"

	double MaxCarryWeight() { return GMaxCarryWeight; }

	bool ItemDef::Is(const char* k) const { return std::strcmp(kind, k) == 0; }

	int ItemCount() { return static_cast<int>(sizeof(GItemTable) / sizeof(GItemTable[0])); }
	const ItemDef& ItemAt(int index) { return GItemTable[index]; }

	const ItemDef* FindItem(const std::string& id)
	{
		for (int i = 0; i < ItemCount(); i++)
			if (id == GItemTable[i].id) return &GItemTable[i];
		return nullptr;
	}

	int HeldIndex(const std::string& id)
	{
		for (int i = 0; i < ItemCount(); i++)
			if (id == GItemTable[i].id) return i + 1;
		return 0;
	}

	std::string ItemFromHeldIndex(int held)
	{
		return held > 0 && held <= ItemCount() ? std::string(GItemTable[held - 1].id) : std::string();
	}

	int MagOf(const std::string& id, const ItemMeta& meta)
	{
		const ItemDef* W = FindItem(id);
		if (!W || !W->mag) return 0;
		const ItemDef* E = FindItem("ext_mag");
		return static_cast<int>(std::floor(W->mag * (meta.ext && E ? E->magX : 1.0) + 0.5));
	}
}
