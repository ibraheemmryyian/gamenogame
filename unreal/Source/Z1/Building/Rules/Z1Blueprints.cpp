#include "Z1Blueprints.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <unordered_set>
#include "../../Loot/Rules/Z1Tables.h"

namespace z1
{
namespace build
{
static int Half(double v) { return static_cast<int>(std::floor(v + 0.5)); } // Math.round

bool Placed(const Buildable& def, const World& w, int x, int z, int node, int rot, Footing& out)
{
	const int n0 = node >= 0 ? node : z * MAP_N + x, fl = w.FloorOf(n0), bi = w.BOf[n0];
	auto at = [&](int cx, int cz)
	{
		if (bi < 0 || fl == 0) return cz * MAP_N + cx;
		const Building& b = w.Buildings[bi];
		return cx < b.Cx || cz < b.Cz || cx >= b.Cx + b.W || cz >= b.Cz + b.D ? -1 : w.BNode(b, fl, cx - b.Cx, cz - b.Cz);
	};
	out = Footing{};
	if (def.place == Place::Open) out.edges.push_back({n0, rot});
	else if (def.place == Place::Edge)
		for (const auto& e : EdgeRun(def, x, z, rot)) out.edges.push_back({at(e[0], e[1]), e[2]});
	else
		for (const auto& c : Footprint(def, x, z, rot)) out.cells.push_back(at(c[0], c[1]));
	for (const auto& e : out.edges)
		if (e.first < 0) return false;
	for (int c : out.cells)
		if (c < 0) return false;
	return true;
}

/** ground-cell coords -> node on the same storey as the player */
static int SameFloor(const World& w, int x, int z, int playerNode)
{
	const int bi = w.BOf[playerNode], fl = w.FloorOf(playerNode);
	if (fl > 0 && bi >= 0)
	{
		const Building& b = w.Buildings[bi];
		if (x >= b.Cx && z >= b.Cz && x < b.Cx + b.W && z < b.Cz + b.D) return w.BNode(b, fl, x - b.Cx, z - b.Cz);
	}
	return z * MAP_N + x;
}

int RotFromYaw(double yaw)
{
	const double s = std::sin(yaw), c = std::cos(yaw);
	return std::fabs(s) > std::fabs(c) ? (s > 0 ? 1 : 3) : (c > 0 ? 2 : 0);
}

std::optional<Spot> Snap(const Buildable& def, const World& w, double px, double pz, int rot, int playerNode)
{
	const double cx = px + MAP_HALF, cz = pz + MAP_HALF;
	if (def.place == Place::Cell)
	{
		const int wide = rot & 1 ? def.d : def.w, deep = rot & 1 ? def.w : def.d, x = Half(cx - wide / 2.0), z = Half(cz - deep / 2.0);
		return Spot{x, z, SameFloor(w, x, z, playerNode), rot};
	}
	if (def.place == Place::Edge)
	{
		const int x = rot & 1 ? Half(cx) - (rot == 1 ? 1 : 0) : Half(cx - def.len / 2.0);
		const int z = rot & 1 ? Half(cz - def.len / 2.0) : Half(cz) - (rot == 2 ? 1 : 0);
		return Spot{x, z, SameFloor(w, x, z, playerNode), rot};
	}
	// openings: walk out from the player's node over passable or openable edges, take the opening closest to the point
	std::optional<Spot> best;
	double bd = 1.6;
	std::unordered_set<int> seen{playerNode};
	std::deque<std::pair<int, int>> q{{playerNode, 0}};
	while (!q.empty())
	{
		const auto [n, g] = q.front();
		q.pop_front();
		for (int d = 0; d < 4; d++)
		{
			const int k = w.EdgeKind(n, d);
			if (k == Edge::DOOR || k == Edge::DOOR_OPEN || k == Edge::WINDOW || k == Edge::WINDOW_BROKEN)
			{
				const double dist = Hypot(w.CellX(n) + 0.5 - MAP_HALF + DIR_X[d] * 0.5 - px, w.CellZ(n) + 0.5 - MAP_HALF + DIR_Z[d] * 0.5 - pz);
				if (dist < bd) { bd = dist; best = Spot{w.CellX(n), w.CellZ(n), n, d}; }
			}
			const int m = w.Neighbor(n, d);
			if (g < BuildReach && m >= 0 && !seen.count(m) && (k == Edge::OPEN || k == Edge::DOORWAY || k == Edge::DOOR_OPEN))
			{
				seen.insert(m);
				q.push_back({m, g + 1});
			}
		}
	}
	return best;
}

static long long EdgeKey(const World& w, int n, int d)
{
	const long long a = static_cast<long long>(n) * 4 + d;
	const int m = w.Neighbor(n, d);
	if (m < 0 || (n >= MAP_N * MAP_N && m < MAP_N * MAP_N)) return a;
	return std::min(a, static_cast<long long>(m) * 4 + (d + 2) % 4);
}

const char* WhyNot(const Buildable& def, const World& w, const Structs& structs, const std::optional<Spot>& p, const Builder* player)
{
	if (!p) return "Look at a door or window";
	if (def.place == Place::Open)
	{
		for (const Struct& s : structs)
		{
			const Buildable* d = Find(s.def);
			if (d && d->place == Place::Open && ((s.node == p->node && s.rot == p->rot) || (w.Neighbor(p->node, p->rot) == s.node && (s.rot + 2) % 4 == p->rot))) return "Already boarded up";
		}
		return nullptr;
	}
	auto inMap = [&](int n) { const int x = w.CellX(n), z = w.CellZ(n); return x >= 2 && z >= 2 && x <= MAP_N - 3 && z <= MAP_N - 3; };
	if (p->x < 2 || p->z < 2 || p->x > MAP_N - 5 || p->z > MAP_N - 5) return "Too close to the edge of the valley";
	Footing g;
	if (!Placed(def, w, p->x, p->z, p->node, p->rot, g)) return "There is no floor there";
	std::vector<int> nodes = g.cells;
	if (def.place != Place::Cell)
		for (const auto& e : g.edges) nodes.push_back(e.first);
	double lo = 1e9, hi = -1e9;
	for (int n : nodes)
	{
		if (!inMap(n)) return "Too close to the edge of the valley";
		if (w.Flags[n] & Nf::WATER) return "The ground is under water";
		if (w.Flags[n] & (Nf::RAMP | Nf::HOLE)) return "Not on the stairs";
		const double y = w.NodeY(n, w.CellX(n) + 0.5 - MAP_HALF, w.CellZ(n) + 0.5 - MAP_HALF);
		lo = std::min(lo, y);
		hi = std::max(hi, y);
	}
	if (def.place == Place::Edge)
	{
		std::unordered_set<long long> used;
		for (const Struct& s : structs)
		{
			const Buildable* sd = Find(s.def);
			Footing o;
			if (sd && sd->place != Place::Cell && Placed(*sd, w, s.x, s.z, s.node, s.rot, o))
				for (const auto& e : o.edges) used.insert(EdgeKey(w, e.first, e.second));
		}
		for (const auto& [n, d] : g.edges)
		{
			if (used.count(EdgeKey(w, n, d))) return "Something is already here";
			if (w.EdgeKind(n, d) != Edge::OPEN) return "A wall is there already";
			if (player && player->node == n && std::fabs(d & 1 ? player->x - (w.CellX(n) + 0.5 - MAP_HALF) - DIR_X[d] * 0.5 : player->z - (w.CellZ(n) + 0.5 - MAP_HALF) - DIR_Z[d] * 0.5) < 0.3) return "You are standing here";
		}
	}
	else
	{
		std::unordered_set<int> used;
		for (const Struct& s : structs)
		{
			const Buildable* sd = Find(s.def);
			Footing o;
			if (sd && sd->place == Place::Cell && Placed(*sd, w, s.x, s.z, s.node, s.rot, o)) used.insert(o.cells.begin(), o.cells.end());
		}
		for (int n : g.cells)
		{
			if (w.Flags[n] & Nf::BLOCKED) return w.TreeAt.count(n) ? "A tree is in the way" : "Something is in the way";
			if (used.count(n)) return "Something is already here";
			if (def.blocks && player && std::fabs(player->x - (w.CellX(n) + 0.5 - MAP_HALF)) < 0.82 && std::fabs(player->z - (w.CellZ(n) + 0.5 - MAP_HALF)) < 0.82) return "You are standing here";
			for (int d = 0; d < 4; d++)
				if (std::find(g.cells.begin(), g.cells.end(), w.Neighbor(n, d)) != g.cells.end() && w.EdgeKind(n, d) != Edge::OPEN) return "A wall is in the way";
		}
	}
	return hi - lo > 1.4 ? "The ground is too steep" : nullptr;
}

std::optional<Ghost> Aim(const Buildable& def, const World& w, const Structs& structs, double aimX, double aimZ, int turn, const Builder& player)
{
	const double dx = aimX - player.x, dz = aimZ - player.z, d = Hypot(dx, dz), k = d > BuildReach ? BuildReach / d : 1;
	const int rot = (RotFromYaw(player.yaw) + turn) % 4;
	const auto at = Snap(def, w, player.x + dx * k, player.z + dz * k, rot, player.node);
	if (!at) return std::nullopt;
	return Ghost{*at, WhyNot(def, w, structs, at, &player)};
}

Centre CentreOf(const Struct& s, const World& w)
{
	const Buildable* d = Find(s.def);
	if (!d) return {};
	if (d->place == Place::Cell)
	{
		const int wide = s.rot & 1 ? d->d : d->w, deep = s.rot & 1 ? d->w : d->d;
		return {s.x + wide / 2.0 - MAP_HALF, s.y, s.z + deep / 2.0 - MAP_HALF};
	}
	if (d->place == Place::Open) return {w.CellX(s.node) + 0.5 - MAP_HALF + DIR_X[s.rot] * 0.5, s.y, w.CellZ(s.node) + 0.5 - MAP_HALF + DIR_Z[s.rot] * 0.5};
	const double along = d->len / 2.0;
	const double x = s.rot & 1 ? s.x + (s.rot == 1 ? 1 : 0) : s.x + along, z = s.rot & 1 ? s.z + along : s.z + (s.rot == 2 ? 1 : 0);
	return {x - MAP_HALF, s.y, z - MAP_HALF};
}

static int Of(const std::vector<std::pair<std::string, int>>& list, const char* id)
{
	int n = 0;
	for (const auto& [k, v] : list)
		if (k == id) n += v;
	return n;
}

const char* NextMaterial(const Buildable& def, const std::vector<std::pair<std::string, int>>& got, const std::vector<std::pair<std::string, int>>& carried)
{
	for (const Cost& c : def.cost)
		if (Of(got, c.item) < c.n && Of(carried, c.item) > 0) return c.item;
	return nullptr;
}

std::vector<CostLine> CostLines(const Buildable& def, const std::vector<std::pair<std::string, int>>& carried)
{
	std::vector<CostLine> out;
	for (const Cost& c : def.cost)
	{
		const loot::ItemDef* item = loot::FindItem(c.item);
		const int have = Of(carried, c.item);
		out.push_back({c.item, item ? item->name : c.item, c.n, have, have >= c.n});
	}
	return out;
}

BuildNoise NoiseOf(const Buildable& def) { return {Units(def), def.noise}; }

Action StructAction(const Struct& s, const Buildable& def, bool standingOnIt)
{
	Action a;
	a.name = def.name;
	const std::string id = def.id;
	const bool hand = id == "campfire" || id == "bed" || id == "tin_alarm" || id == "spikes"; // no hammer needed
	const std::string hammer = std::to_string(NoiseRadius("hammer"));
	if (!s.Built())
	{
		a.name += " (plan)";
		a.verb = hand ? "Put together" : "Hammer in";
		a.act = "hammer";
		a.repeat = 0.45;
		a.detail = std::to_string(s.done) + " of " + std::to_string(s.need) + " pieces in place. " + (hand ? std::string("Quiet work") : "Each blow carries " + hammer + " m");
		return a;
	}
	const std::string hurt = s.hp < def.hp * 0.98 ? std::to_string(std::max(1, Half(s.hp / def.hp * 100))) + "% intact" : "";
	const std::string carries = def.noise ? std::to_string(NoiseRadius(def.noise)) : "";
	if (def.trap) { a.verb = s.on ? "" : "Set again"; a.detail = std::string(s.on ? "Set. It drops on the dead that walk under it" : "Sprung") + (hurt.empty() ? std::string() : ". " + hurt); }
	else if (def.logs) { a.verb = "Stack or take"; a.detail = std::to_string(s.logs) + " of " + std::to_string(def.logs) + " logs" + (hurt.empty() ? std::string() : ". " + hurt); }
	else if (def.store) { a.verb = "Open"; a.detail = hurt; }
	else if (def.gate) { a.verb = s.open ? "Close" : "Open"; a.detail = hurt; }
	else if (def.climb) { a.verb = standingOnIt ? "Climb down" : "Climb"; a.detail = hurt; }
	else if (def.power)
	{
		a.verb = s.on ? "Shut off" : "Start";
		a.detail = (s.fuel > 0 ? "Fuel for " + std::to_string(std::max(1, Half(s.fuel / 60))) + " min" : std::string("Out of fuel")) + ". Running, it carries " + carries + " m";
	}
	else if (def.dries)
	{
		a.verb = s.stock ? "Take down and hang more" : "Hang meat";
		a.detail = s.stock ? std::to_string(s.stock) + " dried" + (s.queue ? ", " + std::to_string(s.queue) + " drying" : "") : s.queue ? std::to_string(s.queue) + " drying" : "Raw meat dries into jerky";
	}
	else if (def.convertsFrom) { a.verb = "Feed and empty"; a.detail = std::string(s.on ? (s.queue ? "Cutting" : "Ready") : "No power") + ". Cutting carries " + carries + " m"; }
	else if (def.needs) a.detail = s.on ? "Powered" : "No power. It needs a running generator within 30 m";
	else if (def.cook || (def.light > 0 && !def.needs)) { a.verb = s.on ? "Put out" : "Light"; a.detail = hurt; }
	else if (def.grows || def.gives)
	{
		a.verb = s.stock ? (def.grows ? "Dig up" : "Collect") : "";
		a.detail = s.stock ? std::to_string(s.stock) + " ready" : def.grows ? "Still growing" : "Waiting for rain";
	}
	else if (def.bench) { a.verb = "Work at"; a.act = "bench"; a.detail = hurt; }
	else if (def.spawn) a.detail = "You can wake up here if you die";
	else a.detail = hurt.empty() ? "Undamaged" : hurt;
	return a;
}

const Struct* StructLayer::Find(int id) const
{
	for (const Struct& s : Structs_)
		if (s.id == id) return &s;
	return nullptr;
}

long long StructLayer::Key(int node, int dir) const
{
	const long long a = static_cast<long long>(node) * 4 + dir;
	if (World_.Links.count(static_cast<int32_t>(a))) return a;
	return EdgeKey(World_, node, dir);
}

void StructLayer::SetEdge(int node, int dir, int kind)
{
	const auto o = Over_.find(Key(node, dir));
	if (o != Over_.end())
	{ // a structure covers this edge: remember what is underneath, keep the structure (gates may toggle)
		const Struct* s = Find(o->second.id);
		const Buildable* d = s ? build::Find(s->def) : nullptr;
		if (kind != Edge::STRUCT && !(d && d->gate && kind == Edge::DOOR_OPEN)) o->second.base = kind;
		return;
	}
	World_.SetEdge(node, dir, kind);
}

void StructLayer::UnderEdge(int node, int dir, int kind)
{
	const auto o = Over_.find(Key(node, dir));
	if (o != Over_.end() && kind != Edge::STRUCT) o->second.base = kind;
}

void StructLayer::Recover(int node, int dir)
{
	const auto o = Over_.find(Key(node, dir));
	if (o == Over_.end()) return;
	const Struct* s = Find(o->second.id);
	const Buildable* d = s ? build::Find(s->def) : nullptr;
	World_.SetEdge(node, dir, d && d->gate && s->open ? Edge::DOOR_OPEN : Edge::STRUCT);
}

void StructLayer::ListDecks()
{
	World_.Decks.clear();
	for (const Struct& s : Structs_)
	{
		const Buildable* d = build::Find(s.def);
		if (!d || d->deckY == 0 || !s.Built()) continue;
		World_.Decks.push_back({s.id, s.x, s.z, s.rot & 1 ? d->d : d->w, s.rot & 1 ? d->w : d->d, s.y + d->deckY});
	}
}

void StructLayer::Set(const Struct& s)
{
	Undo(s.id);
	const auto it = std::find_if(Structs_.begin(), Structs_.end(), [&](const Struct& q) { return q.id == s.id; });
	if (it == Structs_.end()) Structs_.push_back(s);
	else *it = s;
	ListDecks();
	const Buildable* def = build::Find(s.def);
	if (!def || !s.Built()) return;
	Footing g;
	if (!Placed(*def, World_, s.x, s.z, s.node, s.rot, g)) return;
	for (const auto& [n, d] : g.edges)
	{
		const long long key = Key(n, d);
		if (!Over_.count(key)) Over_[key] = {s.id, World_.EdgeKind(n, d), n, d};
		World_.SetEdge(n, d, def->gate && s.open ? Edge::DOOR_OPEN : Edge::STRUCT);
	}
	if (def->blocks)
		for (int c : g.cells)
		{
			if (!Cells_.count(c)) Cells_[c] = {s.id, (World_.Flags[c] & Nf::BLOCKED) != 0};
			World_.Flags[c] |= Nf::BLOCKED;
		}
}

void StructLayer::Remove(int id)
{
	Undo(id);
	Structs_.erase(std::remove_if(Structs_.begin(), Structs_.end(), [id](const Struct& s) { return s.id == id; }), Structs_.end());
	ListDecks();
}

void StructLayer::Undo(int id)
{
	for (auto it = Over_.begin(); it != Over_.end();)
	{
		if (it->second.id != id) { ++it; continue; }
		const Over o = it->second;
		it = Over_.erase(it);
		World_.SetEdge(o.node, o.dir, o.base);
	}
	for (auto it = Cells_.begin(); it != Cells_.end();)
	{
		if (it->second.id != id) { ++it; continue; }
		if (!it->second.was) World_.Flags[it->first] &= static_cast<uint8_t>(~Nf::BLOCKED);
		it = Cells_.erase(it);
	}
}
}
}
