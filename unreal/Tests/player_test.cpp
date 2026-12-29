// Checks Player/Rules against the web client's own code (tools/unreal-fixtures-player.mjs writes the answers):
// every frame and every message of a scripted scenario, then movement, cameras and aim on the real map.
// Not part of the Unreal build. usage: unreal/Tests/run.sh
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <cstdarg>
#include <cstdlib>
#include <iterator>
#include "Z1CombatRules.h"
#include "Z1Feel.h"
#include "Z1Play.h"
#include "Z1RulesWorld.h"
#include "Z1ViewPose.h"

using namespace z1;
using namespace z1::player;

// The same made-up world as run.mjs: a slope to the south, a drop to the west, water to the east,
// a wall at x = 8 and one broken window in the south side of the cell at (0.5, 5.5).
struct TestWorld : IWorld
{
	static constexpr int N = MAP_N, H = MAP_HALF;
	int windowNode = (5 + H) * N + H;
	int windowKind = Edge::WINDOW_BROKEN;

	int GroundCell(double x, double z) const override
	{
		const int cx = std::min(N - 1, std::max(0, static_cast<int>(std::floor(x + H))));
		const int cz = std::min(N - 1, std::max(0, static_cast<int>(std::floor(z + H))));
		return cz * N + cx;
	}
	int NodeAt(double x, double z, double) const override { return GroundCell(x, z); }
	int EdgeKind(int n, int d) const override
	{
		if (n == windowNode && d == 2) return windowKind;
		if (n == windowNode + N && d == 0) return windowKind;
		return 0;
	}
	int CellX(int n) const override { return n % N; }
	int CellZ(int n) const override { return n / N; }
	double WorldX(int n) const override { return CellX(n) + 0.5 - H; }
	double WorldZ(int n) const override { return CellZ(n) + 0.5 - H; }
	int Neighbor(int n, int d) const override
	{
		const int DX[4] = { 0, 1, 0, -1 }, DZ[4] = { -1, 0, 1, 0 };
		const int x = CellX(n) + DX[d], z = CellZ(n) + DZ[d];
		return x < 0 || z < 0 || x >= N || z >= N ? -1 : z * N + x;
	}
	double HeightAt(double x, double z) const override { return (z > 10 ? (z - 10) * 0.4 : 0) + (x < -10 ? -1.5 : 0); }
	double NodeY(int, double x, double z) const override { return HeightAt(x, z); }
	double GroundAt(int, double x, double z, double) const override { return HeightAt(x, z); }
	bool IsIndoor(int) const override { return false; }
	bool IsRamp(int) const override { return false; }
	bool IsWater(int n) const override { return WorldX(n) > 4; }
	void Move(Body& e, double dx, double dz, double r, bool windowsShut) const override
	{
		const double z0 = e.z;
		e.x += dx; e.z += dz;
		if (e.x > 8 - r) e.x = 8 - r;
		const bool shut = windowsShut || windowKind != Edge::WINDOW_BROKEN;
		if (shut && e.x >= 0 && e.x < 1)
		{
			if (z0 < 6 && e.z > 6 - r) e.z = 6 - r;
			if (z0 > 6 && e.z < 6 + r) e.z = 6 + r;
		}
		e.node = GroundCell(e.x, e.z);
	}
	double Raycast(const Vec3& a, const Vec3& b) const override
	{
		if (a.x < 8 && b.x > 8) return (8 - a.x) / (b.x - a.x);
		return 1;
	}
};

static std::vector<std::string> Trace;
static std::string Line;
static void Put(const char* fmt, ...)
{
	char buf[2048];
	va_list args;
	va_start(args, fmt);
	std::vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	Line += buf;
	if (!Line.empty() && Line.back() == '\n') { Line.pop_back(); Trace.push_back(Line); Line.clear(); }
}
static void Num(double v) { Put(" %.9f", v); }

static int RunScenario(const std::string& Path)
{
	std::ifstream in(Path);
	if (!in) { std::fprintf(stderr, "cannot read %s\n", Path.c_str()); return 2; }

	TestWorld world;
	std::unique_ptr<Play> play;
	std::unique_ptr<ViewModelRules> view;
	std::vector<Target> bodies;
	Inventory inv;
	unsigned rnd = 1;
	auto random = [&rnd]() { rnd = rnd * 1103515245u + 12345u; return (rnd >> 8) / 16777216.0; };

	auto drain = [&]()
	{
		for (const OutMsg& m : play->out) Put("M %s\n", m.json.c_str());
		play->out.clear(); play->feedback.clear();
	};

	std::string line;
	while (std::getline(in, line))
	{
		std::istringstream s(line);
		std::string c;
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (!(s >> c) || c[0] == '#') continue;
		Put("# %s\n", line.c_str());
		if (c == "new")
		{
			play = std::make_unique<Play>(&world); play->random = random; rnd = 1; bodies.clear();
			inv.assign(8, Slot()); world.windowKind = Edge::WINDOW_BROKEN;
		}
		else if (c == "view-new") view = std::make_unique<ViewModelRules>();
		else if (c == "view")
		{
			ViewState v; double dt = 0;
			s >> v.item >> v.t >> v.yaw >> v.pitch >> v.aim >> v.run >> v.bob >> v.bobPh >> v.shotAt >> v.swingAt >> v.swingDur >> v.reload >> v.use >> v.block >> dt;
			if (v.item == "-") v.item.clear();
			const ViewPose p = view->Update(dt, v);
			Put("V"); Num(p.p.x); Num(p.p.y); Num(p.p.z); Num(p.r.x); Num(p.r.y); Num(p.r.z); Num(p.fistL.x); Num(p.fistL.y); Num(p.fistL.z); Put("\n");
		}
		else if (c == "view-hit") { double k; s >> k; view->Hit(k); }
		else if (c == "inv")
		{
			int i; Slot q; int sup, ext;
			s >> i >> q.id >> q.count >> q.meta.mag >> q.meta.cond >> sup >> ext;
			q.meta.sup = sup != 0; q.meta.ext = ext != 0;
			if (q.id == "-") q = Slot();
			inv[i] = q;
		}
		else if (c == "you")
		{
			int force; std::string slot, ammo;
			s >> force >> slot >> ammo;
			YouMsg m; m.hasInv = true; m.inv = inv;
			if (slot != "-") { m.hasSlot = true; m.slot = std::stoi(slot); }
			if (ammo != "-") { m.hasAmmo = true; m.ammo = std::stoi(ammo); }
			int reserve = 0;
			const int now = m.hasSlot ? m.slot : play->slot;
			if (now >= 0 && !inv[now].id.empty())
				if (const ItemDef* d = FindItem(inv[now].id))
					if (d->ammo[0]) for (const Slot& q : inv) if (q.id == d->ammo) reserve += q.count;
			m.hasReserve = true; m.reserve = reserve;
			play->OnYou(m, force != 0);
		}
		else if (c == "stamina") s >> play->stamina;
		else if (c == "weight") s >> play->weight;
		else if (c == "yaw") s >> play->motor.yaw;
		else if (c == "pitch") s >> play->motor.pitch;
		else if (c == "window") { s >> world.windowKind; }
		else if (c == "equip") { int i; s >> i; play->Equip(i); }
		else if (c == "reload") play->Reload();
		else if (c == "use") { int i; s >> i; play->UseItem(i); }
		else if (c == "wheel") { int v; s >> v; play->Wheel(v); }
		else if (c == "jump") play->Jump();
		else if (c == "crouch") play->ToggleCrouch();
		else if (c == "viewtoggle") play->ToggleView();
		else if (c == "shoulder") play->SwapShoulder();
		else if (c == "light") play->ToggleLight();
		else if (c == "mode") play->ToggleFireMode();
		else if (c == "empty") play->EmptyHands();
		else if (c == "nobodies") bodies.clear();
		else if (c == "body") { Target b; s >> b.id >> b.x >> b.y >> b.z; bodies.push_back(b); }
		else if (c == "pos") { double x, y, z; s >> x >> y >> z; play->OnPos(x, y, z); }
		else if (c == "hurt") { double d; s >> d; play->OnHurt(d, 1, 0); }
		else if (c == "hitmark") { int h, k, m; s >> h >> k >> m; play->OnHitMark(h != 0, k != 0, m != 0); }
		else if (c == "dead") play->OnDead();
		else if (c == "spawn")
		{
			double x, y, z, yw; s >> x >> y >> z >> yw;
			YouMsg m; m.hasInv = true; m.inv = inv; m.hasSlot = true; m.slot = -1; m.hasStamina = true; m.stamina = 100;
			play->OnSpawn(m, x, y, z, true, yw);
		}
		else if (c == "frames")
		{
			int n, sprint, aim, fire, press; double dt, mx, mz, lx, ly;
			s >> n >> dt >> mx >> mz >> sprint >> aim >> fire >> press >> lx >> ly;
			for (int i = 0; i < n; i++)
			{
				PlayInput p; p.mx = mx; p.mz = mz; p.sprint = sprint; p.aim = aim; p.fire = fire; p.pressed = press && i == 0; p.lookX = lx; p.lookY = ly;
				play->Frame(dt, p, bodies);
				drain();
				const Motor& m = play->motor; const CameraOut& k = play->cam;
				Put("S"); Num(m.body.x); Num(m.body.y); Num(m.body.z); Num(m.yaw); Num(m.pitch); Num(m.vx); Num(m.vz); Num(m.grounded); Num(m.moveState); Num(m.bobPh);
				Num(k.pos.x); Num(k.pos.y); Num(k.pos.z); Num(k.pitch); Num(k.fov); Num(k.firstPerson);
				Num(play->ammo); Num(play->hands.spread); Num(play->hands.cool); Num(play->hands.reloadT); Num(play->Anim()); Num(play->stamina); Num(play->WallAhead());
				Put("\n");
			}
			continue;
		}
		else { std::fprintf(stderr, "unknown command: %s\n", c.c_str()); return 2; }
		if (play) drain();
	}
	return 0;
}

static long Checks = 0, Failures = 0;
static bool Close(double a, double b, double tol) { return std::fabs(a - b) <= tol; }
static void Fail(const std::string& what) { if (++Failures <= 12) std::printf("FAIL %s\n", what.c_str()); }

// messages must be the same text; numbers in frames may differ by rounding
static bool SameLine(const std::string& a, const std::string& b)
{
	if (a == b) return true;
	if (a.empty() || b.empty() || a[0] != b[0] || (a[0] != 'S' && a[0] != 'V')) return false;
	std::istringstream x(a.substr(1)), y(b.substr(1));
	double p, q;
	while (true)
	{
		const bool hx = static_cast<bool>(x >> p), hy = static_cast<bool>(y >> q);
		if (hx != hy) return false;
		if (!hx) return true;
		if (!Close(p, q, 2e-5)) return false;
	}
}

static std::vector<uint8_t> ReadBin(const std::string& path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

static bool LoadMap(World& W, const std::string& dir)
{
	const auto H = ReadBin(dir + "/height.bin");
	W.Height.assign(reinterpret_cast<const float*>(H.data()), reinterpret_cast<const float*>(H.data() + H.size()));
	{ std::ifstream f(dir + "/buildings.txt"); Building B; while (f >> B.Id >> B.Type >> B.Cx >> B.Cz >> B.W >> B.D >> B.Floors >> B.BaseY >> B.NodeBase) W.Buildings.push_back(B); }
	{ std::ifstream f(dir + "/trees.txt"); Tree T; while (f >> T.Id >> T.X >> T.Y >> T.Z >> T.S) W.Trees.push_back(T); }
	{ std::ifstream f(dir + "/links.txt"); int32_t k, v; while (f >> k >> v) W.Links[k] = v; }
	const auto Nav = ReadBin(dir + "/nav.bin");
	W.NodeCount = static_cast<int32_t>(Nav.size() / 9);
	if (!W.LoadNav(Nav.data(), Nav.size())) return false;
	W.IndexTrees();
	return true;
}

static void RunMap(const std::string& dir)
{
	World map;
	if (!LoadMap(map, dir)) { Fail("the map did not load"); return; }
	RulesWorld world(map);
	std::ifstream in(dir + "/player_map.txt");
	if (!in) { Fail("player_map.txt is missing"); return; }

	Motor motor(&world);
	double mx = 0, mz = 0, clock = 0, dt = 1.0 / 60.0;
	int sprint = 0, aim = 0;
	bool lost = false;
	std::string line;
	long row = 0;
	while (std::getline(in, line))
	{
		row++;
		std::istringstream s(line);
		std::string c;
		s >> c;
		if (c == "e") { int n, d, k; s >> n >> d >> k; map.SetEdge(n, d, static_cast<uint8_t>(k)); }
		else if (c == "p")
		{
			double x, y, z; s >> x >> y >> z;
			motor = Motor(&world);
			motor.Place(x, y, z);
			lost = false;
		}
		else if (c == "view") { int first; s >> first; motor.firstPersonView = first != 0; }
		else if (c == "s")
		{
			int jump, crouch;
			s >> motor.yaw >> motor.pitch >> mx >> mz >> sprint >> aim >> jump >> crouch;
			motor.crouch = crouch != 0;
			if (jump) motor.Jump();
		}
		else if (c == "j") motor.Jump();
		else if (c == "f")
		{
			MoveCmd cmd; cmd.mx = mx; cmd.mz = mz; cmd.sprint = sprint != 0; cmd.aim = aim != 0;
			double now, x, y, z, node, grounded, cx, cy, cz, first, t;
			s >> now >> x >> y >> z >> node >> grounded >> cx >> cy >> cz >> first >> t;
			motor.Step(dt, cmd);
			motor.events.clear();
			clock = now;
			CameraOpts opts; opts.now = clock;
			const CameraOut cam = motor.Camera(dt, opts);
			const AimResult hit = AimPoint(world, cam, {}, 60);
			if (lost) continue;
			Checks++;
			if (!Close(x, motor.body.x, 1e-4) || !Close(y, motor.body.y, 1e-4) || !Close(z, motor.body.z, 1e-4) || static_cast<int>(node) != motor.body.node
				|| (grounded != 0) != motor.grounded || !Close(cx, cam.pos.x, 1e-3) || !Close(cy, cam.pos.y, 1e-3) || !Close(cz, cam.pos.z, 1e-3) || !Close(t, hit.t, 1e-2))
			{
				lost = true; // report the first frame of a walk that leaves the web client's path
				Fail("map line " + std::to_string(row) + ": web " + line + " | c++ " + std::to_string(motor.body.x) + " " + std::to_string(motor.body.y) + " " + std::to_string(motor.body.z)
					+ " node " + std::to_string(motor.body.node) + " cam " + std::to_string(cam.pos.x) + " " + std::to_string(cam.pos.y) + " " + std::to_string(cam.pos.z) + " aim " + std::to_string(hit.t));
			}
		}
	}
}

// thrown things and near misses
static void RunEffects(const std::string& dir)
{
	World map;
	if (!LoadMap(map, dir)) { Fail("the map did not load"); return; }
	RulesWorld world(map);
	std::ifstream in(dir + "/player_fx.txt");
	std::string line;
	Flying thrown;
	long row = 0, throws = 0, frames = 0, shots = 0, near = 0;
	bool lost = false;
	while (std::getline(in, line))
	{
		row++;
		std::istringstream s(line);
		char kind = 0;
		s >> kind;
		if (kind == 't')
		{
			double molotov = 0;
			thrown = Flying();
			s >> molotov >> thrown.p.x >> thrown.p.y >> thrown.p.z >> thrown.v.x >> thrown.v.y >> thrown.v.z >> thrown.life;
			thrown.molotov = molotov != 0;
			lost = false;
			throws++;
		}
		else if (kind == 'f' && !lost)
		{
			double x, y, z, alive;
			s >> x >> y >> z >> alive;
			const bool still = StepFlying(world, thrown, 1.0 / 30);
			frames++;
			Checks++;
			if (still != (alive != 0) || !Close(x, thrown.p.x, 1e-4) || !Close(y, thrown.p.y, 1e-4) || !Close(z, thrown.p.z, 1e-4))
			{
				lost = true;
				Fail("throw line " + std::to_string(row) + ": web " + line + " | c++ " + std::to_string(thrown.p.x) + " " + std::to_string(thrown.p.y) + " " + std::to_string(thrown.p.z) + (still ? " flying" : " gone"));
			}
		}
		else if (kind == 'w')
		{
			Vec3 me, o, d, hit, web, at;
			double played;
			s >> me.x >> me.y >> me.z >> o.x >> o.y >> o.z >> d.x >> d.y >> d.z >> hit.x >> hit.y >> hit.z >> played >> web.x >> web.y >> web.z;
			const bool got = Whizz(me, o, d, hit, at);
			shots++;
			near += got;
			Checks++;
			if (got != (played != 0) || (got && (!Close(web.x, at.x, 1e-6) || !Close(web.y, at.y, 1e-6) || !Close(web.z, at.z, 1e-6))))
				Fail("whizz line " + std::to_string(row) + ": " + line);
		}
	}
	if (!frames || !near || near == shots) Fail("the effects fixtures did not cover enough");
	std::printf("player effects: %ld throws, %ld frames, %ld shots of which %ld passed close\n", throws, frames, shots, near);
}

// under the map, or nowhere at all: the player comes back up
static void RunRescue(const std::string& dir)
{
	World map;
	if (!LoadMap(map, dir)) { Fail("the map did not load"); return; }
	RulesWorld world(map);
	long tried = 0;
	for (int x = -600; x <= 600; x += 37)
	{
		for (int z = -600; z <= 600; z += 37)
		{
			Motor motor(&world);
			const double ground = world.NodeY(world.NodeAt(x, z, -1e9), x, z);
			motor.Place(x, ground, z);
			Checks++;
			if (motor.Rescue()) Fail("rescued someone standing on the ground at " + std::to_string(x) + " " + std::to_string(z));
			motor.body.y = ground - 20;
			motor.vy = -30;
			Checks++;
			if (!motor.Rescue() || !Close(motor.body.y, ground, 1e-9) || !motor.grounded || motor.vy != 0) Fail("not brought back up at " + std::to_string(x) + " " + std::to_string(z));
			motor.body.y = std::nan("");
			Checks++;
			if (!motor.Rescue() || !Close(motor.body.y, ground, 1e-9)) Fail("not recovered from a broken height");
			tried++;
		}
	}
	std::printf("player rescue: %ld places\n", tried);
}

// the camera feel settles again, stays small, and can be switched off; weighted walking is slower to start, never faster
static void RunFeel(const std::string& dir)
{
	auto Small = [](const FeelOut& o) { return std::fabs(o.right) <= .15 && std::fabs(o.up) <= .14 && std::fabs(o.forward) <= .18 && std::fabs(o.roll) <= 5 && o.fov <= 10 && o.fov >= -6 && o.lag >= 0 && o.lag <= .12; };
	auto Still = [](const FeelOut& o) { return std::fabs(o.right) < 1e-3 && std::fabs(o.up) < 1e-3 && std::fabs(o.forward) < 1e-3 && std::fabs(o.roll) < .02 && std::fabs(o.fov) < .02 && o.lag < 1e-3; };
	for (const double dt : { 1.0 / 144, 1.0 / 30, .25 })
	{
		Feel feel;
		feel.Shot(.09, 1);
		feel.Hurt(1, -1, 60);
		feel.Hit(true, true, true);
		feel.Swing(.8);
		feel.Land(12);
		double most = 0, held = 0;
		for (double t = 0; t < 3; t += dt)
		{
			const FeelOut o = feel.Update(dt, FeelIn());
			Checks++;
			if (!Small(o)) Fail("the feel went too far at dt " + std::to_string(dt));
			most = std::max(most, std::fabs(o.roll));
			held = std::max(held, o.lag);
		}
		Checks += 3;
		// a quarter-second hitch swallows the whole jolt, so these two only mean something at playable frame times
		if (dt < .1 && most < .3) Fail("a hit barely moved the head");
		if (dt < .1 && held < .05) Fail("a killing blow did not hold the hands");
		if (!Still(feel.Update(dt, FeelIn()))) Fail("the feel did not settle");
	}
	{
		Feel feel;
		FeelIn run;
		run.forward = 6; run.right = 2; run.running = true; run.thirdPerson = true; run.yawRate = 2;
		FeelOut o;
		for (int i = 0; i < 180; i++) o = feel.Update(1.0 / 60, run);
		Checks += 2;
		if (o.fov < 5) Fail("sprinting did not widen the view");
		if (o.forward > -.05) Fail("the camera did not trail behind a runner");
		run.motion = 0;
		feel.Shot(.09, 1);
		o = feel.Update(1.0 / 60, run);
		Checks++;
		if (o.right || o.up || o.forward || o.roll || o.fov) Fail("head bob at zero still moves the picture");
	}
	World map;
	if (!LoadMap(map, dir)) { Fail("the map did not load"); return; }
	RulesWorld world(map);
	Motor light(&world), heavy(&world);
	const double x = -466, z = 192, y = world.NodeY(world.NodeAt(x, z, -1e9), x, z);
	light.Place(x, y, z); heavy.Place(x, y, z);
	MoveCmd cmd;
	cmd.mz = 1; cmd.sprint = true;
	MoveCmd weighty = cmd;
	weighty.weighted = true;
	double first = 0, firstHeavy = 0, top = 0, topHeavy = 0;
	for (int i = 0; i < 90; i++)
	{
		light.Step(1.0 / 60, cmd); heavy.Step(1.0 / 60, weighty);
		if (i == 9) { first = std::hypot(light.vx, light.vz); firstHeavy = std::hypot(heavy.vx, heavy.vz); }
		top = std::max(top, std::hypot(light.vx, light.vz)); topHeavy = std::max(topHeavy, std::hypot(heavy.vx, heavy.vz));
		Checks++;
		if (std::hypot(heavy.vx, heavy.vz) > std::hypot(light.vx, light.vz) + .02) Fail("weighted walking outran the web");
	}
	Checks += 2;
	if (!(firstHeavy < first * .85)) Fail("weighted walking starts as fast as the web");
	if (!(topHeavy > top * .95)) Fail("weighted walking never gets up to speed");
	std::printf("player feel: start %.2f against %.2f m/s after a sixth of a second, top %.2f against %.2f\n", firstHeavy, first, topHeavy, top);
}

// with weight on: an early click is not lost, and the trigger works from a sprint
static void RunTrigger(const std::string& dir)
{
	World map;
	if (!LoadMap(map, dir)) { Fail("the map did not load"); return; }
	RulesWorld world(map);
	const double x = -466, z = 192, y = world.NodeY(world.NodeAt(x, z, -1e9), x, z), dt = 1.0 / 60;
	const std::vector<Target> none;
	const auto make = [&](bool weighted, const char* item)
	{
		auto p = std::make_unique<Play>(&world);
		p->weighted = weighted; p->random = [] { return .5; };
		p->motor.Place(x, y, z);
		YouMsg m;
		m.hasInv = true; m.inv.assign(8, Slot()); m.inv[0].id = item; m.inv[0].count = 1; m.inv[0].meta.mag = 15;
		m.hasSlot = true; m.slot = 0; m.hasAmmo = true; m.ammo = 15; m.hasStamina = true; m.stamina = 100;
		p->OnYou(m, true);
		return p;
	};
	// run `seconds`; click on the first frame, hold the button if asked; returns the time of each shot or swing
	const auto run = [&](Play& p, double seconds, bool click, bool hold, bool sprint)
	{
		std::vector<double> at;
		for (int i = 0; i < static_cast<int>(seconds / dt + .5); i++)
		{
			PlayInput in;
			in.mz = sprint ? 1 : 0; in.sprint = sprint; in.pressed = click && i == 0; in.fire = hold || in.pressed;
			p.Frame(dt, in, none);
			for (const Feedback& f : p.feedback) if (f.kind == Feedback::Shot || f.kind == Feedback::Swung) at.push_back(i * dt);
			p.feedback.clear(); p.out.clear();
		}
		return at;
	};

	for (const bool weighted : { false, true })
	{
		// a semi-automatic clicked again just before it is ready
		auto p = make(weighted, "pistol");
		run(*p, .5, false, false, false);
		size_t shots = run(*p, .1, true, false, false).size();
		shots += run(*p, .5, true, false, false).size();
		Checks++;
		if (shots != (weighted ? 2u : 1u)) Fail(weighted ? "an early click was lost" : "the web client's trigger changed");

		// the trigger pulled at a full sprint
		auto q = make(weighted, "pistol");
		run(*q, 1.0, false, false, true);
		const auto first = run(*q, .6, true, false, true);
		Checks++;
		if (weighted && !(first.size() == 1 && first[0] > .05 && first[0] < .2)) Fail("a click at a sprint did not raise the gun and fire");
		if (!weighted && !first.empty()) Fail("the web client's sprint trigger changed");

		// a second swing asked for before the first is over
		auto m = make(weighted, "knife");
		run(*m, .5, false, false, false);
		const ItemDef* knife = FindItem("knife");
		size_t swings = run(*m, knife->rate - .1, true, false, false).size();
		swings += run(*m, .6, true, false, false).size();
		Checks++;
		if (swings != (weighted ? 2u : 1u)) Fail(weighted ? "the next swing was not queued" : "the web client's swing changed");
	}
	std::printf("player trigger: early clicks, sprint fire and queued swings checked\n");
}

// each gun's handling, loading by hand, and the guard
static void RunHandling(const std::string& dir)
{
	World map;
	if (!LoadMap(map, dir)) { Fail("the map did not load"); return; }
	RulesWorld world(map);
	const double x = -466, z = 192, y = world.NodeY(world.NodeAt(x, z, -1e9), x, z), dt = 1.0 / 60;
	const std::vector<Target> none;
	const auto make = [&](const char* item, int mag, const char* rounds)
	{
		auto p = std::make_unique<Play>(&world);
		p->weighted = true; p->random = [] { return .5; };
		p->motor.Place(x, y, z);
		YouMsg m;
		m.hasInv = true; m.inv.assign(8, Slot()); m.inv[0].id = item; m.inv[0].count = 1; m.inv[0].meta.mag = mag;
		m.inv[1].id = rounds; m.inv[1].count = 20;
		m.hasSlot = true; m.slot = 0; m.hasAmmo = true; m.ammo = mag; m.hasReserve = true; m.reserve = 20; m.hasStamina = true; m.stamina = 100;
		p->OnYou(m, true);
		return p;
	};
	std::vector<std::string> sent;
	const auto step = [&](Play& p, double seconds, bool fire, bool aim)
	{
		int shots = 0;
		for (int i = 0; i < static_cast<int>(seconds / dt + .5); i++)
		{
			PlayInput in;
			in.fire = fire; in.pressed = fire && i == 0; in.aim = aim;
			p.Frame(dt, in, none);
			for (const Feedback& f : p.feedback) if (f.kind == Feedback::Shot) shots++;
			for (const OutMsg& m : p.out) if (m.type != "state" || m.json.find("block") != std::string::npos) sent.push_back(m.json);
			p.feedback.clear(); p.out.clear();
		}
		return shots;
	};
	const auto said = [&](const char* text) { for (const std::string& s : sent) if (s.find(text) != std::string::npos) return true; return false; };

	// a burst climbs, and part of the climb comes back
	{
		auto p = make("carbine", 30, "ammo_556");
		step(*p, 1, false, false);
		const double level = p->motor.pitch;
		step(*p, .6, true, false);
		const double climbed = p->motor.pitch - level;
		step(*p, 1.5, false, false);
		const double left = p->motor.pitch - level;
		Checks += 2;
		if (!(climbed > .02)) Fail("the carbine does not climb");
		if (!(left > 0 && left < climbed * .75)) Fail("the climb does not partly settle");
		Checks++;
		if (!said("\"v\":2")) Fail("shots do not ask for the deeper rules");
	}
	// the rifle takes longer to bring up than the pistol
	{
		auto a = make("pistol", 15, "ammo_9mm"), b = make("rifle", 5, "ammo_762");
		for (Play* p : { a.get(), b.get() }) { p->Equip(0); p->Equip(0); step(*p, .25, false, false); } // away and out again
		Checks += 2;
		if (step(*a, .2, true, false) != 1) Fail("the pistol is not up in time");
		if (step(*b, .2, true, false) != 0) Fail("the rifle is up as fast as a pistol");
	}
	// shell by shell, and a shot stops it
	{
		auto p = make("shotgun", 1, "ammo_12g");
		step(*p, 1, false, false);
		p->Reload();
		step(*p, .95, false, false);
		Checks++;
		if (p->ammo != 2) Fail("the first shell is not in");
		step(*p, .5, false, false);
		Checks += 2;
		if (p->ammo != 3 || p->hands.reloadT <= 0) Fail("the second shell is not in, or the loading stopped");
		if (step(*p, .05, true, false) != 1 || p->hands.reloadT > 0) Fail("firing does not stop the loading");
	}
	// a raised guard is told to the server, and the trigger shoves
	{
		auto p = make("bat", 0, "ammo_9mm");
		step(*p, 1, false, false);
		sent.clear();
		step(*p, .3, false, true);
		Checks += 2;
		if (!p->guard || !said("\"block\":true")) Fail("the guard is not sent");
		step(*p, .1, true, true);
		if (!said("\"shove\":true")) Fail("the trigger does not shove with the guard up");
		auto q = make("pistol", 15, "ammo_9mm");
		step(*q, 1, false, false);
		sent.clear();
		q->Shove();
		step(*q, .1, false, false);
		Checks++;
		if (!said("\"shove\":true")) Fail("the shove key does nothing with a gun in hand");
	}
	// aiming something to throw shows where it will first come down
	{
		auto p = make("grenade", 0, "ammo_9mm");
		step(*p, 1, false, false);
		Checks += 3;
		if (!p->arc.empty()) Fail("an arc without aiming");
		step(*p, .2, false, true);
		if (p->arc.size() < 4) Fail("no arc while aiming a grenade");
		else if (std::hypot(p->arc.back().x - p->arc.front().x, p->arc.back().z - p->arc.front().z) < 3) Fail("the arc goes nowhere");
	}
	std::printf("player handling: climb, draw, shells and guard checked\n");
}

int main(int argc, char** argv)
{
	if (argc < 2) { std::fprintf(stderr, "usage: %s <fixtures dir>\n", argv[0]); return 2; }
	const std::string dir = argv[1];
	// run.sh passes this file's full path to the compiler, so the repository is two folders up
	const std::string here = __FILE__;
	const std::string root = here.substr(0, here.find_last_of('/')) + "/../..";
	const std::string make = "node \"" + root + "/tools/unreal-fixtures-player.mjs\" \"" + dir + "\"";
	if (std::system(make.c_str()) != 0) { std::printf("player fixtures failed\n"); return 1; }

	if (RunScenario(root + "/unreal/Tests/player_scenario.txt") != 0) return 1;
	std::ifstream web(dir + "/player_web.txt");
	std::string line, at;
	size_t i = 0;
	while (std::getline(web, line))
	{
		if (!line.empty() && line[0] == '#') at = line;
		Checks++;
		if (i >= Trace.size() || !SameLine(Trace[i], line)) Fail("scenario line " + std::to_string(i + 1) + " " + at + "\n  c++ " + (i < Trace.size() ? Trace[i] : "(end)") + "\n  web " + line);
		i++;
	}
	if (i != Trace.size() || i == 0) Fail("the scenario traces differ in length");

	RunMap(dir);
	RunTrigger(dir);
	RunHandling(dir);
	RunEffects(dir);
	RunRescue(dir);
	RunFeel(dir);
	std::printf("player: %ld checks, %ld failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
