// Checks the plain C++ rules against answers from the JavaScript code. Not part of the Unreal build.
// usage: unreal/Tests/run.sh
#include "Z1World.h"
#include "Z1Protocol.h"
#include "Z1Rng.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>

using namespace z1;

static std::string Dir;
static long Checks = 0, Failures = 0;

static void Ok(bool Good, const std::string& What)
{
	++Checks;
	if (!Good) { if (++Failures <= 20) std::printf("FAIL %s\n", What.c_str()); }
}
static bool Close(double A, double B, double Tol = 1e-3) { return std::fabs(A - B) <= Tol; }
static std::vector<uint8_t> ReadBin(const char* Name)
{
	std::ifstream F(Dir + "/" + Name, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(F), {});
}
static std::ifstream Text(const char* Name) { return std::ifstream(Dir + "/" + Name); }

static void LoadWorld(World& W)
{
	const auto H = ReadBin("height.bin");
	W.Height.assign(reinterpret_cast<const float*>(H.data()), reinterpret_cast<const float*>(H.data() + H.size()));
	{ auto F = Text("buildings.txt"); Building B; while (F >> B.Id >> B.Type >> B.Cx >> B.Cz >> B.W >> B.D >> B.Floors >> B.BaseY >> B.NodeBase) W.Buildings.push_back(B); }
	{ auto F = Text("trees.txt"); Tree T; while (F >> T.Id >> T.X >> T.Y >> T.Z >> T.S) W.Trees.push_back(T); }
	{ auto F = Text("links.txt"); int32_t K, V; while (F >> K >> V) W.Links[K] = V; }
	const auto Nav = ReadBin("nav.bin");
	W.NodeCount = static_cast<int32_t>(Nav.size() / 9);
	Ok(W.LoadNav(Nav.data(), Nav.size()), "nav loads");
	W.IndexTrees();
}

static void Frames()
{
	ZombieSnapshot Z; const auto Zb = ReadBin("zombies.bin");
	Ok(DecodeZombies(Zb.data(), Zb.size(), Z) && Z.Full && Close(Z.Time, 123.25), "zombie header");
	auto Zf = Text("zombies.txt"); size_t I = 0; double Id, X, Y, Zz, Yaw, State, Type, Speed, Fl;
	while (Zf >> Id >> X >> Y >> Zz >> Yaw >> State >> Type >> Speed >> Fl)
	{
		const ZombieRec& R = Z.List.at(I++);
		Ok(R.Id == Id && Close(R.X, X) && Close(R.Y, Y) && Close(R.Z, Zz) && Close(R.Yaw, Yaw) && R.State == State && R.Type == Type && Close(R.Speed, Speed) && R.Flags == Fl, "zombie record");
	}
	Ok(I == Z.List.size() && I == 40, "zombie count");
	ActorSnapshot A; const auto Ab = ReadBin("actors.bin");
	Ok(DecodeActors(Ab.data(), Ab.size(), A) && Close(A.Time, 77.5), "actor header");
	auto Af = Text("actors.txt"); I = 0; double Pitch, An, Held, Hp;
	while (Af >> Id >> X >> Y >> Zz >> Yaw >> Pitch >> An >> Fl >> Held >> Hp >> Speed)
	{
		const ActorRec& R = A.List.at(I++);
		Ok(R.Id == Id && Close(R.X, X) && Close(R.Y, Y) && Close(R.Z, Zz) && Close(R.Yaw, Yaw) && Close(R.Pitch, Pitch) && R.Anim == An && R.Flags == Fl && R.Held == Held && R.Hp == Hp && Close(R.Speed, Speed), "actor record");
	}
	Ok(I == 6, "actor count");
	SwarmFrame S; const auto Sb = ReadBin("swarm.bin");
	Ok(DecodeSwarm(Sb.data(), Sb.size(), S) && Close(S.Time, 9.5) && S.CellSize == 8, "swarm header");
	auto Sf = Text("swarm.txt"); I = 0; double Bodies, Awake, Vx, Vz;
	while (Sf >> X >> Zz >> Bodies >> Awake >> Vx >> Vz)
	{
		const SwarmCell& C = S.Cells.at(I++);
		Ok(Close(C.X, X) && Close(C.Z, Zz) && C.Bodies == Bodies && C.Awake == Awake && Close(C.Vx, Vx) && Close(C.Vz, Vz), "swarm cell");
	}
	Ok(I == 30, "swarm count");
	auto Hf = Text("hash.txt"); uint32_t Ha, Hb, Hc, Hv; while (Hf >> Ha >> Hb >> Hc >> Hv) Ok(Hash32(Ha, Hb, Hc) == Hv, "hash32");
	Rng R(99); auto Rf = Text("rng.txt"); double V; while (Rf >> V) Ok(Close(R.Next(), V, 1e-6), "rng");
}

static void Queries(World& W)
{
	auto F = Text("queries.txt"); std::string Line; long Row = 0;
	while (std::getline(F, Line))
	{
		++Row;
		std::istringstream S(Line); std::string Kind; S >> Kind;
		if (Kind == "e") { int N, D, K; S >> N >> D >> K; W.SetEdge(N, D, static_cast<uint8_t>(K)); continue; }
		if (Kind == "f") { int Id; S >> Id; W.FellTree(Id); continue; }
		double X, Y, Z, H, Ny, Dx, Dz, Ex, Ez, X1, Y1, Z1, Ray; int N, Cx, Cz, Fl, Nb[4], Pass[4], EndNode;
		S >> X >> Y >> Z >> H >> N >> Ny >> Cx >> Cz >> Fl;
		for (int& V : Nb) S >> V;
		for (int& V : Pass) S >> V;
		S >> Dx >> Dz >> Ex >> Ez >> EndNode >> X1 >> Y1 >> Z1 >> Ray;
		const std::string At = " line " + std::to_string(Row);
		Ok(Close(W.HeightAt(X, Z), H, 1e-2), "height" + At);
		Ok(W.NodeAt(X, Z, Y) == N, "node" + At);
		Ok(Close(W.NodeY(N, X, Z), Ny, 1e-2), "nodeY" + At);
		Ok(W.CellX(N) == Cx && W.CellZ(N) == Cz && W.FloorOf(N) == Fl, "cell" + At);
		for (int D = 0; D < 4; ++D) Ok(W.Neighbor(N, D) == Nb[D] && W.CanPass(N, D) == (Pass[D] != 0), "neighbour" + At);
		Mover E; E.X = X; E.Z = Z; E.Node = N;
		W.Move(E, Dx, Dz);
		Ok(Close(E.X, Ex, 1e-2) && Close(E.Z, Ez, 1e-2) && E.Node == EndNode, "move" + At);
		Ok(Close(W.Raycast(X, Y, Z, X1, Y1, Z1), Ray, 2e-2), "raycast" + At);
	}
}

int main(int Argc, char** Argv)
{
	if (Argc < 2) { std::puts("usage: rules_test <fixtures dir>"); return 2; }
	Dir = Argv[1];
	World W; W.Seed = WORLD_SEED;
	LoadWorld(W);
	if (!W.Loaded()) { std::puts("world did not load"); return 1; }
	Frames();
	Queries(W);
	std::printf("%ld checks, %ld failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
