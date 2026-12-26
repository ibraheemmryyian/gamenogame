// The words and choices of the pack, crafting and journal screens. A port of the pure part of client/src/ui/logic.js.
#pragma once
#include <string>
#include <utility>
#include <vector>
#include "Z1Inventory.h"
#include "Z1Progress.h"

namespace z1
{
namespace loot
{
/** what the pack offers for an item, in order; first is the double-click action */
std::vector<std::string> ItemActions(const Inventory& inv, int i, int heldSlot);

struct Need { std::string id; int n = 0, have = 0; bool ok = false; };
struct RecipeState { std::vector<Need> need; bool bench = false, locked = false, ok = false; };
/** bench: a bench is needed and there is none near */
RecipeState StateOf(const Recipe& r, const Inventory& inv, bool nearBench, const std::vector<std::string>& known);
/** what you can make first, then what you lack things for, locked last */
std::vector<std::pair<const Recipe*, RecipeState>> SortedRecipes(const Inventory& inv, bool nearBench, const std::vector<std::string>& known);

/** the held item's name with what matters about it now */
std::string HeldLabel(const std::string& id, const Meta* meta);
/** rows of the item card: {label, value} */
std::vector<std::pair<std::string, std::string>> ItemFacts(const std::string& id, const Meta* meta, const std::vector<std::string>& known);

struct MilestoneView { const Milestone* m = nullptr; bool done = false; int have = 0; };
struct StageView { const Stage* stage = nullptr; bool reached = false, next = false; std::vector<MilestoneView> milestones; };
struct RoadView { int rank = 0; std::vector<StageView> stages; };
RoadView Road(const Record& r);
}
}
