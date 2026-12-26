// What a person does with their pack: eat, treat, fit, mend, read, make, die and start again.
// A port of the rules in server/game/players.js. The server decides; this lets the client say why not
// before asking, show how long it takes, and run the same rules without a server in tests.
// Anything that takes time is Begin... (checks, gives the time and the noise) then Finish... (applies).
#pragma once
#include <string>
#include <vector>
#include "Z1Inventory.h"
#include "Z1LootRules.h"
#include "Z1Progress.h"

namespace z1
{
namespace loot
{
struct Survivor
{
	double hp = 100, stamina = 100, food = 80, water = 80, infection = 0, bleed = 0;
	Inventory inv = Empty();
	int slot = 0; // held belt slot, -1 none
	std::vector<std::string> known;
	SkillXp skills;
	Record record;
};

struct Start
{
	std::string why;    // empty = go ahead
	double seconds = 0; // how long before Finish
	std::string noise;  // noise it makes as it starts, empty = none
};

/** the stack in hand, or null */
Stack* HeldStack(Survivor& p);
/** experience in "scav", "craft" or "med"; returns the new level when it went up, else 0 */
int Gain(Survivor& p, const std::string& skill, double xp);
int Level(const Survivor& p, const std::string& skill);

Start BeginUse(Survivor& p, int slot);
/** nearFire: a lit campfire within 4 m makes food go further */
std::string FinishUse(Survivor& p, int slot, const std::string& item, bool nearFire);
/** slot = a suppressor or an extended magazine to fit to the held gun; -1 takes the suppressor off, -2 the magazine */
std::string Attach(Survivor& p, int slot);
Start BeginRepair(Survivor& p, int kitSlot);
std::string FinishRepair(Survivor& p, int kitSlot, int weaponSlot);
Start BeginRead(Survivor& p, int slot);
std::string FinishRead(Survivor& p, int slot);
Start BeginCraft(const Survivor& p, const std::string& recipe, bool nearBench);
std::string FinishCraft(Survivor& p, const std::string& recipe);

/** what you carried stays on the body; what you learned stays with you. daysLived in game days */
Inventory Die(Survivor& p, double daysLived);
/** a fresh start: a veteran has a little more kit, never a gun */
void Reset(Survivor& p);
}
}
