#include "Z1Inventory.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace z1
{
namespace loot
{
Inventory Empty(int n) { return Inventory(static_cast<size_t>(n)); }
bool SlotOk(const Inventory& inv, int i) { return i >= 0 && i < static_cast<int>(inv.size()); }

int Count(const Inventory& inv, const std::string& id)
{
	int n = 0;
	for (const Stack& s : inv)
		if (!s.Empty() && s.id == id) n += s.n;
	return n;
}

double Weight(const Inventory& inv)
{
	double w = 0;
	for (const Stack& s : inv)
		if (!s.Empty())
			if (const ItemDef* d = FindItem(s.id)) w += d->weight * s.n;
	const double v = w * 1000, f = std::floor(v);
	return (v - f >= 0.5 ? f + 1 : f) / 1000;
}

int Add(Inventory& inv, const std::string& id, int n, const Meta* meta, double maxW)
{
	const ItemDef* def = FindItem(id);
	if (!def || n <= 0) return n;
	int left = n;
	if (maxW >= 0)
	{
		const double room = maxW - Weight(inv);
		left = std::min(n, std::max(0, static_cast<int>(std::floor(room / def->weight + 1e-6))));
	}
	const int over = n - left;
	if (!meta && def->stack > 1)
		for (Stack& s : inv)
			if (left && !s.Empty() && s.id == id && !s.hasMeta && s.n < def->stack)
			{
				const int k = std::min(left, def->stack - s.n);
				s.n += k;
				left -= k;
			}
	for (size_t i = 0; i < inv.size() && left; i++)
		if (inv[i].Empty())
		{
			const int k = std::min(left, def->stack);
			Stack s;
			s.id = id;
			s.n = k;
			if (meta) { s.hasMeta = true; s.meta = *meta; }
			else if (def->kind == ItemKind::Weapon) { s.hasMeta = true; s.meta.mag = 0; }
			inv[i] = s;
			left -= k;
		}
	return left + over;
}

bool Take(Inventory& inv, const std::string& id, int n)
{
	if (n <= 0 || Count(inv, id) < n) return false;
	for (int i = static_cast<int>(inv.size()) - 1; i >= 0 && n; i--)
	{
		Stack& s = inv[i];
		if (s.Empty() || s.id != id) continue;
		const int k = std::min(n, s.n);
		s.n -= k;
		n -= k;
		if (!s.n) s = Stack{};
	}
	return true;
}

std::optional<Stack> TakeAt(Inventory& inv, int i, int n)
{
	if (!SlotOk(inv, i) || inv[i].Empty() || n <= 0 || n > inv[i].n) return std::nullopt;
	if (n == inv[i].n)
	{
		Stack s = inv[i];
		inv[i] = Stack{};
		return s;
	}
	inv[i].n -= n;
	Stack part = inv[i];
	part.n = n;
	return part;
}

bool Move(Inventory& inv, int from, int to, int n)
{
	if (!SlotOk(inv, from) || !SlotOk(inv, to) || from == to || inv[from].Empty()) return false;
	const int k = n < 0 ? inv[from].n : n;
	if (k <= 0 || k > inv[from].n) return false;
	if (inv[to].Empty()) { inv[to] = *TakeAt(inv, from, k); return true; }
	Stack& a = inv[from];
	Stack& b = inv[to];
	const ItemDef* def = FindItem(a.id);
	if (b.id == a.id && !a.hasMeta && !b.hasMeta && def && def->stack > 1)
	{
		const int m = std::min(k, def->stack - b.n);
		if (!m) return false;
		b.n += m;
		a.n -= m;
		if (!a.n) a = Stack{};
		return true;
	}
	if (k != a.n) return false;
	std::swap(inv[from], inv[to]);
	return true;
}

int Transfer(Inventory& src, int i, int n, Inventory& dst, double maxW)
{
	if (!SlotOk(src, i) || src[i].Empty() || n <= 0) return 0;
	const Stack s = src[i];
	const int want = std::min(n, s.n), left = Add(dst, s.id, want, s.hasMeta ? &s.meta : nullptr, maxW), done = want - left;
	if (done)
	{
		src[i].n -= done;
		if (!src[i].n) src[i] = Stack{};
	}
	return done;
}

bool Craft(Inventory& inv, const Recipe& recipe, double maxW)
{
	Inventory c = inv;
	for (const Amount& a : recipe.in)
		if (!Take(c, a.item, a.n)) return false;
	if (Add(c, recipe.out.item, recipe.out.n, nullptr, maxW)) return false;
	inv = c;
	return true;
}

/** repeated slots summed; false if any entry is impossible */
static bool Pick(const Inventory& inv, const std::vector<std::pair<int, int>>& list, std::vector<std::pair<int, int>>& out)
{
	for (const auto& [i, n] : list)
	{
		if (!SlotOk(inv, i) || n <= 0) return false;
		auto it = std::find_if(out.begin(), out.end(), [i = i](const auto& e) { return e.first == i; });
		if (it == out.end()) out.push_back({i, n});
		else it->second += n;
	}
	for (const auto& [i, n] : out)
		if (inv[i].Empty() || inv[i].n < n) return false;
	return true;
}

bool Exchange(Inventory& a, const std::vector<std::pair<int, int>>& give, Inventory& b, const std::vector<std::pair<int, int>>& get, double maxA, double maxB)
{
	std::vector<std::pair<int, int>> ga, gb;
	if (!Pick(a, give, ga) || !Pick(b, get, gb)) return false;
	Inventory ca = a, cb = b;
	std::vector<Stack> fromA, fromB;
	for (const auto& [i, n] : ga) fromA.push_back(*TakeAt(ca, i, n));
	for (const auto& [i, n] : gb) fromB.push_back(*TakeAt(cb, i, n));
	for (const Stack& s : fromA)
		if (Add(cb, s.id, s.n, s.hasMeta ? &s.meta : nullptr, maxB)) return false;
	for (const Stack& s : fromB)
		if (Add(ca, s.id, s.n, s.hasMeta ? &s.meta : nullptr, maxA)) return false;
	a = ca;
	b = cb;
	return true;
}

bool Valid(const Inventory& inv)
{
	for (const Stack& s : inv)
	{
		if (s.Empty()) continue;
		const ItemDef* d = FindItem(s.id);
		if (!d || s.n <= 0 || s.n > d->stack) return false;
	}
	return true;
}

int MagOf(const std::string& id, const Meta* meta)
{
	const ItemDef* w = FindItem(id);
	if (!w || !w->mag) return 0;
	const double v = w->mag * (meta && meta->ext ? FindItem("ext_mag")->magX : 1), f = std::floor(v);
	return static_cast<int>(v - f >= 0.5 ? f + 1 : f);
}
}
}
