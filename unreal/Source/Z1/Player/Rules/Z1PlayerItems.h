// The item table (generated from shared/items.js) and the few item rules the client predicts.
#pragma once
#include <string>

namespace z1::player
{
	struct ItemDef
	{
		const char* id;
		const char* name;
		const char* kind;   // weapon|melee|ammo|food|drink|med|tool|material|attach|throw|repair|note|misc
		const char* ammo;
		const char* noise;
		int mag;
		int hands;
		bool automatic;
		bool suppressible;
		bool build;
		bool chop;
		double rpm, range, spread, recoil, reload, reach, rate, stamina, use, magX;

		bool Is(const char* k) const;
	};

	/** what an item in an inventory slot carries: [id, count, meta] on the wire */
	struct ItemMeta
	{
		int mag = 0;
		double cond = 100;  // condOf() in shared/loot.js: no value means new
		bool sup = false;
		bool ext = false;
	};

	/** MAX_WEIGHT in shared/items.js: carrying more slows you */
	double MaxCarryWeight();
	const ItemDef* FindItem(const std::string& id);
	int ItemCount();
	const ItemDef& ItemAt(int index);
	/** the actor snapshot's held byte: 0 = nothing, else 1 + index in the shared item order */
	int HeldIndex(const std::string& id);
	std::string ItemFromHeldIndex(int held);
	/** magOf() in shared/items.js: a long magazine holds more */
	int MagOf(const std::string& id, const ItemMeta& meta);
}

