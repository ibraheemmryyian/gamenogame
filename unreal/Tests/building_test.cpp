// Replays timber.trace (recorded from shared/timber.js) through the C++ port and reports every difference.
// usage: unreal/Tests/run.sh
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "Z1Timber.h"

using namespace z1;
using namespace z1::timber;

static int Fails = 0, Checks = 0, LineNo = 0;
static std::map<std::string, int> FailKinds;
static std::string Line;

static void Expect(bool ok, const std::string& kind, const std::string& what)
{
	Checks++;
	if (ok) return;
	Fails++;
	if (++FailKinds[kind] <= 4) std::printf("FAIL line %d [%s] %s\n  trace: %.300s\n", LineNo, kind.c_str(), what.c_str(), Line.c_str());
}
static bool Near(double a, double b, double tol = 1e-6) { return std::fabs(a - b) <= tol || (std::isinf(a) && std::isinf(b)); }

struct In
{
	std::istringstream s;
	explicit In(const std::string& l) : s(l) {}
	std::string word() { std::string w; s >> w; return w; }
	double num() { const std::string w = word(); return w == "Infinity" ? INFINITY : std::stod(w); }
	int i() { return static_cast<int>(num()); }
	Vec3 v() { const double x = num(), y = num(), z = num(); return {x, y, z}; }
};
static std::string Unesc(std::string s) { for (char& c : s) if (c == '~') c = ' '; return s; }
static Piece ReadPiece(In& in)
{
	Piece p;
	p.k = WoodFromName(in.word());
	p.q = in.i();
	p.a = in.v(); p.b = in.v();
	p.hasU = in.i() != 0; p.u = in.v();
	p.sp = in.i() != 0;
	p.h = in.num();
	p.open = in.i() != 0;
	return p;
}
static void Same(const Piece& a, const Piece& b, const std::string& kind)
{
	Expect(a.k == b.k && a.q == b.q, kind, "wood/length differs");
	Expect(Near(a.a.x, b.a.x) && Near(a.a.y, b.a.y) && Near(a.a.z, b.a.z) && Near(a.b.x, b.b.x) && Near(a.b.y, b.b.y) && Near(a.b.z, b.b.z), kind,
		"ends differ: got " + std::to_string(a.a.x) + "," + std::to_string(a.a.y) + "," + std::to_string(a.a.z) + " / " + std::to_string(a.b.x) + "," + std::to_string(a.b.y) + "," + std::to_string(a.b.z));
	Expect(a.hasU == b.hasU && (!a.hasU || (Near(a.u.x, b.u.x) && Near(a.u.y, b.u.y) && Near(a.u.z, b.u.z))), kind, "flat side differs");
	Expect(a.sp == b.sp && Near(a.h, b.h), kind, "sharpened/height differs");
}

static std::vector<uint8_t> ReadBin(const std::string& path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}
/** the map as rules_test.cpp loads it, from tools/unreal-fixtures.mjs */
static bool LoadWorld(World& w, const std::string& dir)
{
	const auto h = ReadBin(dir + "/height.bin");
	w.Height.assign(reinterpret_cast<const float*>(h.data()), reinterpret_cast<const float*>(h.data() + h.size()));
	{ std::ifstream f(dir + "/buildings.txt"); Building b; while (f >> b.Id >> b.Type >> b.Cx >> b.Cz >> b.W >> b.D >> b.Floors >> b.BaseY >> b.NodeBase) w.Buildings.push_back(b); }
	{ std::ifstream f(dir + "/trees.txt"); Tree t; while (f >> t.Id >> t.X >> t.Y >> t.Z >> t.S) w.Trees.push_back(t); }
	{ std::ifstream f(dir + "/links.txt"); int32_t k, v; while (f >> k >> v) w.Links[k] = v; }
	const auto nav = ReadBin(dir + "/nav.bin");
	w.NodeCount = static_cast<int32_t>(nav.size() / 9);
	const bool ok = w.LoadNav(nav.data(), nav.size());
	w.IndexTrees();
	return ok;
}

int main(int argc, char** argv)
{
	if (argc < 2) { std::puts("usage: building_test <fixture dir>"); return 2; }
	const std::string dir = argv[1];
	// this test's own answers come from its own script, next to the shared ones
	const std::string root = std::string(__FILE__).substr(0, std::string(__FILE__).rfind("unreal/Tests/"));
	const std::string make = "node \"" + root + "tools/unreal-fixtures-building.mjs\" \"" + dir + "\"";
	if (std::system(make.c_str()) != 0) { std::puts("FAIL building fixtures"); return 1; }
	World world;
	if (!LoadWorld(world, dir)) { std::puts("FAIL world fixtures"); return 1; }
	Timber T(world);
	{ std::ifstream f(dir + "/haven.txt"); KeepClear k; f >> k.x >> k.z >> k.r; T.SetKeepClear(k); }
	std::ifstream file(dir + "/timber.trace");
	std::optional<Plan> plan;
	int looks = 0, scenes = 0;
	std::vector<Piece> plans;
	while (std::getline(file, Line))
	{
		LineNo++;
		In in(Line);
		const std::string op = in.word();
		if (op == "scene") { scenes++; continue; }
		if (op == "clear") { T.Clear(); plans.clear(); continue; }
		if (op == "mark") { const int id = in.i(); Piece p = ReadPiece(in); p.id = id; plans.push_back(p); continue; }
		if (op == "unmark") { const int id = in.i(); std::erase_if(plans, [id](const Piece& p) { return p.id == id; }); continue; }
		if (op == "marked")
		{
			const int id = in.i(), mark = in.i();
			Expect(plan && plan->plan == id && plan->mark == (mark != 0), "marked", "plan " + std::to_string(plan ? plan->plan : -1) + " wanted " + std::to_string(id));
			continue;
		}
		if (op == "look" || op == "planned")
		{
			Look l;
			if (op == "planned") l.plans = &plans;
			l.held.k = WoodFromName(in.word()); l.held.q = in.i(); l.held.n = in.i(); l.held.sp = in.i() != 0;
			l.mode = in.word() == "stand" ? LayMode::Stand : LayMode::Lay;
			l.o = in.v(); l.d = in.v(); l.yaw = in.num(); l.turn = in.num();
			const bool feet = in.i() != 0;
			const Vec3 f = in.v();
			if (feet) l.feet = Body{f.x, f.y, f.z};
			plan = T.Propose(l);
			looks++;
			continue;
		}
		if (op == "nothing") { Expect(!plan, "propose", "offered something where the server's rules offer nothing"); continue; }
		if (op == "gives")
		{
			const std::string label = Unesc(in.word()), why = Unesc(in.word());
			const double cost = in.num();
			const Piece want = ReadPiece(in);
			Expect(static_cast<bool>(plan), "propose", "offered nothing, wanted " + label);
			if (!plan) continue;
			Expect(plan->label == label, "label", "got " + plan->label + " wanted " + label);
			Expect(std::string(plan->why ? plan->why : "-") == why, "why", std::string("got ") + (plan->why ? plan->why : "-") + " wanted " + why);
			Expect(Near(plan->cost, cost, 1e-5), "cost", "got " + std::to_string(plan->cost) + " wanted " + std::to_string(cost));
			Same(plan->piece, want, "piece");
			continue;
		}
		if (op == "add")
		{
			const int id = in.i();
			const double hp = in.num();
			Piece p = ReadPiece(in);
			p.id = id; p.hp = hp;
			const std::vector<int> changed = T.Insert(p);
			const int n = in.i();
			std::vector<int> want;
			for (int i = 0; i < n; i++) want.push_back(in.i());
			Expect(changed == want, "add", "nav cells changed differ: got " + std::to_string(changed.size()) + " wanted " + std::to_string(n));
			continue;
		}
		if (op == "piece")
		{
			const int id = in.i();
			const Piece* p = T.Find(id);
			Expect(p != nullptr, "support", "missing piece");
			if (!p) continue;
			const int earth = in.i(), peg = in.i();
			Expect((p->earth.type == Earth::Planted ? 1 : p->earth.type == Earth::Span ? 2 : 0) == earth, "earth", "footing differs");
			Expect((p->peg ? 1 : 0) == peg, "peg", "pegging differs");
			std::vector<int> on, under;
			for (int i = 0, n = in.i(); i < n; i++) on.push_back(in.i());
			for (int i = 0, n = in.i(); i < n; i++) under.push_back(in.i());
			std::vector<int> got;
			for (const auto& e : p->on) got.push_back(e.first);
			std::sort(on.begin(), on.end()); std::sort(got.begin(), got.end());
			std::vector<int> gu = p->under;
			std::sort(gu.begin(), gu.end()); std::sort(under.begin(), under.end());
			Expect(on == got && under == gu, "contacts", "what rests on what differs");
			continue;
		}
		if (op == "edge")
		{
			const int c = in.i(), d = in.i(), kind = in.i(), has = in.i();
			Expect(world.EdgeKind(c, d) == kind, "edge", "map edge: got " + std::to_string(world.EdgeKind(c, d)) + " wanted " + std::to_string(kind));
			const OwnedEdge* e = T.OwnedAt(c, d);
			Expect((e != nullptr) == (has != 0), "owned", "timber ownership differs");
			if (!e || !has) continue;
			const int ek = in.i(), orig = in.i();
			const double g = in.num(), h = in.num();
			Expect(e->kind == ek && e->orig == orig && Near(e->g, g) && Near(e->h, h), "owned", "kind/height differs");
			const int nw = in.i();
			Expect(static_cast<int>(e->wall.size()) == nw, "wall", "wall parts differ");
			for (int i = 0; i < nw; i++)
			{
				const double y0 = in.num(), y1 = in.num();
				std::vector<int> ids;
				for (int k = 0, n = in.i(); k < n; k++) ids.push_back(in.i());
				if (i < static_cast<int>(e->wall.size())) Expect(Near(e->wall[i].y0, y0) && Near(e->wall[i].y1, y1) && e->wall[i].ids == ids, "wall", "wall part differs");
			}
			const int ns = in.i();
			Expect(static_cast<int>(e->segs.size()) == ns, "segs", "wall segments differ");
			for (int i = 0; i < ns; i++)
				for (int k = 0; k < 4; k++)
				{
					const double v = in.num();
					if (i < static_cast<int>(e->segs.size())) Expect(Near(e->segs[i][k], v), "segs", "wall segment differs");
				}
			const int target = in.i();
			const double hp = in.num(), reach = in.num();
			const Piece* t = T.Target(c, d);
			Expect((t ? t->id : 0) == target, "target", "what the dead hit differs");
			Expect(Near(T.EdgeHp(c, d), hp), "target", "edge hp differs");
			Expect(Near(std::min(99.0, T.ReachTo(c, d, world.WorldX(c) + 0.2, world.WorldZ(c) - 0.1)), reach), "reach", "reach differs");
			continue;
		}
		if (op == "hold")
		{
			const int c = in.i();
			double x = in.num(), z = in.num();
			const double r = in.num(), wx = in.num(), wz = in.num();
			T.HoldDead(c, x, z, r);
			Expect(Near(x, wx) && Near(z, wz), "hold", "held body differs");
			continue;
		}
		if (op == "hit")
		{
			const Vec3 a = in.v(), b = in.v();
			const int id = in.i();
			const double f = in.num(), s = in.num();
			const auto h = T.Hit(a, b);
			Expect((h ? h->id : 0) == id && (!h || (Near(h->f, f) && Near(h->s, s))), "ray", "ray hit differs");
			continue;
		}
		if (op == "surface")
		{
			const double x = in.num(), z = in.num(), max = in.num(), y = in.num();
			const int id = in.i();
			const double got = T.Surface(x, z, max);
			Expect(y < -1e17 ? std::isinf(got) : Near(got, y), "surface", "standing height differs");
			Expect((T.Stood() ? T.Stood()->id : 0) == id, "surface", "stood-on piece differs");
			continue;
		}
		if (op == "push")
		{
			double x = in.num(), z = in.num();
			const bool crouch = in.i() != 0;
			const double r = in.num(), y = in.num();
			const bool lenient = in.i() != 0, moved = in.i() != 0;
			const double wx = in.num(), wz = in.num();
			const bool got = T.Push(x, z, crouch, r, y, lenient);
			Expect(got == moved && Near(x, wx) && Near(z, wz), "push", "body push differs");
			continue;
		}
		if (op == "between")
		{
			const Vec3 a = in.v(), b = in.v();
			const int id = in.i();
			const Piece* p = T.Between(a, b);
			Expect((p ? p->id : 0) == id, "between", "wood between differs");
			continue;
		}
		if (op == "nodefor")
		{
			const Vec3 a = in.v();
			const int node = in.i(), want = in.i();
			Expect(T.NodeFor(a.x, a.y, a.z, node) == want, "nodefor", "cell for the dead differs");
			continue;
		}
		if (op == "cutat")
		{
			const int id = in.i();
			const double s = in.num();
			const std::string m = in.word();
			const int at = in.i(), blows = in.i();
			const Cut c = CutAt(*T.Find(id), s);
			const std::string got = c.m ? CutName(c.m) : "-";
			Expect(got == m && c.at == at && c.blows == blows, "cutat", "got " + got + " wanted " + m);
			continue;
		}
		if (op == "cutpiece")
		{
			const int id = in.i();
			const std::string m = in.word();
			const int at = in.i(), n = in.i();
			const std::vector<Piece> parts = CutPiece(*T.Find(id), m == "cross" ? 'c' : m == "split" ? 's' : 'k', at);
			Expect(static_cast<int>(parts.size()) == n, "cutpiece", "number of parts differs");
			for (int i = 0; i < n && i < static_cast<int>(parts.size()); i++) Same(parts[i], ReadPiece(in), "cutpiece");
			continue;
		}
		if (op == "opening")
		{
			const int id = in.i();
			const std::string kind = in.word();
			const int has = in.i();
			const auto o = OpeningAt(T, *T.Find(id), T.Find(id)->q * 0.4, kind == "door");
			Expect(static_cast<bool>(o) == (has != 0), "opening", "doorway/window cut availability differs");
			if (!o || !has) continue;
			const int n = in.i();
			Expect(static_cast<int>(o->list.size()) == n, "opening", "courses differ");
			for (int i = 0; i < n; i++)
			{
				const int pid = in.i(), from = in.i(), to = in.i();
				if (i < static_cast<int>(o->list.size())) Expect(o->list[i].p->id == pid && o->list[i].from == from && o->list[i].to == to, "opening", "course differs");
			}
			const int tall = in.i();
			const Vec3 c = in.v();
			const double h = in.num(), y0 = in.num(), y1 = in.num();
			Expect(o->tall == tall && Near(o->c.x, c.x) && Near(o->c.z, c.z) && Near(o->h, h) && Near(o->y0, y0) && Near(o->y1, y1), "opening", "opening box differs");
			continue;
		}
		if (op == "cutout")
		{
			const int id = in.i(), from = in.i(), to = in.i(), n = in.i();
			const CutOutResult r = CutOut(*T.Find(id), from, to);
			Expect(n == 3, "cutout", "parts differ");
			Same(r.keep[0], ReadPiece(in), "cutout");
			Same(r.keep[1], ReadPiece(in), "cutout");
			Same(r.out, ReadPiece(in), "cutout");
			continue;
		}
		if (op == "braced")
		{
			const int id = in.i(), braced = in.i(), n = in.i();
			std::vector<int> want, got;
			for (int i = 0; i < n; i++) want.push_back(in.i());
			Piece* p = T.Find(id);
			for (const Piece* q : T.Feet(*p)) got.push_back(q->id);
			std::sort(want.begin(), want.end()); std::sort(got.begin(), got.end());
			Expect((T.Braced(*p) ? 1 : 0) == braced && got == want, "feet", "bracing/feet differ");
			continue;
		}
		if (op == "remove")
		{
			const int id = in.i(), n = in.i();
			std::vector<int> want;
			for (int i = 0; i < n; i++) want.push_back(in.i());
			Expect(T.Remove(id) == want, "remove", "nav cells changed differ");
			continue;
		}
		if (op == "settle")
		{
			std::vector<int> under, deps, fell, present;
			for (int i = 0, n = in.i(); i < n; i++) under.push_back(in.i());
			for (int i = 0, n = in.i(); i < n; i++) deps.push_back(in.i());
			for (int i = 0, n = in.i(); i < n; i++) fell.push_back(in.i());
			std::vector<int> gd = T.Dependents(under);
			for (int id : under)
				if (T.Find(id)) present.push_back(id);
			std::vector<int> gf = T.Settle(present);
			std::sort(gd.begin(), gd.end()); std::sort(deps.begin(), deps.end());
			std::sort(gf.begin(), gf.end()); std::sort(fell.begin(), fell.end());
			Expect(gd == deps, "settle", "dependents differ");
			Expect(gf == fell, "settle", "what falls differs");
			continue;
		}
		Expect(false, "trace", "unknown line " + op);
	}
	std::printf("timber: %d scenes, %d looks, %d checks, %d failed\n", scenes, looks, Checks, Fails);
	for (const auto& [k, n] : FailKinds) std::printf("  %s: %d\n", k.c_str(), n);
	return Fails ? 1 : 0;
}
