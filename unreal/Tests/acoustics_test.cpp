// The client hears through walls the way the server does: Z1Acoustics against shared/acoustics.js on the real map.
#include "Z1Acoustics.h"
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

	int Cases = 0, Bad = 0, Unheard = 0, Muffled = 0;
	std::ifstream F(Dir + "/sound.txt");
	audio::SoundPoint S, L;
	double R, Len, T;
	while (F >> S.X >> S.Y >> S.Z >> S.Node >> L.X >> L.Y >> L.Z >> L.Node >> R >> Len >> T)
	{
		const audio::Heard Got = audio::Trace(W, S, R, R * 1.27, L);
		++Cases;
		const bool Ok = Len < 0 ? !Got.Reached : Got.Reached && std::fabs(Got.Length - Len) < 0.01 && std::fabs(Got.Through - T) < 0.001;
		if (!Ok && ++Bad <= 10) std::printf("FAIL case %d: js %.4f %.4f, c++ %.4f %.4f\n", Cases, Len, T, Got.Reached ? Got.Length : -1.0, Got.Reached ? Got.Through : -1.0);
		if (Len < 0) ++Unheard; else if (T < 0.9) ++Muffled;
	}
	std::printf("acoustics: %d cases (%d unheard, %d muffled), %d failed\n", Cases, Unheard, Muffled, Bad);
	return Bad || Cases < 600 ? 1 : 0;
}
