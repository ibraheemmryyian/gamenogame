// The held item: rate of fire, magazine, fire mode, jam, reload and use timers. A port of class Hands in
// client/src/player.js. The server decides every hit and every round; this only keeps the feel immediate.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "Z1PlayerItems.h"

namespace z1::player
{
	struct Slot
	{
		std::string id;      // empty = nothing in this slot
		int count = 0;
		ItemMeta meta;
	};
	using Inventory = std::vector<Slot>;

	enum class HandAction { Shot, Dry, Jam, Melee, Throw, Use, Hammer, Reload, Reloaded };

	struct HandEvent
	{
		HandAction k;
		double reach = 0, rate = 0, stamina = 0;  // Melee: the blow's numbers (fists when nothing is held)
		bool chop = false;
	};

	struct HandInput
	{
		bool fire = false, pressed = false;
		int ammo = 0, reserve = 0;
		double stamina = 100;
		bool moving = false, aim = false, run = false;
		bool weary = false; // tired arms still swing, only slower, instead of refusing
	};

	class Hands
	{
	public:
		int slot = -1;
		std::string item;
		ItemMeta meta;
		double cool = 0, reloadT = 0, reloadDur = 0, useT = 0, spread = 0;
		std::map<std::string, bool> semi;

		const ItemDef* Def() const { return item.empty() ? nullptr : FindItem(item); }
		void Equip(int inSlot, const Inventory& inv);
		void Sync(const Inventory& inv);
		bool Auto() const;
		/** V: automatic or single shots. Empty when this weapon has only one mode. */
		std::string ToggleMode();
		double UseTime() const;
		std::vector<HandEvent> Update(double dt, const HandInput& s);
		/** R: start a reload if it makes sense */
		bool Reload(int ammo, int reserve);
		/** the rifle and the shotgun take one round at a time (set with weighted movement; the web loads a magazine) */
		bool byShell = false;
	};
}
