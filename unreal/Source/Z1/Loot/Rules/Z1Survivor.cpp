#include "Z1Survivor.h"
#include <algorithm>
#include <cmath>

namespace z1
{
namespace loot
{
static Start No(const std::string& why) { Start s; s.why = why; return s; }
static const Meta* MetaOf(const Stack& s) { return s.hasMeta ? &s.meta : nullptr; }

Stack* HeldStack(Survivor& p)
{
	return p.slot >= 0 && SlotOk(p.inv, p.slot) && !p.inv[p.slot].Empty() ? &p.inv[p.slot] : nullptr;
}

static double& Xp(SkillXp& s, const std::string& k) { return k == "scav" ? s.scav : k == "craft" ? s.craft : s.med; }
int Level(const Survivor& p, const std::string& k) { return LevelOf(k == "scav" ? p.skills.scav : k == "craft" ? p.skills.craft : p.skills.med); }

int Gain(Survivor& p, const std::string& k, double xp)
{
	if (!(xp > 0)) return 0;
	const int was = Level(p, k);
	Xp(p.skills, k) += xp;
	const int now = Level(p, k);
	return now > was ? now : 0;
}

Start BeginUse(Survivor& p, int i)
{
	const ItemDef* d = SlotOk(p.inv, i) && !p.inv[i].Empty() ? FindItem(p.inv[i].id) : nullptr;
	if (!d) return No("Nothing there");
	if (d->kind == ItemKind::Food || d->kind == ItemKind::Drink || d->kind == ItemKind::Med)
	{
		Start s;
		s.seconds = (d->use != 0 ? d->use : 1.2) * (d->kind == ItemKind::Med ? MedTime(Level(p, "med")) : 1);
		return s;
	}
	if (d->kind == ItemKind::Repair) return BeginRepair(p, i);
	if (d->kind == ItemKind::Note) return BeginRead(p, i);
	if (d->kind == ItemKind::Attach) { Start s; s.why = Attach(p, i); return s; }
	if (i < BeltSlots)
	{
		p.slot = i; // held from now
		return Start{};
	}
	return No("You cannot use that");
}

std::string FinishUse(Survivor& p, int i, const std::string& item, bool nearFire)
{
	const ItemDef* d = FindItem(item);
	if (!d || !SlotOk(p.inv, i) || p.inv[i].id != item || !TakeAt(p.inv, i, 1)) return "It is gone";
	const double cook = d->kind == ItemKind::Food && nearFire ? 1.4 : 1;
	if (item == "raw_meat")
	{
		if (nearFire) { Add(p.inv, "cooked_meat", 1); return ""; }   // by a fire it is cooked, not eaten
		p.water = std::max(0.0, p.water - 12);
	}
	const bool med = d->kind == ItemKind::Med;
	const double heal = d->heal != 0 ? std::min(100 - p.hp, d->heal * (med ? MedHeal(Level(p, "med")) : 1)) : 0;
	// treating a real wound teaches, a plaster on a scratch does not
	const double xp = med ? heal / 5 + (d->stopsBleed && p.bleed != 0 ? 3 : 0) + (d->cures && p.infection != 0 ? 4 : 0) : 0;
	if (d->food != 0) p.food = std::min(100.0, p.food + d->food * cook);
	if (d->water != 0) p.water = std::min(100.0, p.water + d->water);
	if (heal != 0) p.hp += heal;
	if (d->stopsBleed) p.bleed = 0;
	if (d->cures) p.infection = 0;
	if (item == "beans") Add(p.inv, "tin", 1);
	if (xp >= 1) Gain(p, "med", std::floor(xp + 0.5));
	return "";
}

std::string Attach(Survivor& p, int i)
{
	Stack* g = HeldStack(p);
	const ItemDef* W = g ? FindItem(g->id) : nullptr;
	if (!W || W->kind != ItemKind::Weapon) return "Hold a gun first";
	if (!g->hasMeta) { g->hasMeta = true; g->meta.mag = 0; }
	if (i == -1)
	{
		if (!g->meta.sup) return "Nothing to remove";
		if (Add(p.inv, "suppressor", 1)) return "You cannot carry more";
		HeldStack(p)->meta.sup = false;
		return "";
	}
	if (i == -2)
	{ // the rounds that only fitted the long magazine come out with it
		if (!g->meta.ext) return "Nothing to remove";
		Inventory c = p.inv;
		const int over = std::max(0, g->meta.mag.value_or(0) - W->mag);
		if (Add(c, "ext_mag", 1) || (over && Add(c, W->ammo, over))) return "You cannot carry more";
		Meta& cm = c[p.slot].meta;
		cm.mag = cm.mag.value_or(0) - over;
		cm.ext = false;
		p.inv = c;
		return "";
	}
	const std::string it = SlotOk(p.inv, i) ? p.inv[i].id : "";
	if (it == "suppressor")
	{
		if (!W->suppressible) return "This gun takes no suppressor";
		if (g->meta.sup) return "Already suppressed";
		TakeAt(p.inv, i, 1);
		HeldStack(p)->meta.sup = true;
		return "";
	}
	if (it == "ext_mag")
	{
		const auto& fits = FindItem("ext_mag")->fits;
		if (std::none_of(fits.begin(), fits.end(), [W](const char* f) { return std::string(f) == W->id; })) return "That magazine does not fit this gun";
		if (g->meta.ext) return "It already has a long magazine";
		TakeAt(p.inv, i, 1);
		HeldStack(p)->meta.ext = true;
		return "";
	}
	return "That does not fit a gun";
}

Start BeginRepair(Survivor& p, int i)
{
	(void)i;
	Stack* g = HeldStack(p);
	const ItemDef* W = g ? FindItem(g->id) : nullptr;
	if (!W || W->wear == 0) return No("Hold the weapon you want to mend");
	if (CondOf(MetaOf(*g)) >= 100) return No("It needs no mending");
	Start s;
	s.seconds = FindItem("repair_kit")->use * CraftTime(Level(p, "craft"));
	s.noise = "loot";
	return s;
}

std::string FinishRepair(Survivor& p, int kit, int weapon)
{
	const int L = Level(p, "craft"); // the level the work was started with
	if (p.slot != weapon || !HeldStack(p) || !SlotOk(p.inv, kit) || p.inv[kit].id != "repair_kit") return "The kit or the weapon is gone";
	const std::string weaponId = p.inv[weapon].id;
	if (!TakeAt(p.inv, kit, 1)) return "The kit or the weapon is gone";
	Stack& g = p.inv[weapon];
	const ItemDef* W = FindItem(weaponId);
	if (!g.hasMeta) { g.hasMeta = true; g.meta = Meta{}; if (W->kind == ItemKind::Weapon) g.meta.mag = 0; }
	g.meta.cond = std::min(100.0, CondOf(&g.meta) + FindItem("repair_kit")->repair + RepairBonus(L));
	Gain(p, "craft", 3);
	p.record.mended++;
	Note(p.record, static_cast<int>(p.known.size()));
	return "";
}

static const Recipe* Taught(const Stack& s)
{
	const Recipe* r = s.hasMeta ? FindRecipe(s.meta.r) : nullptr;
	return r && r->learn ? r : nullptr;
}

Start BeginRead(Survivor& p, int i)
{
	const Recipe* r = SlotOk(p.inv, i) ? Taught(p.inv[i]) : nullptr;
	if (!r) return No("The pages are too damaged to read");
	if (std::find(p.known.begin(), p.known.end(), r->id) != p.known.end()) return No(std::string("You already know how to make ") + FindItem(r->out.item)->name + ". Someone else might not");
	Start s;
	s.seconds = FindItem("schematic")->use;
	return s;
}

std::string FinishRead(Survivor& p, int i)
{
	const Recipe* r = SlotOk(p.inv, i) && p.inv[i].id == "schematic" ? Taught(p.inv[i]) : nullptr;
	if (!r || !TakeAt(p.inv, i, 1)) return "The schematic is gone";
	if (std::find(p.known.begin(), p.known.end(), r->id) == p.known.end()) p.known.push_back(r->id);
	Note(p.record, static_cast<int>(p.known.size()));
	return "";
}

Start BeginCraft(const Survivor& p, const std::string& id, bool nearBench)
{
	const Recipe* r = FindRecipe(id);
	if (!r) return No("Unknown recipe");
	if (r->learn && std::find(p.known.begin(), p.known.end(), r->id) == p.known.end()) return No(std::string("You do not know how to make ") + FindItem(r->out.item)->name + ". Find its schematic");
	if (r->bench && !nearBench) return No("You need a workbench");
	for (const Amount& a : r->in)
		if (Count(p.inv, a.item) < a.n) return No(std::string("Missing ") + FindItem(a.item)->name);
	Start s;
	s.seconds = r->time * CraftTime(Level(p, "craft"));
	if (r->noise) s.noise = r->noise;
	return s;
}

std::string FinishCraft(Survivor& p, const std::string& id)
{
	const Recipe* r = FindRecipe(id);
	if (!r || !Craft(p.inv, *r)) return "No room, or materials are gone";
	Gain(p, "craft", std::ceil(r->time));
	p.record.made++;
	Note(p.record, static_cast<int>(p.known.size()));
	return "";
}

Inventory Die(Survivor& p, double daysLived)
{
	const double days = std::floor(daysLived * 10) / 10;
	Record& R = p.record;
	R.deaths++;
	R.bestDays = std::max(R.bestDays, days);
	R.totalDays = std::floor((R.totalDays + days) * 10 + 0.5) / 10;
	p.skills.scav = std::floor(p.skills.scav * KeepOnDeath);
	p.skills.craft = std::floor(p.skills.craft * KeepOnDeath);
	p.skills.med = std::floor(p.skills.med * KeepOnDeath);
	Inventory body = p.inv;
	p.inv = Empty();
	p.infection = p.bleed = 0;
	return body;
}

void Reset(Survivor& p)
{
	p.hp = 100; p.stamina = 100; p.food = 80; p.water = 80; p.infection = 0; p.bleed = 0; p.slot = 0;
	p.inv = Empty();
	for (const char* id : {"knife", "flashlight", "bandage", "water"}) Add(p.inv, id, 1);
	for (const Amount& a : KitFor(RankOf(p.record.done))) Add(p.inv, a.item, a.n);
}
}
}
