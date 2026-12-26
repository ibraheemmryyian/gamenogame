#include "Z1PackView.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include "Z1LootRules.h"

namespace z1
{
namespace loot
{
static const Meta* PackMeta(const Stack& s) { return s.hasMeta ? &s.meta : nullptr; }
static bool Knows(const std::vector<std::string>& known, const char* id) { return std::find(known.begin(), known.end(), id) != known.end(); }
static std::string Plain(double v)
{
	char buf[32];
	std::snprintf(buf, sizeof buf, "%.10g", v);
	return buf;
}

std::vector<std::string> ItemActions(const Inventory& inv, int i, int heldSlot)
{
	std::vector<std::string> out;
	if (!SlotOk(inv, i) || inv[i].Empty()) return out;
	const Stack& s = inv[i];
	const ItemDef* d = FindItem(s.id);
	if (!d) return {"drop"};
	const Stack* g = SlotOk(inv, heldSlot) && !inv[heldSlot].Empty() ? &inv[heldSlot] : nullptr;
	const ItemDef* G = g ? FindItem(g->id) : nullptr;
	const ItemKind k = d->kind;
	if (k == ItemKind::Food || k == ItemKind::Drink || k == ItemKind::Med || k == ItemKind::Note) out.push_back("use");
	if (k == ItemKind::Repair && G && G->wear != 0 && CondOf(PackMeta(*g)) < 100) out.push_back("use");
	if (s.id == "suppressor" && G && G->suppressible && !(g->hasMeta && g->meta.sup)) out.push_back("attach");
	if (s.id == "ext_mag" && G && std::any_of(d->fits.begin(), d->fits.end(), [G](const char* f) { return std::string(f) == G->id; }) && !(g->hasMeta && g->meta.ext)) out.push_back("attach");
	if ((k == ItemKind::Weapon || k == ItemKind::Melee || k == ItemKind::Tool || k == ItemKind::Throw) && i < BeltSlots) out.push_back("hold");
	if (i >= BeltSlots && k != ItemKind::Ammo && k != ItemKind::Material) out.push_back("belt");
	if (s.n > 1 && std::any_of(inv.begin(), inv.end(), [](const Stack& q) { return q.Empty(); })) out.push_back("split");
	out.push_back("drop");
	return out;
}

RecipeState StateOf(const Recipe& r, const Inventory& inv, bool nearBench, const std::vector<std::string>& known)
{
	RecipeState s;
	bool all = true;
	for (const Amount& a : r.in)
	{
		const int have = Count(inv, a.item);
		s.need.push_back({a.item, a.n, have, have >= a.n});
		all = all && have >= a.n;
	}
	s.locked = r.learn && !Knows(known, r.id);
	s.bench = r.bench && !nearBench;
	s.ok = !s.locked && all && (!r.bench || nearBench);
	return s;
}

std::vector<std::pair<const Recipe*, RecipeState>> SortedRecipes(const Inventory& inv, bool nearBench, const std::vector<std::string>& known)
{
	std::vector<std::pair<const Recipe*, RecipeState>> out;
	for (const Recipe& r : Recipes()) out.push_back({&r, StateOf(r, inv, nearBench, known)});
	std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b)
	{
		if (a.second.ok != b.second.ok) return a.second.ok;
		if (a.second.locked != b.second.locked) return b.second.locked;
		return false;
	});
	return out;
}

std::string HeldLabel(const std::string& id, const Meta* meta)
{
	const ItemDef* d = FindItem(id);
	if (!d) return "Bare hands";
	const double c = d->wear != 0 ? CondOf(meta) : 100;
	std::string out = d->name;
	if (meta && meta->sup) out += ", suppressed";
	if (meta && meta->ext) out += ", long magazine";
	if (c <= 0) out += d->kind == ItemKind::Weapon ? ", jammed" : ", broken";
	else if (c < 25) out += ", falling apart";
	return out;
}

std::vector<std::pair<std::string, std::string>> ItemFacts(const std::string& id, const Meta* meta, const std::vector<std::string>& known)
{
	std::vector<std::pair<std::string, std::string>> f;
	const ItemDef* d = FindItem(id);
	if (!d) return f;
	const int m = MagOf(id, meta);
	if (TierOf(id)) f.push_back({"Rarity", RarityNames()[TierOf(id)]});
	if (d->wear != 0)
	{
		const double c = CondOf(meta);
		std::string word = CondWord(c);
		for (char& ch : word) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
		f.push_back({"Condition", Plain(std::floor(c + 0.5)) + "%, " + word});
	}
	if (d->kind == ItemKind::Weapon)
	{
		f.push_back({"Damage", d->pellets ? Plain(d->dmg) + " x " + Plain(d->pellets) : Plain(d->dmg)});
		f.push_back({"Range", Plain(d->range) + " m"});
		f.push_back({"Magazine", meta && meta->mag ? Plain(*meta->mag) + " of " + Plain(m) : Plain(m)});
		const ItemDef* ammo = d->ammo ? FindItem(d->ammo) : nullptr;
		f.push_back({"Takes", ammo ? ammo->name : d->ammo ? d->ammo : ""});
		if (meta && meta->ext) f.push_back({"Fitted", "Long magazine"});
	}
	if (!d->fits.empty())
	{
		std::string names;
		for (const char* k : d->fits) names += (names.empty() ? "" : ", ") + std::string(FindItem(k)->name);
		f.push_back({"Fits", names});
		f.push_back({"Holds", Plain(std::floor((d->magX - 1) * 100 + 0.5)) + "% more rounds"});
	}
	if (d->repair != 0) f.push_back({"Mends", "+" + Plain(d->repair) + "% to the weapon in your hand"});
	if (id == "schematic")
	{
		const Recipe* r = meta ? FindRecipe(meta->r) : nullptr;
		if (r) f.push_back({"Teaches", std::string(FindItem(r->out.item)->name) + (Knows(known, r->id) ? " (you know it)" : "")});
		else f.push_back({"Teaches", "Nothing, the pages are ruined"});
	}
	if (d->kind == ItemKind::Melee)
	{
		f.push_back({"Damage", Plain(d->dmg)});
		f.push_back({"Swing", Plain(d->rate) + " s"});
		f.push_back({"Effort", Plain(d->stamina)});
	}
	if (d->food != 0) f.push_back({"Food", "+" + Plain(d->food)});
	if (d->water != 0) f.push_back({"Water", "+" + Plain(d->water)});
	if (d->heal != 0) f.push_back({"Health", "+" + Plain(d->heal)});
	if (d->stopsBleed) f.push_back({"Bleeding", "Stops it"});
	if (d->cures) f.push_back({"Infection", "Clears it"});
	if (d->stealthKill) f.push_back({"From behind", "Silent kill"});
	if (d->chop) f.push_back({"Use", "Fells trees"});
	if (d->build) f.push_back({"Use", "Builds and repairs"});
	if (d->fuel != 0) f.push_back({"Runs a generator", Plain(d->fuel) + " s"});
	f.push_back({"Weighs", Plain(std::floor(d->weight * 100 + 0.5) / 100) + " kg"});
	return f;
}

RoadView Road(const Record& r)
{
	RoadView v;
	v.rank = RankOf(r.done);
	int i = 0;
	for (const Stage& st : Stages())
	{
		StageView s;
		s.stage = &st;
		s.reached = i <= v.rank;
		s.next = i == v.rank + 1;
		for (const Milestone& m : st.milestones)
		{
			const bool done = std::find(r.done.begin(), r.done.end(), m.id) != r.done.end();
			const std::string counts = m.counts;
			const double have = counts.rfind("built:", 0) == 0 ? 0 : CountOf(r, counts); // the web journal shows 0 until done for things built
			s.milestones.push_back({&m, done, done ? m.goal : std::min(m.goal, static_cast<int>(std::floor(have)))});
		}
		v.stages.push_back(s);
		i++;
	}
	return v;
}
}
}
