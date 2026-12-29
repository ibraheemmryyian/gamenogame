// Animals, birds, scenes and the small life of a place: against shared/wildlife.js where they must agree, and for
// things that would look wrong. Run by unreal/Tests/run.sh.
#include "Z1Wild.h"
#include "Z1WildAir.h"
#include "Z1WildModels.h"
#include "Z1Sky.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using namespace z1::wild;
static int Passed = 0, Failed = 0;
#define OK(Cond) do { if (Cond) ++Passed; else { ++Failed; std::printf("FAIL line %d: %s\n", __LINE__, #Cond); } } while (0)
static bool Near(double A, double B, double E) { return std::fabs(A - B) <= E; }
static double Flat(double, double) { return 0.0; }

static void Shapes(const std::map<std::string, std::vector<std::string>>& Js)
{
	OK((Js.at("animals") == std::vector<std::string>{"deer", "boar", "rabbit", "fox", "dog", "rat"}));
	OK((Js.at("flocks") == std::vector<std::string>{"starling", "crow", "pigeon", "duck"}));
	OK((Js.at("scenes") == std::vector<std::string>{"camp", "stand", "graves", "roadblock", "hunter", "triage"}));
	OK(Js.at("beast").back() == "6" && Js.at("bird").back() == "4");
	const auto Sound = [](const Mesh& M, int32_t Most)
	{
		if (M.Triangles() > Most) std::printf("  %d triangles, at most %d\n", M.Triangles(), Most);
	OK(M.Triangles() > 0 && M.Triangles() <= Most);
		int32_t Wrong = 0, Bad = 0;
		for (int32_t T = 0; T < M.Triangles(); ++T)
		{
			const Vert &A = M.Verts[M.Tris[T * 3]], &B = M.Verts[M.Tris[T * 3 + 1]], &C = M.Verts[M.Tris[T * 3 + 2]];
			const double Ux = B.X - A.X, Uy = B.Y - A.Y, Uz = B.Z - A.Z, Vx = C.X - A.X, Vy = C.Y - A.Y, Vz = C.Z - A.Z;
			// wound for Unreal: the cross product points away from the way the face looks
			if ((Uy * Vz - Uz * Vy) * (A.Nx + B.Nx + C.Nx) + (Uz * Vx - Ux * Vz) * (A.Ny + B.Ny + C.Ny) + (Ux * Vy - Uy * Vx) * (A.Nz + B.Nz + C.Nz) > 1e-6) ++Wrong;
		}
		for (const Vert& V : M.Verts)
			if (!std::isfinite(V.X + V.Y + V.Z + V.Nx + V.Ny + V.Nz + V.R + V.G + V.B + V.Rough) || !Near(V.Nx * V.Nx + V.Ny * V.Ny + V.Nz * V.Nz, 1, 0.02) || V.R < 0 || V.G < 0 || V.B < 0) ++Bad;
		OK(Bad == 0);
		OK(Wrong * 50 <= M.Triangles());   // a cloth folded over itself may have a few
	};
	for (int32_t K = 0; K < 6; ++K)
	{
		int32_t Whole[LODS] = {0, 0, 0};
		for (int32_t Lod = 0; Lod < LODS; ++Lod) for (int32_t P = 0; P < PART_COUNT; ++P) for (int32_t V = 0; V < VARIANTS; ++V)
		{
			const Mesh M = BeastPart(static_cast<Beast>(K), static_cast<Part>(P), V, Lod);
			Sound(M, 12000);
			Whole[Lod] += V == 0 ? M.Triangles() * (P >= 3 ? 2 : 1) : 0;
		}
		OK(Whole[0] < 18000 && Whole[1] < 5000 && Whole[2] < 1500);
	}
	for (int32_t K = 0; K < 4; ++K) for (int32_t P = 0; P < 4; ++P) for (int32_t Lod = 0; Lod < 3; ++Lod) Sound(BirdShape(static_cast<Bird>(K), static_cast<BirdPart>(P), Lod), Lod == 0 ? 5000 : (Lod == 1 ? 1300 : 300));
	for (int32_t K = 0; K < 6; ++K) Sound(SceneShape(static_cast<Scene>(K)), 14000);
	for (int32_t K = 0; K < 3; ++K) Sound(MoteShape(static_cast<Mote>(K)), 200);
	for (int32_t K = 0; K < 2; ++K) Sound(BloodShape(K), 400);
	for (int32_t K = 0; K < static_cast<int32_t>(Print::Count); ++K) Sound(PrintShape(static_cast<Print>(K)), 200);
	// as tall as the server's bullets think they are (the head may stand above that)
	for (int32_t K = 0; K < 6; ++K)
	{
		const Frame& F = FrameOf(static_cast<Beast>(K));
		OK(F.Stand / 100 < std::atof(Js.at("tall " + Js.at("animals")[K])[0].c_str()));
		OK(F.Shoulder.X > 0 && F.Hip.X < 0 && F.Knee.Z < F.Shoulder.Z && F.Hock.Z < F.Hip.Z);
	}
}

static double Lowest(const Piece (&P)[PIECES], Beast K)
{
	double Low = 1e9;
	for (const Piece& Q : P) { const Mesh M = BeastPart(K, Q.What, 1, 2); for (const Vert& V : M.Verts) Low = std::min(Low, Q.At.At({V.X, V.Y, V.Z}).Z); }
	return Low;
}

static void Beasts()
{
	// the turn of a body agrees with the game: yaw 0 looks along +z, which is Unreal's +Y
	Animal A;
	A.Mood[0] = 0; A.Mood[2] = 1;
	Piece P[PIECES];
	Pose(A, 1, P);
	OK(Near(P[0].At.X.X, 0, 1e-3) && Near(P[0].At.X.Y, 1, 1e-2));
	// feet about on the ground, whatever it does (a leaping rabbit is in the air, folded legs may sink a little)
	for (int32_t K = 0; K < 6; ++K)
	{
		const double Tall = FrameOf(static_cast<Beast>(K)).Stand;
		for (int32_t S = 0; S < 7; ++S) for (int32_t I = 0; I < 12; ++I)
		{
			Animal B;
			B.Kind = static_cast<Beast>(K); B.Phase = I / 12.0;
			B.Mood[0] = 0; B.Mood[S] = 1;
			B.Speed = S == 1 ? 1.2 * Tall / 80 : (S == 3 ? 8 * Tall / 80 : 0);
			Pose(B, I * 0.7, P);
			const double Low = Lowest(P, B.Kind);
			if (!(Low > -0.32 * Tall && Low < 0.65 * Tall)) std::printf("  beast %d state %d phase %d lowest %.1f of %.1f\n", K, S, I, Low, Tall);
			OK(Low > -0.32 * Tall && Low < 0.65 * Tall);
			for (const Piece& Q : P) OK(std::isfinite(Q.At.O.X + Q.At.O.Y + Q.At.O.Z + Q.At.X.X + Q.At.Z.Z));
		}
		PoseDead(static_cast<Beast>(K), 0, 0, 0, 0.4, 1, false, P);
		const double Low = Lowest(P, static_cast<Beast>(K));
		if (!(Low > -0.30 * Tall && Low < 0.15 * Tall)) std::printf("  dead %d lowest %.1f of %.1f\n", K, Low, Tall);
		OK(Low > -0.30 * Tall && Low < 0.15 * Tall);
	}

	// follows the server smoothly: five messages a second, sixty frames
	Herd H;
	double Worst = 0, Lx = 0, Lz = 0;
	bool First = true;
	for (int32_t F = 0; F < 600; ++F)
	{
		const double T = F / 60.0;
		if (F % 12 == 0) H.Hear({7, 0, static_cast<int32_t>(std::lround(std::sin(T * 0.4) * 250)), static_cast<int32_t>(std::lround(-std::cos(T * 0.4) * 250)), static_cast<int32_t>(std::lround(std::atan2(std::cos(T * 0.4), std::sin(T * 0.4)) * 100)), 3, 100}, T);
		H.Update(T, 1 / 60.0, Flat);
		const Animal& Q = H.All().at(7);
		if (!First && F > 60) { Worst = std::max(Worst, std::fabs(std::hypot(Q.X - Lx, Q.Z - Lz) * 60 - 10)); OK(std::hypot(Q.X - std::sin(T * 0.4) * 25, Q.Z + std::cos(T * 0.4) * 25) < 1.2); }
		First = false; Lx = Q.X; Lz = Q.Z;
	}
	OK(Worst < 4);
	OK(H.Footfalls.size() > 20 && H.Footfalls.size() < 90);
	H.Hear({}, 11);
	OK(H.All().empty());
	H.Hear({1, 99, 0, 0, 0, 0, 0, 2, 1, 5, 5, 0}, 11);   // an animal we do not know, and a cut-off one
	OK(H.All().empty());
}

static void BirdsOf(const std::vector<std::vector<std::string>>& Flights)
{
	for (const auto& R : Flights)
	{
		const auto N = [&R](size_t I) { return std::atof(R[I].c_str()); };
		Birds B;
		B.Kind = static_cast<Bird>(std::atoi(R[0].c_str())); B.State = Flock::Fly; B.Start = 0; B.Seconds = 10;
		B.X0 = N(1); B.Y0 = N(2); B.Z0 = N(3); B.X = N(4); B.Y = N(5); B.Z = N(6);
		const V3 M = Middle(B, N(7) * 10);
		OK(Near(M.X, N(8), 1e-5) && Near(M.Y, N(9), 1e-5) && Near(M.Z, N(10), 1e-5));
	}
	OK(Flights.size() == 20);

	// no bird jumps when a flock goes up, on the way, or when it comes down
	Flocks F;
	Birds B;
	B.Id = 31; B.Kind = Bird::Starling; B.Count = 20; B.State = Flock::Feed; B.X = 5; B.Z = 5; B.R = 4;
	F.Set(B);
	Birds Up = B;
	Up.State = Flock::Fly; Up.To = Flock::Perch; Up.Line = true; Up.X0 = 5; Up.Z0 = 5; Up.X = 70; Up.Y = 9; Up.Z = 20; Up.R = 6; Up.Start = 2; Up.Seconds = 6; Up.Up = true;
	Birds Down = Up;
	Down.State = Flock::Perch;
	std::vector<V3> Last(20);
	double Most = 0;
	for (int32_t K = 0; K < 60 * 10; ++K)
	{
		const double T = K / 60.0;
		if (K == 120) F.Set(Up);
		if (K == 480) F.Set(Down);
		for (int32_t I = 0; I < 20; ++I)
		{
			const Wing W = PoseBird(F.All.at(31), I, T, Flat);
			OK(W.At.O.Z >= -1 && std::isfinite(W.Beat));
			if (K > 0) Most = std::max(Most, std::hypot(std::hypot(W.At.O.X - Last[I].X, W.At.O.Y - Last[I].Y), W.At.O.Z - Last[I].Z) * 60 / 100);
			Last[I] = W.At.O;
			if (K == 60 || K == 540) OK(W.Folded);
		}
	}
	if (Most > 40) std::printf("  fastest bird %.1f m/s\n", Most);
	OK(Most < 40);
}

static void TheAir(const std::map<std::string, std::vector<std::string>>& Js)
{
	// every voice and every cry has a sound
	const std::vector<std::string>& Have = Js.at("sounds");
	const auto Has = [&Have](const std::string& N) { return std::find(Have.begin(), Have.end(), N) != Have.end(); };
	for (const std::string& N : VoiceNames()) OK(Has(N));
	for (const std::string& N : Js.at("cries")) OK(Has(N));
	for (const char* N : {"butcher", "rummage", "hoof", "paw"}) OK(Has(N));

	Place Wood; Wood.Trees = 0.8; Wood.Hour = 7;
	Place Night = Wood; Night.Hour = 23.5;
	Place Street; Street.Paved = 0.8; Street.Built = 0.4; Street.Hour = 23.5; Street.Wind = 0.9;
	OK(Air::Rate("songbird", Wood) > 0.2 && Air::Rate("songbird", Night) < 0.02);
	OK(Air::Rate("cricket", Night) > 0.1 && Air::Rate("cricket", Wood) < 0.02);
	OK(Air::Rate("owl", Night) > 0 && Air::Rate("owl", Wood) < 0.002);
	OK(Air::Rate("shutter", Street) > 0 && Air::Rate("can_roll", Street) > 0 && Air::Rate("shutter", Night) < 1e-9);
	Place Wet = Wood; Wet.Rain = 0.9; Wet.Wet = 1; OK(Air::Rate("songbird", Wet) < 1e-6 && Fireflies(Wet) <= 0 && Butterflies(Wet) <= 0);
	for (const auto& [Kind, Name] : std::vector<std::pair<const char*, const char*>>{{"works", "chain_clang"}, {"village", "wind_chime"}, {"airfield", "halyard"}, {"station", "halyard"}, {"quarry", "stone_fall"}, {"landing", "boat_knock"}, {"orchard", "apple_drop"}})
	{
		Place There = Wood; There.Wind = 0.4; OK(Air::Rate(Name, There) < 1e-9);
		There.Site = Kind; OK(Air::Rate(Name, There) > 0.01 && Air::Rate(Name, There) < 0.3);
	}
	Place Afraid = Wood; Afraid.Danger = 1; OK(Air::Rate("songbird", Afraid) < 1e-9);
	Place Shore = Night; Shore.Water = 0.4; OK(Air::Rate("frog", Shore) > 0.1 && Air::Rate("frog", Night) < 1e-9);
	Place In = Night; In.Indoors = true; In.Wet = 1; OK(Air::Rate("cricket", In) <= 0 && Air::Rate("drip", In) > 0.1);
	Place Noon = Wood; Noon.Hour = 13; Noon.Trees = 0.2; OK(Fireflies(Night) > 0.5 && Fireflies(Noon) <= 0 && Butterflies(Noon) > 0.5 && Butterflies(Night) <= 0);

	// crickets sing, stop when somebody walks up to them, and start again
	const auto Count = [](Air& W, const Place& P, const std::vector<std::pair<double, double>>& Crowd, double From, double To, const char* Name)
	{
		int32_t N = 0;
		std::vector<Voice> Out;
		for (double T = From; T < To; T += 0.25) { Out.clear(); W.Listen(P, Crowd, T, Out); for (const Voice& V : Out) { N += V.Name == Name ? 1 : 0; OK(std::hypot(V.X - P.X, V.Z - P.Z) < 45); } }
		return N;
	};
	Air W;
	Place Field; Field.Hour = 23; Field.Wind = 0.1;
	const int32_t Alone = Count(W, Field, {}, 0, 120, "cricket");
	std::vector<std::pair<double, double>> Walkers;
	for (int32_t X = -20; X <= 20; X += 5) for (int32_t Z = -20; Z <= 20; Z += 5) Walkers.push_back({X, Z});
	const int32_t Trodden = Count(W, Field, Walkers, 120, 180, "cricket");
	const int32_t Again = Count(W, Field, {}, 200, 320, "cricket");
	if (!(Alone > 60 && Trodden < 3 && Again > 40)) std::printf("  crickets %d, %d, %d\n", Alone, Trodden, Again);
	OK(Alone > 60 && Alone < 600 && Trodden < 3 && Again > 40);
	// a shot silences the wood
	Air S;
	const int32_t Before = Count(S, Wood, {}, 0, 120, "songbird");
	S.Hush(120, 25);
	OK(Before > 15 && Count(S, Wood, {}, 120, 144, "songbird") == 0);
	OK(Count(S, Wood, {}, 150, 270, "songbird") > 10);

	// things in the air stay where they are when you walk: only the far ones change
	int32_t Moved = 0;
	for (int32_t I = 0; I < 40; ++I)
	{
		const Drift A = Wander(Mote::Firefly, I, 0, 0, 17, 5), B = Wander(Mote::Firefly, I, 1.5, 0, 17, 5);
		Moved += std::hypot(A.X - B.X, A.Z - B.Z) > 0.01 ? 1 : 0;
		OK(std::fabs(A.X) < 22 && std::fabs(A.Z) < 22 && A.Up > 0.05);
	}
	OK(Moved <= 6);
}

int main(int Argc, char** Argv)
{
	if (Argc < 2) return 2;
	const std::string Dir = Argv[1], Tool = std::string("node \"") + __FILE__ + "/../../../tools/unreal-fixtures-wildlife.mjs\" \"" + Dir + "\"";
	if (!std::ifstream(Dir + "/wildlife.txt") && std::system(Tool.c_str()) != 0) { std::printf("no fixtures\n"); return 1; }
	std::map<std::string, std::vector<std::string>> Js;
	std::vector<std::vector<std::string>> Flights;
	std::ifstream In(Dir + "/wildlife.txt");
	for (std::string Row; std::getline(In, Row);)
	{
		std::istringstream S(Row);
		std::string Key, W;
		S >> Key;
		if (Key == "tall") { S >> W; Key += " " + W; }
		std::vector<std::string> V;
		while (S >> W) V.push_back(W);
		if (Key == "flight") Flights.push_back(V);
		else if (Key == "weather")   // the server works the weather out by itself: it must be the one you see
		{
			const z1::sky::Conditions C = z1::sky::At(static_cast<uint32_t>(std::stoul(V[0])), std::stoi(V[1]), std::stod(V[2]));
			OK(Near(C.Cloud, std::stod(V[3]), 1e-6) && Near(C.Fog, std::stod(V[4]), 1e-6) && Near(C.Rain, std::stod(V[5]), 1e-6) && Near(C.Wind, std::stod(V[6]), 1e-6) && Near(C.Wet, std::stod(V[7]), 1e-6));
		}
		else Js[Key] = V;
	}
	OK(Js.count("animals") == 1);
	if (Failed) return 1;
	Shapes(Js);
	Beasts();
	BirdsOf(Flights);
	TheAir(Js);
	std::printf("wildlife: %d passed, %d failed\n", Passed, Failed);
	return Failed ? 1 : 0;
}
