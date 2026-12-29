// The client hears through walls the way the server does: Z1Acoustics against shared/acoustics.js on the real map.
#include "Z1Acoustics.h"
#include "Z1Sky.h"
#include "Z1World.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace z1;

int main(int argc, char** argv)
{
	const std::string Here = __FILE__;
	const std::string Root = Here.substr(0, Here.rfind("/unreal/Tests/"));
	const std::string Dir = argc > 1 ? argv[1] : Root + "/unreal/Intermediate/z1-test";   // run.sh passes the world's folder
	const std::string Make = "node \"" + Root + "/tools/unreal-fixtures-sound.mjs\" \"" + Dir + "\"";
	if (std::system(Make.c_str()) != 0) return 1;

	World W;
	auto ReadBin = [&](const char* Name) { std::ifstream F(Dir + "/" + Name, std::ios::binary); return std::vector<uint8_t>(std::istreambuf_iterator<char>(F), {}); };
	const auto H = ReadBin("height.bin");
	W.Height.assign(reinterpret_cast<const float*>(H.data()), reinterpret_cast<const float*>(H.data() + H.size()));
	{ std::ifstream F(Dir + "/buildings.txt"); Building B; while (F >> B.Id >> B.Type >> B.Cx >> B.Cz >> B.W >> B.D >> B.Floors >> B.BaseY >> B.NodeBase) W.Buildings.push_back(B); }
	{ std::ifstream F(Dir + "/links.txt"); int32_t K, V; while (F >> K >> V) W.Links[K] = V; }
	const auto Nav = ReadBin("nav.bin");
	W.NodeCount = static_cast<int32_t>(Nav.size() / 9);
	if (!W.LoadNav(Nav.data(), Nav.size())) { std::printf("acoustics: no world\n"); return 1; }
	// the player-built walls the fixtures raised
	int Walls = 0;
	{ std::ifstream In(Dir + "/walls.txt"); int32_t N, D; while (In >> N >> D) { W.SetEdge(N, D, Edge::STRUCT); ++Walls; } }

	int Cases = 0, Bad = 0, Unheard = 0, Muffled = 0;
	std::ifstream F(Dir + "/sound.txt");
	audio::SoundPoint S, L;
	double R, Len, T, Clear;
	std::string Kind;
	int Shadowed = 0;
	while (F >> S.X >> S.Y >> S.Z >> S.Node >> L.X >> L.Y >> L.Z >> L.Node >> R >> Kind >> Len >> T >> Clear)
	{
		const audio::Heard Got = audio::Trace(W, S, R, R * 1.27, L, Kind);
		if (Got.Reached && Got.Shaped && W.BOf[S.Node] < 0 && W.BOf[L.Node] < 0) ++Shadowed;
		++Cases;
		const bool Ok = Len < 0 ? !Got.Reached : Got.Reached && std::fabs(Got.Length - Len) < 0.01 && std::fabs(Got.Through - T) < 0.001 && std::fabs(Got.Clear - Clear) < 0.001;
		if (!Ok && ++Bad <= 10) std::printf("FAIL case %d: js %.4f %.4f, c++ %.4f %.4f\n", Cases, Len, T, Got.Reached ? Got.Length : -1.0, Got.Reached ? Got.Through : -1.0);
		if (Len < 0) ++Unheard; else if (T < 0.9) ++Muffled;
	}
	// the dead and the sky agree on the weather
	int Skies = 0;
	{
		std::ifstream In(Dir + "/weather.txt");
		uint32_t Seed = 0;
		int Day, Indoors;
		double Hour, Rain, Wind, Radius, Keep;
		In >> Seed;
		while (In >> Day >> Hour >> Rain >> Wind >> Radius >> Indoors >> Keep)
		{
			const sky::Conditions C = sky::At(Seed, Day, Hour);
			if (std::fabs(C.Rain - Rain) > 0.001 || std::fabs(C.Wind - Wind) > 0.001 || std::fabs(audio::WeatherHearing(C.Rain, C.Wind, Indoors != 0, Radius) - Keep) > 0.001) ++Bad;
			++Skies;
		}
	}
	// an echo: two people in the street west of a tower hear the sound again off its wall
	int Echoed = 0;
	for (const Building& B : W.Buildings)
	{
		if (B.Type != "tower") continue;
		const double X = B.Cx - MAP_HALF - 12.0, Z = B.Cz - MAP_HALF + B.D / 2.0, Y = B.BaseY + 1.2;
		const audio::SoundPoint A{X, Y, Z - 2, W.NodeAt(X, Z - 2, Y - 1)}, C{X, Y, Z + 2, W.NodeAt(X, Z + 2, Y - 1)};
		for (const audio::Echo& E : audio::Echoes(W, A, C)) { if (E.Length < 4 + 17 || E.Length > 200) ++Bad; ++Echoed; }
	}
	std::printf("acoustics: %d cases (%d unheard, %d muffled, %d round a building), %d echoes off towers, %d walls, %d skies, %d failed\n", Cases, Unheard, Muffled, Shadowed, Echoed, Walls, Skies, Bad);
	return Bad || Cases < 1300 || Shadowed < 20 || Echoed < 3 || Walls < 1000 || Skies < 500 ? 1 : 0;
}
