// The plain C++ of the zombies, UI and audio folders: the horde's playback and clip choice, the HUD's
// logic against client/src/ui/logic.js, settings, and the sound mixer. Run by unreal/Tests/run.sh.
#include "Z1World.h"
#include "Z1Horde.h"
#include "Z1Motion.h"
#include "Z1Gore.h"
#include "Z1HudLogic.h"
#include "Z1HudModel.h"
#include "Z1Prefs.h"
#include "Z1Mixer.h"
#include "Z1HudExtras.h"
#include "Z1Icons.h"
#include "Z1HudData.gen.h"
#include "Z1Soundscape.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static int Passed = 0, Failed = 0;
#define OK(Cond) do { if (Cond) ++Passed; else { ++Failed; std::printf("FAIL line %d: %s\n", __LINE__, #Cond); } } while (0)
static bool Near(double A, double B, double Eps = 1e-6) { return std::fabs(A - B) <= Eps; }

static z1::ZombieRec Rec(int32_t Id, float X, float Z, uint8_t State = z1::Zs::WANDER,
	float Speed = 0.7f, uint8_t Type = z1::Zt::WALKER, uint8_t Flags = 0)
{
	z1::ZombieRec R{};
	R.Id = Id; R.X = X; R.Z = Z; R.State = State; R.Speed = Speed; R.Type = Type; R.Flags = Flags;
	return R;
}

static void Horde()
{
	using namespace z1;
	HordeSim Sim;
	std::vector<HordeInstance> Out;
	// a walker moving +x at 0.7 m/s, snapshots every 0.1 s
	double Now = 10.0;
	auto Feed = [&](int I)
	{
		ZombieSnapshot S;
		S.Time = 500.0 + I * 0.1; S.Full = true;
		S.List = {Rec(7, I * 0.07f, 5)};
		Sim.Apply(S, Now);
	};
	for (int I = 0; I < 30; ++I)
	{
		Feed(I);
		for (int F = 0; F < 6; ++F) { Sim.Step(1.f / 60, Now, 0, 1.6f, 0, Out); Now += 1.0 / 60; }
	}
	OK(Out.size() == 1 && Out[0].Id == 7);
	OK(Out[0].X > 1.7f && Out[0].X < 2.03f);    // played 0.12 s behind the newest position
	OK(Out[0].Clip == EZClip::Walk1 || Out[0].Clip == EZClip::Walk2 || Out[0].Clip == EZClip::Limp);
	OK(Out[0].Lod == 0 && Out[0].CastShadow);

	// running, attacking, crawling, lunging
	auto Settle = [&](ZombieRec R, HordeSim& H, std::vector<HordeInstance>& O)
	{
		double T = 0;
		for (int I = 0; I < 20; ++I)
		{
			ZombieSnapshot S; S.Time = I * 0.1; S.Full = true;
			ZombieRec Moved = R; Moved.X += R.Speed * static_cast<float>(I) * 0.1f;
			S.List = {Moved};
			H.Apply(S, T);
			for (int F = 0; F < 6; ++F) { H.Step(1.f / 60, T, 0, 1.6f, 0, O); T += 1.0 / 60; }
		}
	};
	{ HordeSim H; std::vector<HordeInstance> O; Settle(Rec(1, 0, 3, Zs::CHASE, 5.f, Zt::RUNNER), H, O); OK(O.size() == 1 && O[0].Clip == EZClip::Run); }
	{ HordeSim H; std::vector<HordeInstance> O; Settle(Rec(2, 0, 3, Zs::ATTACK, 0.f), H, O); OK(O[0].Clip == EZClip::Attack1 || O[0].Clip == EZClip::Attack2); }
	{ HordeSim H; std::vector<HordeInstance> O; Settle(Rec(3, 0, 3, Zs::CHASE, 0.5f, Zt::CRAWLER), H, O); OK(O[0].Clip == EZClip::Crawl); }
	{ HordeSim H; std::vector<HordeInstance> O; Settle(Rec(4, 0, 3, Zs::CHASE, 0.3f, Zt::WALKER, ZombieFlagLunge), H, O);
	  const auto L = H.TakeLunges(); OK(L.size() == 1 && L[0].Id == 4); OK(H.TakeLunges().empty()); }

	// death: the body falls once and stays, and a full snapshot without it doesn't remove it
	Sim.Kill(7, 2.2f, 0, 5, 0);
	Sim.Kill(7, 9, 9, 9, 0);
	OK(Sim.LiveCount() == 0 && Sim.CorpseCount() == 1);
	for (int F = 0; F < 180; ++F) { Sim.Step(1.f / 60, Now, 0, 1.6f, 0, Out); Now += 1.0 / 60; }
	OK(Out.size() == 1 && (Out[0].Clip == EZClip::Die1 || Out[0].Clip == EZClip::Die2));
	OK(Near(Out[0].ClipFraction, 1.0, 1e-3) && Near(Out[0].X, 2.2, 0.05) && Near(Out[0].PrevWeight, 0));
	{
		ZombieSnapshot S; S.Time = 600; S.Full = true; S.List = {Rec(7, 1, 1, Zs::DEAD, 0)};
		Sim.Apply(S, Now);
		OK(Sim.LiveCount() == 0 && Sim.CorpseCount() == 1);
	}
	// corpses are capped, but never removed while close
	HordeSim Many;
	Many.Settings().MaxCorpses = 3;
	for (int I = 0; I < 10; ++I) Many.Kill(I, I < 5 ? 100.f + I : 2.f + I, 0, 0, 0);
	Many.Step(0.016f, 0, 0, 1.6f, 0, Out);
	OK(Many.CorpseCount() == 5);

	// levels of detail by distance, nothing past the far limit
	HordeSim Far;
	ZombieSnapshot S; S.Time = 1; S.Full = true;
	S.List = {Rec(1, 5, 0), Rec(2, 20, 0), Rec(3, 60, 0), Rec(4, 200, 0), Rec(5, 500, 0)};
	Far.Apply(S, 1);
	Far.Step(0.016f, 1.2, 0, 1, 0, Out);
	OK(Out.size() == 4);
	std::sort(Out.begin(), Out.end(), [](const HordeInstance& A, const HordeInstance& B) { return A.Id < B.Id; });
	OK(Out[0].Lod == 0 && Out[1].Lod == 1 && Out[2].Lod == 2 && Out[3].Lod == 3 && !Out[2].CastShadow);
	// a partial snapshot keeps the others, a full one drops them
	ZombieSnapshot P; P.Time = 1.1; P.List = {Rec(1, 5, 0)};
	Far.Apply(P, 1.1); OK(Far.LiveCount() == 5);
	P.Full = true; Far.Apply(P, 1.2); OK(Far.LiveCount() == 1);

	// the far crowd: budgeted, only past the radius where bodies arrive one by one
	SwarmFrame W;
	for (int I = 0; I < 200; ++I) W.Cells.push_back({300.f + (I % 20) * 8.f, (I / 20) * 8.f, 100, 50, 0.f, -1.f});
	W.Cells.push_back({100, 0, 100, 0, 0, 0});
	Far.ApplySwarm(W, 5);
	Far.BuildCrowd(5.5, 0, 0, [](float, float) { return 2.5f; }, Out);
	OK(Out.size() > 5000 && Out.size() <= 6200);
	OK(std::all_of(Out.begin(), Out.end(), [](const HordeInstance& I) { return I.X > 250 && Near(I.Y, 2.5) && I.PrevRow < 0 && I.Lod == 3; }));
}

static void Timing()
{
	using namespace z1;
	HordeSim Sim;
	std::vector<HordeInstance> Out;
	ZombieSnapshot S; S.Full = true;
	for (int I = 0; I < 4000; ++I) S.List.push_back(Rec(I, static_cast<float>(I % 80), static_cast<float>(I / 80)));
	double Now = 0;
	for (int I = 0; I < 5; ++I) { S.Time = I * 0.1; Sim.Apply(S, Now); Now += 0.1; }
	const auto Start = std::chrono::steady_clock::now();
	for (int F = 0; F < 120; ++F) Sim.Step(1.f / 60, Now, 0, 1.6f, 0, Out);
	const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count() / 120;
	std::printf("horde step, 4000 live bodies: %.3f ms a frame on this cloud CPU (logic only, no drawing)\n", Ms);
	OK(Out.size() == 4000);
}

static std::vector<std::string> Split(const std::string& S, char By)
{
	std::vector<std::string> Out;
	std::stringstream In(S);
	for (std::string Part; std::getline(In, Part, By);) Out.push_back(Part);
	if (!S.empty() && S.back() == By) Out.emplace_back();
	return Out;
}
static z1::hud::Inventory ToInv(const std::string& S)
{
	z1::hud::Inventory Out;
	for (const std::string& Cell : Split(S, ','))
	{
		const size_t X = Cell.rfind('x');
		if (Cell == "-") Out.push_back({});
		else Out.push_back({Cell.substr(0, X), std::atoi(Cell.c_str() + X + 1), ""});
	}
	return Out;
}
static std::string InvText(const z1::hud::Inventory& Inv)
{
	std::string T;
	for (const auto& S : Inv) T += (T.empty() ? "" : ",") + (S.Empty() ? std::string("-") : S.Id + "x" + std::to_string(S.Count));
	return T;
}

// every row is an answer the browser build's own code gave
static void AgainstWeb(const std::string& File)
{
	using namespace z1::hud;
	std::ifstream In(File);
	int Rows = 0;
	for (std::string Line; std::getline(In, Line);)
	{
		const std::vector<std::string> C = Split(Line, '\t');
		if (C.empty()) continue;
		++Rows;
		const std::string& K = C[0];
		auto N = [&C](size_t I) { return std::atof(C[I].c_str()); };
		if (K == "bearing") OK(Near(Bearing(N(1)), N(2), 1e-9));
		else if (K == "turn") OK(Near(Turn(N(1), N(2)), N(3), 1e-9));
		else if (K == "bearingTo") OK(Near(BearingTo(N(1), N(2), N(3), N(4)), N(5), 1e-9));
		else if (K == "stripPos") OK(Near(StripPos(N(1)), N(2), 1e-12));
		else if (K == "roughly") OK(Roughly(N(1)) == C[2]);
		else if (K == "clock") OK(Clock(N(1)) == C[2]);
		else if (K == "compassName") OK(CompassName(N(1)) == C[2]);
		else if (K == "threat")
		{
			const Threat T = ThreatLevel(N(1), N(2), N(3));
			OK(Near(T.Level, N(4), 1e-9) && T.Index == static_cast<int>(N(5)) && std::string(T.Word) == C[6]);
		}
		else if (K == "vitals")
		{
			You Y; Y.Hp = N(1); Y.Food = N(2); Y.Water = N(3); Y.Infection = N(4); Y.Bleed = N(5); Y.Weight = N(6);
			std::string Ids;
			for (const auto& V : Vitals(Y)) Ids += (Ids.empty() ? "" : ",") + V.Id;
			OK(Ids == (C.size() > 7 ? C[7] : ""));
		}
		else if (K == "move")
		{
			const auto Got = MoveItem(ToInv(C[4]), static_cast<int>(N(1)), static_cast<int>(N(2)), static_cast<int>(N(3)));
			OK((Got ? InvText(*Got) : std::string("illegal")) == C[5]);
		}
		else if (K == "weight") OK(Near(WeightOf(ToInv(C[1])), N(2), 1e-5));
		else OK(false);
	}
	OK(Rows > 50);
}

static void Hud()
{
	using namespace z1::hud;
	OK(PromptText("Take", "Body of a walker") == "Take the body of a walker");
	OK(PromptText("Open", "Door") == "Open the door");
	OK(PromptText("Search", "Abandoned car") == "Search the abandoned car");
	OK(PromptText("", "Locked") == "Locked");
	OK(PromptText("Climb through", "Broken window") == "Climb through the broken window");
	OK(PromptText("Talk to", "Marta") == "Talk to Marta");
	OK(KeyLabel("KeyW") == "W" && KeyLabel("ShiftLeft") == "Shift" && KeyLabel("Digit3") == "3");
	OK(std::string(FindItem("rifle")->Name) == "Bolt Rifle 7.62" && !FindItem("nothing"));
	OK(DeathHeadline(2.25) == "You lasted 2 days and 6 hours");
	OK(DeathLine("the dead", 14) == "Killed by the dead. You put down 14 of them first.");

	HudModel M;
	M.Heard({"rifle", 260, 0, 100}, 0, 0, false);
	OK(M.Compass.Marks.size() == 1 && M.Compass.Marks[0].Strong && Near(M.Compass.Marks[0].Degrees, 180));
	M.Heard({"rifle", 260, 1, 101}, 0, 0, false);
	OK(M.Compass.Marks.size() == 1);
	M.Heard({"run", 16, 0, 0}, 0, 0, true);
	M.Step(0.016, 0, 0);
	OK(Near(M.Loud, 16, 0.01) && M.Strip.PulseCount() == 1);
	for (int I = 0; I < 40; ++I) M.Step(0.1, 0, 0);
	OK(M.Loud == 0 && M.Strip.PulseCount() == 0);
	M.Hurt(0, 1, 0, 30);
	OK(M.Flash > 0.5f && M.Arcs.size() == 1);
	for (int I = 0; I < 8; ++I) M.Toast("hello");
	OK(M.Toasts.size() == 5);
}

static void Settings()
{
	using namespace z1::settings;
	Store S;
	OK(S.Number("fov") == 70 && S.Text("view") == "third" && S.Text("quality") == "high");
	S.Set("quality", "low");
	OK(S.Text("shadows") == "low" && !S.Flag("ssao") && S.Number("render_scale") == 0.5);
	OK(S.Set("fov", "wide").empty() && S.Set("nonsense", 1.0).empty());
	OK(S.KeyFor("forward") == "KeyW" && S.KeyFor("pack") == "Tab");
	const std::string Lost = S.Rebind("forward", "KeyE");
	OK(Lost == "interact" && S.KeyFor("forward") == "KeyE" && S.KeyFor("interact").empty());
	S.ResetKeys();
	OK(S.KeyFor("forward") == "KeyW" && S.KeyFor("interact") == "KeyE");
}

static void Audio()
{
	using namespace z1::audio;
	Mixer M;
	M.Listener({0, 1.6f, 0}, "");
	const Path A = M.PathTo({0, 1.6f, 10}, 30), B = M.PathTo({0, 1.6f, 30}, 30), C = M.PathTo({0, 1.6f, 200}, 30);
	OK(A.Gain > B.Gain && B.Gain > C.Gain && C.Gain == 0);
	OK(M.PathTo({0, 1.6f, 100}, 150).Tier == ETier::Far && M.PathTo({0, 1.6f, 200}, 300).Tier == ETier::Distant);
	M.Raycast = [](const Vec3&, const Vec3&) { return 0.5f; };
	const Path Wall = M.PathTo({0, 1.6f, 10}, 30);
	OK(Wall.Blocked && Wall.Tier == ETier::Muffled && Wall.Gain < A.Gain);
	M.Raycast = nullptr;

	M.Play("pistol", {0, 1.6f, 900}, 30, 1);
	OK(M.TakeCues().empty());
	M.Sound({"car_alarm", {20, 0, 0}, 230, false});
	M.Sound({"car_alarm", {20.2f, 0, 0.1f}, 230, false});
	OK(M.Loops().size() == 1);
	M.Sound({"pistol", {1, 0, 1}, 150, true});
	M.Sound({"run", {1, 0, 1}, 16, false});
	OK(M.TakeCues().empty());

	Environment E;
	E.Zombies = {{1, 5, 0, 0, 3, 0}, {2, 40, 0, 0, 1, 0}};
	const HordeSummary H = SummarizeHorde(E.Zombies, {0, 0, 0});
	OK(H.Awake == 1 && H.AwakeNear == 1 && H.Near > 0.7f);
	E.Rain = 0.5f; E.Stamina = 10; E.Hp = 20; E.Tension = 0.5f; E.Agitation = 0.3f;
	for (int I = 0; I < 40; ++I) M.Update(0.05, E);
	OK(M.Beds().count("loop:horde_near") && M.Beds().count("loop:wind") && M.Beds().count("loop:rain") && M.Beds().count("loop:dread0"));
	OK(M.Beds().at("loop:horde_near").Level > 0.05f);
	const auto Cues = M.TakeCues();
	auto Has = [&](const char* N) { return std::any_of(Cues.begin(), Cues.end(), [&](const Cue& Q) { return Q.Name == N; }); };
	OK(Has("breath_in") && Has("heart"));

	M.Shot("rifle");
	OK(M.TakeCues().size() == 2 && M.DuckGain() < 0.3f);
	M.Sound({"explosion", {3, 0, 0}, 420, false});
	OK(M.WorldLowPassHz() < 10000 && M.RingGain() > 0);
	for (int I = 0; I < 200; ++I) M.Update(0.05, Environment());
	OK(M.WorldLowPassHz() > 15000 && M.DuckGain() > 0.99f);
	M.Update(2.0, Environment());
	OK(M.Loops().empty());

	OK(VoiceToSteal({1, 0.2f, 3}, 0.5f) == 1 && VoiceToSteal({1, 2}, 0.5f) == -1);
	// at most three zombie voices a pass, and they snarl when they first notice you
	Mixer V;
	Environment Calm;
	for (uint16_t I = 0; I < 20; ++I) Calm.Zombies.push_back({I, 5.f + I, 0, 0, 1, 0});
	V.Update(0.2, Calm); V.TakeCues();
	for (auto& Z : Calm.Zombies) Z.State = 2;
	V.Update(0.2, Calm);
	int Snarls = 0;
	for (const Cue& Q : V.TakeCues()) if (Q.Name == "z_alert") ++Snarls;
	OK(Snarls == 3);
}

static void Extras()
{
	using namespace z1::hud;
	OK(SplitPrompt("E: Open the gate").Cap && SplitPrompt("E: Open the gate").Text == "Open the gate");
	OK(SplitPrompt("Talk to Mara").Cap && SplitPrompt("Close the door").Cap);
	OK(!SplitPrompt("Wall: something is in the way").Cap && !SplitPrompt("On your shoulder. G puts it down").Cap);
	OK(UseLabel("food", "Canned Beans") == "Eating canned beans" && UseLabel("med", "Bandage") == "Using bandage");
	OK(StartsUse("eat", "food") && StartsUse("bandage", "med") && !StartsUse("bandage", "food") && !StartsUse("reload", "weapon"));
	OK(Near(TagAlpha(0), 1) && Near(TagAlpha(20), 0.9, 1e-5) && Near(TagAlpha(45), 0.275, 1e-5));
	OK(WakeLabel("Bedroll", 8, 90) == "bedroll");
	OK(WakeLabel("Log Shelter", 260, 90).rfind("log shelter, ", 0) == 0);
}

static void Carriage()
{
	using namespace z1;
	HordeInstance I;
	I.Id = 5; I.Clip = EZClip::Walk1; I.State = Zs::WANDER;
	// the same body carries itself the same way, another one differently
	OK(TraitsOf(5).Stride == TraitsOf(5).Stride && TraitsOf(5).Width != TraitsOf(6).Width);
	int Different = 0;
	for (int Id = 0; Id < 100; ++Id)
	{
		const Traits T = TraitsOf(Id);
		OK(T.Width >= 0.92f && T.Width <= 1.1f && T.Stride >= 0.82f && T.Stride <= 1.22f && T.LookPeriod >= 4 && std::fabs(T.Side) == 1);
		if (std::fabs(T.Slouch - TraitsOf(Id + 1).Slouch) > 0.5f) ++Different;
	}
	OK(Different > 75);

	MotionSim Sim;
	float Most = 0, Slowest = 1;
	for (int F = 0; F < 60 * 25; ++F)
	{
		const Motion M = Sim.Step(I, 100 + F / 60.0);
		OK(std::fabs(M.Lean) < 40 && std::fabs(M.Roll) < 30 && std::fabs(M.Height) < 0.2f);
		Most = std::max(Most, M.Lean);
		Slowest = std::min(Slowest, M.GaitRate);
	}
	OK(Slowest < 0.5f && Most > TraitsOf(5).Slouch + 15);      // it stumbles now and then

	// shot from the front in the right shoulder: rocks back, turns, then settles
	I.Yaw = 0; I.X = 0; I.Z = 0;                               // facing +z, its right is -x
	std::vector<HordeInstance> Bodies = {I};
	Sim.Clear();
	Sim.Step(I, 200);
	const Motion Before = Sim.Step(I, 200.05);
	OK(Sim.Hit(Bodies, -0.2f, 0, 0, -1, false, 200.05) == 5);
	const Motion After = Sim.Step(I, 200.05);
	OK(After.Lean < Before.Lean - 10 && After.Forward < -0.1f && After.Twist > Before.Twist + 15);
	const Motion Later = Sim.Step(I, 202);
	OK(std::fabs(Later.Forward) < 1e-6f);
	OK(Sim.Hit(Bodies, 9, 9, 0, -1, false, 202) == -1);

	// only those attacking at the door throw themselves at it
	OK(Sim.Bash(Bodies, 0, 1, 203) == 0);
	Bodies[0].State = Zs::ATTACK; Bodies[0].Clip = EZClip::Attack1;
	OK(Sim.Bash(Bodies, 0, 1, 203) == 1);
	float Shove = 0;
	for (int F = 0; F < 60; ++F) Shove = std::max(Shove, Sim.Step(Bodies[0], 203 + F / 60.0).Forward);
	OK(Shove > 0.2f);

	// a climb lifts the body over and sets it down again
	I.Clip = EZClip::Climb; I.State = Zs::CLIMB;
	Sim.Clear();
	Sim.Step(Bodies[0], 300);
	float High = 0;
	for (int F = 0; F < 90; ++F) High = std::max(High, Sim.Step(I, 300.01 + F / 60.0).Height);
	OK(High > 0.7f && std::string(Sim.Step(I, 302).Clip) == "crawl");

	// stride lengths follow the recording, so feet keep to the ground
	OK(LoopMetres("walk", 2.6f, 1.2f) == 1.67f && LoopMetres("walk", 1.07f, 1.2f) == 1.26f);
	OK(LoopMetres("limp", 2.53f, 1.1f) == 1.9f && LoopMetres("run", 0.8f, 2.4f) == 1.97f);
	OK(LoopMetres("walk", 0.f, 1.2f) == 1.2f && LoopMetres("crawl", 1.6f, 0.9f) == 0.9f);

	// up close one that is after you turns to you and hunches in; far off or asleep it does not
	{
		HordeInstance C{};
		C.State = Zs::CHASE; C.Clip = EZClip::Walk1; C.Seed = 0.2f;   // at the origin, facing +z
		Motion Near, Far, Asleep, Left;
		Menace(Near, C, 0.f, 1.f, 10.0);
		Menace(Far, C, 0.f, 20.f, 10.0);
		OK(Near.Lean > 5.f && std::fabs(Near.Twist) < 3.f && Far.Lean == 0.f && Far.Twist == 0.f);
		Menace(Left, C, 1.f, 0.2f, 10.0);   // +x is to its left: it twists left
		OK(Left.Twist < -25.f);
		C.State = Zs::DORMANT;
		Menace(Asleep, C, 0.f, 1.f, 10.0);
		OK(Asleep.Lean == 0.f);
	}

	// an upstairs window: found from arm's length, facing out, and never from the ground floor
	{
		// one house of one room, two storeys, its south wall a window upstairs and down
		z1::World W;
		W.NodeCount = MAP_N * MAP_N + 1;
		W.Edges.assign(static_cast<size_t>(W.NodeCount) * 4, Edge::WALL);
		W.Flags.assign(W.NodeCount, 0);
		W.Ramp.assign(W.NodeCount, 0);
		W.BOf.assign(W.NodeCount, -1);
		z1::Building B;
		B.Cx = MAP_HALF; B.Cz = MAP_HALF; B.W = 1; B.D = 1; B.Floors = 2; B.NodeBase = MAP_N * MAP_N;
		W.Buildings.push_back(B);
		const int32_t Down = W.BNode(B, 0, 0, 0), Up = W.BNode(B, 1, 0, 0);
		W.BOf[Down] = 0; W.BOf[Up] = 0;
		W.Edges[Down * 4 + 2] = Edge::WINDOW; W.Edges[Up * 4 + 2] = Edge::WINDOW;
		const double Y = 3.2, Yaw = 0;   // facing +z, at the window
		OK(z1::hud::UpstairsWindow(W, 0.5, Y, 0.7, Yaw) == 1);
		OK(z1::hud::UpstairsWindow(W, 0.5, 0.0, 0.7, Yaw) == 0);        // the ground floor needs no hint
		OK(z1::hud::UpstairsWindow(W, 0.5, Y, 0.7, 3.14159) == 0);      // back to it
		OK(z1::hud::UpstairsWindow(W, 0.5, Y, 0.05, Yaw) == 0);         // across the room
		W.Edges[Up * 4 + 2] = Edge::WINDOW_BROKEN;
		OK(z1::hud::UpstairsWindow(W, 0.5, Y, 0.7, Yaw) == 2);
	}

	// kinds are told apart, legs go from under, arms spin the body, and a heap is clawed up
	{
		MotionSim Kinds;
		HordeInstance K{};
		K.Id = 41; K.State = Zs::WANDER; K.Clip = EZClip::Walk1;
		K.Type = Zt::WALKER; const Motion Walker = Kinds.Step(K, 10);
		K.Type = Zt::BRUTE; const Motion Brute = Kinds.Step(K, 10);
		K.Type = Zt::SCREAMER; const Motion Thin = Kinds.Step(K, 10);
		OK(Brute.Size > 1.15f && Brute.Width > Walker.Width * 1.25f && Thin.Width < Walker.Width);
		OK(LookFor(Zt::BRUTE, 1, 6) == 2 && LookFor(Zt::SCREAMER, 0, 6) == 1 && LookFor(Zt::WALKER, 7, 6) == 1 && LookFor(Zt::WALKER, 3, 0) == 0);

		K.Type = Zt::WALKER; K.Clip = EZClip::Idle; K.State = Zs::ALERT;
		std::vector<HordeInstance> Near = {K};
		MotionSim Plain, Struck;
		Plain.Step(K, 20); Struck.Step(K, 20);
		OK(Struck.Hit(Near, 0, 0, 0, -1, false, 20, PartLegs) == 41);
		OK(Struck.Step(K, 20.05).Height < Plain.Step(K, 20.05).Height - 0.15f);
		MotionSim Left, Right;
		Left.Step(K, 30); Right.Step(K, 30);
		Left.Hit(Near, 0, 0, 0, -1, false, 30, PartArmL);
		Right.Hit(Near, 0, 0, 0, -1, false, 30, PartArmR);
		OK(Left.Step(K, 30.05).Twist * Right.Step(K, 30.05).Twist < 0 || std::fabs(Left.Step(K, 30.05).Twist - Right.Step(K, 30.05).Twist) > 30.f);

		MotionSim Heap;
		K.Clip = EZClip::Climb; K.State = Zs::CLIMB;
		Heap.Step(K, 40);
		Heap.Step(K, 40.1);
		const Motion Scramble = Heap.Step(K, 45);
		OK(std::string(Scramble.Clip) == "crawl" && Scramble.Lean < -20.f && Scramble.Height > 0.1f);
	}

	// marks on a door grow as it gives, then leave planks; a lost arm flies and lands
	{
		std::vector<Splint> One, Two, Three;
		WearPieces(100, 0, 1, 0.5f, 0.f, 0.5f, One);
		WearPieces(100, 0, 2, 0.5f, 0.f, 0.5f, Two);
		WearPieces(100, 1, 3, 0.5f, 0.f, 0.5f, Three);
		OK(One.size() == 6 && Two.size() > One.size() && Three.size() == 5);
		bool OnIt = true;
		for (const Splint& S : One) OnIt = OnIt && std::fabs(S.Z) < 0.1f && S.X > 0.f && S.X < 1.f && S.Y > 0.4f && S.Y < 2.f;
		for (const Splint& S : Three) OnIt = OnIt && S.Y < 0.2f && std::fabs(S.X - 1.f) < 0.9f;
		OK(OnIt);
		Gib G = NewGib(3, 0, 0, 0, 0, false, true, 100);
		OK(G.Y > 1.f);
		for (int F = 0; F < 120; ++F) StepGib(G, 1.f / 60.f, 100 + F / 60.0);
		OK(G.Y == G.Floor && std::hypot(G.X, G.Z) > 0.3f && !StepGib(G, 0.016f, 110));
	}

	// the dead lie as their clip has them
	I.Clip = EZClip::Die1;
	const Motion Dead = Sim.Step(I, 303);
	OK(Dead.Lean == 0 && Dead.Roll == 0 && Dead.Forward == 0);
	OK(Sim.Size() == 1);
	Sim.Forget(400);
	OK(Sim.Size() == 0);

	// shot in the face, a body that just died goes over backwards
	HordeSim Horde;
	ZombieSnapshot S; S.Time = 1; S.Full = true; S.List = {Rec(9, 0, 3)};
	Horde.Apply(S, 1);
	std::vector<HordeInstance> Out;
	Horde.Step(0.016f, 1.2, 0, 1.6f, 0, Out);
	Horde.Kill(9, 0, 0, 3, 0);
	OK(Horde.FallAway(0, 3, 0, -1));
	Horde.Step(0.016f, 1.25, 0, 1.6f, 0, Out);
	OK(Out.size() == 1 && Out[0].Clip == EZClip::Die2);
	OK(Horde.FallAway(0, 3, 0, 1));
	Horde.Step(0.016f, 1.3, 0, 1.6f, 0, Out);
	OK(Out[0].Clip == EZClip::Die1);
	for (int F = 0; F < 60; ++F) Horde.Step(0.016f, 1.3 + F * 0.016, 0, 1.6f, 0, Out);
	OK(!Horde.FallAway(0, 3, 0, -1));                          // long since down
}

static void Icons()
{
	// every item the server knows has a picture, and every stroke stays inside its square
	for (const auto& Row : z1::data::Items)
	{
		const auto Strokes = z1::hud::Icon(Row.Id, Row.Kind);
		bool Inside = !Strokes.empty();
		for (const z1::hud::Stroke& S : Strokes)
			for (const float V : {S.X0, S.Y0, S.X1, S.Y1, S.Width}) Inside = Inside && V >= 0 && V <= 1;
		OK(Inside);
	}
	OK(!z1::hud::Icon("something_new", "").empty());
}

static void Soundscape()
{
	using namespace z1::audio;
	Footsteps F;
	F.See(1, {0, 0, 5}, 1.f);
	OK(F.Due({0, 1.6f, 0}, 20, 7).empty());
	for (int I = 1; I <= 4; ++I) F.See(1, {I * 0.2f, 0, 5}, 1.f);
	OK(F.Due({0, 1.6f, 0}, 20, 7).size() == 1);           // 0.8 m covered
	OK(F.Due({0, 1.6f, 0}, 20, 7).empty());               // and counted once
	F.See(1, {30, 0, 5}, 1.f);                            // a jump is not walking
	OK(F.Due({0, 1.6f, 0}, 100, 7).empty());
	F.See(1, {31, 0, 5}, 1.f);
	OK(F.Due({0, 1.6f, 0}, 20, 7).empty());               // too far to hear
	OK(F.Where(1) && Near(F.Where(1)->X, 31) && F.All().size() == 1 && F.Ids().size() == 1);
	F.Forget(1);
	OK(F.Ids().empty() && !F.Where(1));
	OK(MoveFromSpeed(1.5f) == 1 && MoveFromSpeed(3.f) == 2 && MoveFromSpeed(5.6f) == 3);
	OK(SurfaceName(true, "house", 1) == "water" && SurfaceName(false, "house", 1) == "wood" && SurfaceName(false, "tower", 0) == "concrete");
	OK(SurfaceName(false, "", 2) == "asphalt" && SurfaceName(false, "", 3) == "dirt" && SurfaceName(false, "", 0) == "grass");
	OK(ImpactKind("barn", 1, "grass", false) == "wood" && ImpactKind("", 0.1f, "asphalt", false) == "hard");
	OK(ImpactKind("", 1.2f, "grass", true) == "metal" && ImpactKind("", 1.2f, "grass", false) == "wood");
	OK(Near(CityAt(34, -46), 1) && Near(CityAt(-700, 600), 0));
	OK(Near(Agitation({{1.f, 0, 0, 20}}, 0, 0), 1) && Near(Agitation({{1.f, 500, 0, 20}}, 0, 0), 0) && Near(Agitation({}, 0, 0), 0));
	HordeSummary H;
	OK(Near(Tension(H, 0, false, 100), 0) && Near(Tension(H, 0, true, 10), 0.27, 1e-5));
	Vec3 Pass;
	OK(WhizzAt({0, 1.6f, -20}, {0, 0, 1}, {0, 1.6f, 20}, {1, 1.6f, 0}, Pass) && Near(Pass.Z, 0, 1e-4));
	OK(!WhizzAt({0, 1.6f, -20}, {0, 0, 1}, {0, 1.6f, -5}, {1, 1.6f, 0}, Pass));   // stopped short of you
	OK(!WhizzAt({0, 1.6f, -20}, {0, 0, 1}, {0, 1.6f, 20}, {6, 1.6f, 0}, Pass));   // passed well wide
	OK(HitsBody({0, 1.6f, 0}, {0, 0, 1}, 50, {{0.2f, 0, 10}}));
	OK(!HitsBody({0, 1.6f, 0}, {0, 0, 1}, 5, {{0.2f, 0, 10}}) && !HitsBody({0, 1.6f, 0}, {0, 0, 1}, 50, {{2, 0, 10}}));
	// a horde far off is heard in the distant bed only
	const HordeSummary Far = SummarizeHorde({}, {0, 0, 0}, {{300, 0, 40}});
	OK(Far.Far > 0 && Near(Far.Near, 0) && Far.Awake == 0);
	Mixer M;
	M.Listener({0, 1.6f, 0}, std::string());
	M.Fire({5, 0, 0}, 3);
	Environment E;
	M.Update(0.1, E);
	OK(M.Loops().size() == 1 && M.Loops().begin()->second.Name == "loop:fire");
}

int main()
{
	// the cases are written fresh from the JavaScript each run; __FILE__ is absolute when run.sh builds this
	const std::string Here = __FILE__;
	const std::string Root = Here.substr(0, Here.rfind("/unreal/Tests/"));
	const std::string Out = Root + "/unreal/Intermediate/z1-test";
	const std::string Make = "mkdir -p \"" + Out + "\" && node \"" + Root + "/tools/unreal-fixtures-zombies.mjs\" \"" + Out + "\"";
	OK(std::system(Make.c_str()) == 0);

	Horde(); Timing(); AgainstWeb(Out + "/ui_cases.tsv"); Hud(); Settings(); Audio(); Extras(); Carriage(); Icons(); Soundscape();
	std::printf("zombies/ui/audio: %d passed, %d failed\n", Passed, Failed);
	return Failed ? 1 : 0;
}
