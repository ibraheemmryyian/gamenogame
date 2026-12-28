#include "Z1LootRules.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace z1
{
namespace loot
{
std::string ZoneOf(const LootBuilding& b)
{
	if (b.type == "tower" || b.type == "highrise" || b.site == "hospital") return "downtown";
	if (b.site == "city")
	{
		const int S = CityBlock + CityStreet;
		auto k = [S](int v) { return std::max(0, std::min(CityN - 1, static_cast<int>(std::floor(static_cast<double>(v) / S)))); };
		const int ring = std::max(std::abs(k(b.x - CityX0) - 2), std::abs(k(b.z - CityZ0) - 2));
		return ring <= 1 ? "downtown" : "city";
	}
	if (b.site == "suburb") return "suburb";
	if (FindZone(b.site)) return b.site;
	if (b.site == "millbrook" || b.site == "motel") return "suburb";  // shared/loot.js LIKE
	if (b.site == "airfield" || b.site == "station") return "military";
	if (b.site == "ironworks") return "city";
	for (const char* wild : {"cabin", "lumber", "farm", "camp", "gas1", "gas2", "orchard", "blackwater", "quarry"})
		if (b.site == wild) return "wild";
	return "city";
}

std::string ZoneAt(double cx, double cz)
{
	return cx >= CityX0 && cz >= CityZ0 && cx < CityX0 + CitySize && cz < CityZ0 + CitySize ? "city" : "wild";
}

double HeightLuck(int f) { return f >= 4 ? std::min(0.9, (f - 3) * 0.035) : 0; }

static const Zone& ZoneOr(const std::string& zone)
{
	const Zone* z = FindZone(zone);
	return z ? *z : *FindZone("city");
}

double FillOf(const std::string& zone, int f) { return std::min(0.85, ZoneOr(zone).fill + std::min(0.15, HeightLuck(f) * 0.3)); }

std::vector<std::pair<LootEntry, double>> Entries(const std::string& table, const std::string& zone, int f)
{
	std::vector<std::pair<LootEntry, double>> out;
	const LootTable* L = FindLootTable(table);
	if (!L) return out;
	const Zone& Z = ZoneOr(zone);
	const double luck = Z.luck + HeightLuck(f), up = f >= 4 ? std::min(1.0, (f - 3) / 10.0) : 0;
	auto add = [&](const LootEntry& e) { out.push_back({e, e.weight * std::pow(1 + luck, TierOf(e.item))}); };
	for (const LootEntry& e : L->entries) add(e);
	for (const LootEntry& e : Z.extra) add(e);
	if (up > 0)
		for (LootEntry e : HighEntries()) { e.weight *= up; add(e); }
	return out;
}

Find Roll(Rng& rng, const std::string& table, const std::string& zone, int f)
{
	const auto list = Entries(table, zone, f);
	Find out;
	if (list.empty()) return out;
	double total = 0;
	for (const auto& p : list) total += p.second;
	double r = rng.Next() * total;
	LootEntry e = list.back().first;
	for (const auto& p : list)
		if ((r -= p.second) <= 0) { e = p.first; break; }
	const ItemDef* def = FindItem(e.item);
	out.item = e.item;
	out.n = std::min(def->stack, rng.Int(e.min, e.max));
	const Zone& Z = ZoneOr(zone);
	if (def->kind == ItemKind::Weapon)
	{
		out.hasMeta = true;
		out.meta.mag = rng.Int(0, def->mag);
		out.meta.cond = rng.Int(Z.condMin, Z.condMax);
	}
	else if (def->kind == ItemKind::Melee) { out.hasMeta = true; out.meta.cond = rng.Int(Z.condMin, Z.condMax); }
	else if (out.item == "schematic") { out.hasMeta = true; out.meta.r = Learnable()[PickIndex(rng, static_cast<int>(Learnable().size()))]; }
	return out;
}

std::optional<Find> SpotRoll(uint32_t seed, int spot, int epoch, const std::string& table, const std::string& zone, int f)
{
	Rng rng(Hash32(seed, static_cast<uint32_t>(spot + 7919), static_cast<uint32_t>(epoch)));
	if (!rng.Chance(FillOf(zone, f))) return std::nullopt;
	return Roll(rng, table, zone, f);
}

double CondOf(const Meta* meta) { return meta && meta->cond ? *meta->cond : 100; }
const char* CondWord(double c) { return c <= 0 ? "Broken" : c < 25 ? "Falling apart" : c < 50 ? "Worn" : c < 80 ? "Used" : "Good"; }
double Worn(double cond, double wear)
{
	const double v = (cond - wear) * 100, f = std::floor(v);
	return std::max(0.0, (v - f >= 0.5 ? f + 1 : f) / 100);
}
double BladeScale(const Stack& held)
{
	const ItemDef* d = held.Empty() ? nullptr : FindItem(held.id);
	return d && d->kind == ItemKind::Melee && CondOf(held.hasMeta ? &held.meta : nullptr) <= 0 ? 0.5 : 1;
}
}
}
