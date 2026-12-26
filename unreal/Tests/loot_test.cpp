// Replays loot.trace (recorded from the server's inventory, loot, progress and player code and the web
// client's pack screen) through the C++ rules and reports every different answer.
// usage: unreal/Tests/run.sh
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "Z1Cars.h"
#include "Z1LootRules.h"
#include "Z1PackView.h"
#include "Z1Survivor.h"

using namespace z1;
using namespace z1::loot;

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

static std::string Num(double v)
{
	char b[40];
	if (v == std::floor(v)) std::snprintf(b, sizeof b, "%.0f", v == 0 ? 0.0 : v);
	else std::snprintf(b, sizeof b, "%.6f", v);
	return b;
}
static std::string Fixed(double v, int places)
{
	char b[40];
	std::snprintf(b, sizeof b, "%.*f", places, v);
	return b;
}
static std::string MetaText(bool has, const Meta& m)
{
	if (!has) return "";
	return "{" + (m.mag ? Num(*m.mag) : "") + "," + (m.cond ? Num(*m.cond) : "") + "," + (m.sup ? "1" : "0") + "," + (m.ext ? "1" : "0") + "," + m.r + "}";
}
static std::string StackText(const Stack& s) { return s.Empty() ? "-" : s.id + ":" + std::to_string(s.n) + MetaText(s.hasMeta, s.meta); }
static std::string InvText(const Inventory& v)
{
	std::string out;
	for (size_t i = 0; i < v.size(); i++) out += (i ? " " : "") + StackText(v[i]);
	return out;
}
static std::string FindText(const Find& f) { return f.item + "," + std::to_string(f.n) + MetaText(f.hasMeta, f.meta); }
static bool ReadMeta(const std::string& s, Meta& m)
{
	if (s == "-") return false;
	const auto p = Split(s, ',');
	m = Meta{};
	if (p[0] != "-") m.mag = I(p[0]);
	if (p[1] != "-") m.cond = D(p[1]);
	m.sup = p[2] == "1";
	m.ext = p[3] == "1";
	if (p[4] != "-") m.r = p[4];
	return true;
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

static Survivor P;
static std::string StateText()
{
	const Record& R = P.record;
	std::vector<std::string> a = {Num(P.hp), Num(P.stamina), Num(P.food), Num(P.water), Num(P.infection), Num(P.bleed), Num(P.slot)};
	std::vector<std::string> r = {Num(R.deaths), Num(R.searched), Num(R.made), Num(R.mended), Num(R.learned), Num(R.rare), Num(R.downtown), Num(R.military), Num(R.floor), Num(R.bestDays), Num(R.totalDays)};
	return Join(a, ",") + "|" + InvText(P.inv) + "|" + Join(P.known, ",") + "|" + Num(P.skills.scav) + "," + Num(P.skills.craft) + "," + Num(P.skills.med) + "|" + Join(r, ",") + "|" + Join(R.built, ",") + "|" + Join(R.done, ",");
}

int main(int argc, char** argv)
{
	if (argc < 2) { std::puts("usage: loot_test <fixture dir>"); return 2; }
	const std::string dir = argv[1];
	const std::string root = std::string(__FILE__).substr(0, std::string(__FILE__).rfind("unreal/Tests/"));
	const std::string make = "node \"" + root + "tools/unreal-fixtures-loot.mjs\" \"" + dir + "\"";
	if (std::system(make.c_str()) != 0) { std::puts("FAIL loot fixtures"); return 1; }
	// the generated tables must still say what shared/ says
	const std::string check = "node \"" + root + "tools/unreal-gen-building.mjs\" --check";
	if (std::system(check.c_str()) != 0) { std::puts("FAIL generated tables are out of date"); return 1; }

	Inventory A = Empty(), B = Empty(8);
	std::vector<cars::Car> Cars;
	cars::Yard Yard;
	std::ifstream file(dir + "/loot.trace");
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
		Meta m;
		if (op == "new") { A = Empty(); B = Empty(8); continue; }
		if (op == "car")
		{
			cars::Car c;
			c.id = I(f[1]); c.model = f[2]; c.x = D(f[3]); c.y = D(f[4]); c.z = D(f[5]); c.rot = D(f[6]); c.alarm = f[7] == "1";
			Cars.push_back(c);
			continue;
		}
		Inventory& X = f.size() > 2 && f[1] == "b" ? B : A;
		Inventory& Y = &X == &A ? B : A;
		if (op == "add")
		{
			const bool has = ReadMeta(f[4], m);
			const int left = Add(X, f[2], I(f[3]), has ? &m : nullptr, D(f[5]));
			got = std::to_string(left) + "|" + InvText(X) + "|" + Num(Weight(X));
		}
		else if (op == "take") { const bool ok = Take(X, f[2], I(f[3])); got = std::string(ok ? "1" : "0") + "|" + InvText(X); }
		else if (op == "takeAt") { const auto s = TakeAt(X, I(f[2]), I(f[3])); got = (s ? StackText(*s) : "-") + "|" + InvText(X); }
		else if (op == "move") { const bool ok = Move(X, I(f[2]), I(f[3]), I(f[4])); got = std::string(ok ? "1" : "0") + "|" + InvText(X); }
		else if (op == "transfer") { const int done = Transfer(X, I(f[2]), I(f[3]), Y, D(f[4])); got = std::to_string(done) + "|" + InvText(X) + "|" + InvText(Y); }
		else if (op == "craft") { const bool ok = Craft(X, *FindRecipe(f[2]), D(f[3])); got = std::string(ok ? "1" : "0") + "|" + InvText(X); }
		else if (op == "exchange")
		{
			auto list = [](const std::string& s)
			{
				std::vector<std::pair<int, int>> out;
				for (const auto& e : Words(s)) { const auto p = Split(e, ':'); out.push_back({I(p[0]), I(p[1])}); }
				return out;
			};
			const bool ok = Exchange(A, list(f[1]), B, list(f[2]), D(f[3]), D(f[4]));
			got = std::string(ok ? "1" : "0") + "|" + InvText(A) + "|" + InvText(B);
		}
		else if (op == "actions") got = Join(ItemActions(X, I(f[2]), I(f[3])), ",");
		else if (op == "recipes")
		{
			std::vector<std::string> rows;
			for (const auto& [r, s] : SortedRecipes(X, f[2] == "1", Words(f[3])))
			{
				std::vector<std::string> need;
				for (const Need& n : s.need) need.push_back(n.id + "=" + std::to_string(n.have) + "/" + std::to_string(n.n));
				rows.push_back(std::string(r->id) + ":" + (s.ok ? "1" : "0") + (s.locked ? "1" : "0") + (s.bench ? "1" : "0") + ":" + Join(need, ","));
			}
			got = Join(rows, " ");
		}
		else if (op == "facts")
		{
			const bool has = ReadMeta(f[2], m);
			std::vector<std::string> rows;
			for (const auto& [a, b] : ItemFacts(f[1], has ? &m : nullptr, Words(f[3]))) rows.push_back(a + "=" + b);
			got = HeldLabel(f[1], has ? &m : nullptr) + "|" + Join(rows, ";");
		}
		else if (op == "entries")
		{
			std::vector<std::string> rows;
			for (const auto& [e, w] : Entries(f[1], f[2], I(f[3]))) rows.push_back(std::string(e.item) + ":" + Fixed(w, 6));
			got = Join(rows, " ");
		}
		else if (op == "roll")
		{
			Rng rng(static_cast<uint32_t>(D(f[1])));
			std::vector<std::string> rows;
			for (int i = 0; i < 6; i++) rows.push_back(FindText(Roll(rng, f[2], f[3], I(f[4]))));
			got = Join(rows, " ");
		}
		else if (op == "spot")
		{
			const auto r = SpotRoll(static_cast<uint32_t>(D(f[1])), I(f[2]), I(f[3]), f[4], f[5], I(f[6]));
			got = r ? FindText(*r) : "none";
		}
		else if (op == "zone") got = ZoneOf({f[1], f[2] == "-" ? "" : f[2], I(f[3]), I(f[4])});
		else if (op == "zoneAt") got = ZoneAt(D(f[1]), D(f[2]));
		else if (op == "cond") got = CondWord(D(f[1]));
		else if (op == "level") got = std::to_string(LevelOf(D(f[1]))) + "|" + Num(ToNext(D(f[1])));
		else if (op == "road")
		{
			Record r;
			r.searched = I(f[1]); r.made = I(f[2]); r.bestDays = D(f[3]); r.mended = I(f[4]); r.learned = I(f[5]); r.rare = I(f[6]); r.downtown = I(f[7]); r.military = I(f[8]); r.floor = I(f[9]);
			r.built = Words(f[10]);
			r.done = Words(f[11]);
			const RoadView v = Road(r);
			std::vector<std::string> rows;
			for (const StageView& s : v.stages)
			{
				std::vector<std::string> ms;
				for (const MilestoneView& q : s.milestones) ms.push_back(std::string(q.m->id) + "=" + (q.done ? "1" : "0") + "/" + std::to_string(q.have));
				rows.push_back(std::string(s.reached ? "1" : "0") + (s.next ? "1" : "0") + ":" + Join(ms, ","));
			}
			got = std::to_string(RankOf(r.done)) + "|" + Join(rows, " ");
		}
		else if (op == "s.new") { P = Survivor{}; Reset(P); got = StateText(); }
		else if (op == "s.give") { const bool has = ReadMeta(f[3], m); Add(P.inv, f[1], I(f[2]), has ? &m : nullptr); got = StateText(); }
		else if (op == "s.put")
		{
			Stack s;
			s.id = f[2]; s.n = I(f[3]);
			s.hasMeta = ReadMeta(f[4], s.meta);
			P.inv[I(f[1])] = s;
			got = StateText();
		}
		else if (op == "s.set")
		{
			const std::string& k = f[1];
			const double v = D(f[2]);
			if (k == "hp") P.hp = v; else if (k == "stamina") P.stamina = v; else if (k == "food") P.food = v; else if (k == "water") P.water = v; else if (k == "infection") P.infection = v;
			else if (k == "bleed") P.bleed = v; else if (k == "scav") P.skills.scav = v; else if (k == "craft") P.skills.craft = v; else if (k == "med") P.skills.med = v; else P.slot = static_cast<int>(v);
			got = StateText();
		}
		else if (op == "s.use")
		{
			const int i = I(f[1]);
			const bool fire = f[2] == "1";
			const std::string item = SlotOk(P.inv, i) ? P.inv[i].id : "";
			const Start s = BeginUse(P, i);
			if (s.seconds > 0)
			{
				const ItemKind k = FindItem(item)->kind;
				const std::string err = k == ItemKind::Repair ? FinishRepair(P, i, P.slot) : k == ItemKind::Note ? FinishRead(P, i) : FinishUse(P, i, item, fire);
				got = "busy|" + Fixed(s.seconds, 4) + "|" + s.noise + "|" + err + "|" + StateText();
			}
			else got = "now|" + s.why + "|" + StateText();
		}
		else if (op == "s.attach") { const std::string why = Attach(P, I(f[1])); got = why + "|" + StateText(); }
		else if (op == "s.craft")
		{
			const Start s = BeginCraft(P, f[1], f[2] == "1");
			if (s.why.empty())
			{
				const std::string err = FinishCraft(P, f[1]);
				got = "busy|" + Fixed(s.seconds, 4) + "|" + s.noise + "|" + err + "|" + StateText();
			}
			else got = "now|" + s.why + "|" + StateText();
		}
		else if (op == "s.die") { const Inventory body = Die(P, D(f[1])); got = InvText(body) + "|" + StateText(); }
		else if (op == "s.reset") { Reset(P); got = StateText(); }
		else if (op == "s.learn") { if (std::find(P.known.begin(), P.known.end(), f[1]) == P.known.end()) P.known.push_back(f[1]); got = StateText(); }
		else if (op == "s.record")
		{
			Record& R = P.record;
			const std::string& k = f[1];
			if (k == "built") { if (std::find(R.built.begin(), R.built.end(), f[2]) == R.built.end()) R.built.push_back(f[2]); }
			else (k == "searched" ? R.searched : k == "made" ? R.made : k == "rare" ? R.rare : k == "downtown" ? R.downtown : k == "military" ? R.military : R.floor) += I(f[2]);
			Note(R, static_cast<int>(P.known.size()));
			got = StateText();
		}
		else if (op == "alarm") got = Yard.Alarm(Cars[I(f[1])], D(f[2])) ? "1" : "0";
		else if (op == "search")
		{
			const cars::Car& c = Cars[I(f[1])];
			Inventory pack = Empty();
			const cars::Searched r = Yard.Search(1337, &c, D(f[2]), D(f[3]), D(f[4]), D(f[5]));
			std::vector<std::string> said;
			for (const Find& q : r.finds)
			{
				Add(pack, q.item, q.n, q.hasMeta ? &q.meta : nullptr);
				said.push_back("Found " + std::to_string(q.n) + " " + FindItem(q.item)->name);
			}
			const std::string why = !r.why.empty() ? r.why : r.finds.empty() ? "Nothing useful" : "";
			got = why + "|" + Join(said, ";") + "|" + (r.setOffAlarm ? "1" : "0") + "|" + InvText(pack);
		}
		else if (op == "pose")
		{
			const auto size = Split(f[4], ',');
			static World world;
			static bool loaded = false;
			if (!loaded)
			{
				std::ifstream h(dir + "/height.bin", std::ios::binary);
				const std::string raw{std::istreambuf_iterator<char>(h), {}};
				world.Height.assign(reinterpret_cast<const float*>(raw.data()), reinterpret_cast<const float*>(raw.data() + raw.size()));
				loaded = true;
			}
			const cars::Pose p = cars::PoseOf([](double x, double z) { return world.HeightAt(x, z); }, D(f[1]), D(f[2]), D(f[3]), {D(size[0]), D(size[1]), D(size[2])});
			std::vector<std::string> v;
			for (const Vec3& a : {p.right, p.up, p.forward}) { v.push_back(Fixed(a.x, 6)); v.push_back(Fixed(a.y, 6)); v.push_back(Fixed(a.z, 6)); }
			v.push_back(Fixed(p.y, 6)); v.push_back(Fixed(p.ground, 6)); v.push_back(Fixed(p.tilt, 6));
			got = Join(v, ",");
		}
		else got = "unknown line " + op;
		checks++;
		if (!Same(got, want))
		{
			fails++;
			if (++kinds[op] <= 2) std::printf("FAIL line %ld [%s]\n  args: %.200s\n  got:  %.600s\n  want: %.600s\n", lineNo, op.c_str(), line.c_str(), got.c_str(), want.c_str());
		}
	}
	std::printf("loot: %ld checks, %ld failed\n", checks, fails);
	for (const auto& [k, n] : kinds) std::printf("  %s: %d\n", k.c_str(), n);
	return fails || !checks ? 1 : 0;
}
