// Replays blueprints.trace (recorded from client/src/build.js and structAction) through the C++ rules.
// usage: unreal/Tests/run.sh
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "Z1Blueprints.h"
#include "Z1RulesWorld.h"

using namespace z1;
using namespace z1::build;

static std::vector<std::string> Split(const std::string& s, char by)
{
	std::vector<std::string> out;
	size_t a = 0;
	for (;;)
	{
		const size_t b = s.find(by, a);
		out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
		if (b == std::string::npos) return out;
		a = b + 1;
	}
}
static double D(const std::string& s) { return std::stod(s); }
static int I(const std::string& s) { return static_cast<int>(D(s)); }
static std::vector<std::string> Words(const std::string& s) { return s == "-" || s.empty() ? std::vector<std::string>{} : Split(s, ','); }

static std::string Fixed(double v, int places)
{
	char b[40];
	std::snprintf(b, sizeof b, "%.*f", places, v);
	return b;
}
static std::string Join(const std::vector<std::string>& v, const char* by)
{
	std::string out;
	for (size_t i = 0; i < v.size(); i++) out += (i ? by : "") + v[i];
	return out;
}

/** the same text, or the same but for the last digit of a number */
static bool Same(const std::string& a, const std::string& b)
{
	if (a == b) return true;
	const char* x = a.c_str();
	const char* y = b.c_str();
	while (*x && *y)
	{
		const bool nx = (*x >= '0' && *x <= '9') || (*x == '-' && x[1] >= '0' && x[1] <= '9');
		const bool ny = (*y >= '0' && *y <= '9') || (*y == '-' && y[1] >= '0' && y[1] <= '9');
		if (nx && ny)
		{
			char *ex, *ey;
			const double p = std::strtod(x, &ex), q = std::strtod(y, &ey);
			if (std::fabs(p - q) > 2e-6) return false;
			x = ex;
			y = ey;
		}
		else if (*x++ != *y++) return false;
	}
	return !*x && !*y;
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

/** what the map says around a structure after a change */
static std::string Around(const World& w, const Struct& s)
{
	const Buildable* def = build::Find(s.def);
	Footing g;
	std::vector<std::string> seen;
	if (def && Placed(*def, w, s.x, s.z, s.node, s.rot, g))
	{
		for (const auto& [n, d] : g.edges)
		{
			const int m = w.Neighbor(n, d);
			seen.push_back(std::to_string(w.EdgeKind(n, d)) + "/" + (m >= 0 ? std::to_string(w.EdgeKind(m, (d + 2) % 4)) : "-"));
		}
		for (int c : g.cells) seen.push_back(w.Flags[c] & Nf::BLOCKED ? "B" : ".");
	}
	return Join(seen, " ");
}
static Struct ReadStruct(const std::string& text)
{
	const auto p = Split(text, ',');
	Struct s;
	s.id = I(p[0]); s.def = p[1]; s.x = I(p[2]); s.z = I(p[3]); s.node = I(p[4]); s.rot = I(p[5]); s.y = D(p[6]); s.done = I(p[7]); s.need = I(p[8]); s.open = p[9] == "1";
	return s;
}
static std::vector<std::pair<std::string, int>> Carried(const std::string& text)
{
	std::vector<std::pair<std::string, int>> out;
	for (const auto& e : Words(text)) { const auto p = Split(e, ':'); out.push_back({p[0], I(p[1])}); }
	return out;
}

int main(int argc, char** argv)
{
	if (argc < 2) { std::puts("usage: blueprints_test <fixture dir>"); return 2; }
	const std::string dir = argv[1];
	const std::string root = std::string(__FILE__).substr(0, std::string(__FILE__).rfind("unreal/Tests/"));
	const std::string make = "node \"" + root + "tools/unreal-fixtures-blueprints.mjs\" \"" + dir + "\"";
	if (std::system(make.c_str()) != 0) { std::puts("FAIL blueprint fixtures"); return 1; }
	World world;
	if (!LoadWorld(world, dir)) { std::puts("FAIL world fixtures"); return 1; }
	auto layer = std::make_unique<StructLayer>(world);
	std::ifstream file(dir + "/blueprints.trace");
	std::string line;
	long checks = 0, fails = 0, lineNo = 0;
	std::map<std::string, int> kinds;
	while (std::getline(file, line))
	{
		lineNo++;
		const auto f = Split(line, '\t');
		const std::string& op = f[0];
		const std::string want = f.back();
		std::string got;
		if (op == "reset") { world.Reset(); layer = std::make_unique<StructLayer>(world); continue; }
		if (op == "aim")
		{
			const Builder player{D(f[5]), D(f[6]), D(f[7]), I(f[8])};
			const auto g = Aim(*build::Find(f[1]), world, layer->All(), D(f[2]), D(f[3]), I(f[4]), player);
			got = g ? std::to_string(g->at.x) + "," + std::to_string(g->at.z) + "," + std::to_string(g->at.node) + "," + std::to_string(g->at.rot) + "|" + (g->why ? g->why : "") : "-|";
		}
		else if (op == "set") { const Struct s = ReadStruct(f[1]); layer->Set(s); got = Around(world, s); }
		else if (op == "remove") { const Struct s = *layer->Find(I(f[1])); layer->Remove(s.id); got = Around(world, s); }
		else if (op == "edge" || op == "under")
		{
			const auto p = Split(f[1], ',');
			if (op == "edge") layer->SetEdge(I(p[0]), I(p[1]), I(p[2]));
			else layer->UnderEdge(I(p[0]), I(p[1]), I(p[2]));
			// the structure it happened under is the one holding that edge
			const Struct* hit = nullptr;
			for (const Struct& s : layer->All())
			{
				Footing g;
				if (Placed(*build::Find(s.def), world, s.x, s.z, s.node, s.rot, g))
					for (const auto& e : g.edges)
						if (e.first == I(p[0]) && e.second == I(p[1])) hit = &s;
			}
			got = hit ? Around(world, *hit) : "no structure";
		}
		else if (op == "centre")
		{
			const Centre c = CentreOf(*layer->Find(I(f[1])), world);
			got = Fixed(c.x, 6) + "," + Fixed(c.y, 6) + "," + Fixed(c.z, 6);
		}
		else if (op == "deck")
		{
			const player::RulesWorld seen(world);
			player::Deck deck;
			double x = D(f[1]), z = D(f[3]);
			if (!seen.DeckAt(x, D(f[2]), z, deck)) got = "ground";
			else
			{
				// Motor::Walk on a deck clamps to these bounds
				const auto step = Split(f[4] == "-" ? "0:0" : f[4], ':');
				x = std::min(deck.maxX, std::max(deck.minX, x + D(step[0])));
				z = std::min(deck.maxZ, std::max(deck.minZ, z + D(step[1])));
				got = std::to_string(deck.id) + "|" + Fixed(deck.floorY, 6) + "|" + Fixed(x, 6) + "," + Fixed(z, 6);
			}
		}
		else if (op == "action")
		{
			Struct s;
			s.def = f[1]; s.done = I(f[2]); s.need = I(f[3]); s.hp = D(f[4]); s.fuel = D(f[5]); s.stock = I(f[6]); s.queue = I(f[7]); s.on = f[8] == "1"; s.open = f[9] == "1"; s.logs = I(f[11]);
			const Action a = StructAction(s, *build::Find(s.def), f[10] == "1");
			got = a.name + "|" + a.verb + "|" + a.detail + "|" + a.act;
		}
		else if (op == "cost")
		{
			std::vector<std::string> rows;
			for (const CostLine& c : CostLines(*build::Find(f[1]), Carried(f[2]))) rows.push_back(c.id + "=" + c.name + "=" + std::to_string(c.need) + "=" + std::to_string(c.have) + "=" + (c.ok ? "1" : "0"));
			got = Join(rows, ";");
		}
		else if (op == "noise") { const BuildNoise n = NoiseOf(*build::Find(f[1])); got = std::to_string(n.blows) + "|" + (n.running ? n.running : ""); }
		else if (op == "yaw") got = std::to_string(RotFromYaw(D(f[1])));
		else got = "unknown line " + op;
		checks++;
		if (!Same(got, want))
		{
			fails++;
			if (++kinds[op] <= 3) std::printf("FAIL line %ld [%s]\n  args: %.200s\n  got:  %.400s\n  want: %.400s\n", lineNo, op.c_str(), line.c_str(), got.c_str(), want.c_str());
		}
	}
	std::printf("blueprints: %ld checks, %ld failed\n", checks, fails);
	for (const auto& [k, n] : kinds) std::printf("  %s: %d\n", k.c_str(), n);
	return fails || !checks ? 1 : 0;
}
