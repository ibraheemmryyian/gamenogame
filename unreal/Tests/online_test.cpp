// The online folder's plain C++ against client/src/servers.js. Run by unreal/Tests/run.sh.
#include "Z1Servers.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace z1::servers;

static int Passed = 0, Failed = 0;
#define OK(Cond) do { if (Cond) ++Passed; else { ++Failed; std::printf("FAIL line %d: %s\n", __LINE__, #Cond); } } while (0)

static std::vector<std::string> Split(const std::string& Line)
{
	std::vector<std::string> Out;
	std::stringstream In(Line);
	std::string Part;
	while (std::getline(In, Part, '\t')) Out.push_back(Part);
	return Out;
}

int main()
{
	const std::string Here = __FILE__;
	const std::string Root = Here.substr(0, Here.rfind("/unreal/Tests/"));
	const std::string Out = Root + "/unreal/Intermediate/z1-test";
	const std::string Make = "mkdir -p \"" + Out + "\" && node \"" + Root + "/tools/unreal-fixtures-online.mjs\" \"" + Out + "\"";
	OK(std::system(Make.c_str()) == 0);

	std::string Line;
	std::ifstream Addresses(Out + "/addresses.tsv");
	int Count = 0;
	while (std::getline(Addresses, Line))
	{
		const std::vector<std::string> P = Split(Line);
		const std::string Text = P[0] == "LONG" ? std::string(201, 'a') : P[0];
		const Address A = ParseAddress(Text);
		const bool Same = A.Ok ? (A.Origin == P[1] && A.Host == P[2] && A.Ws == P[3]) : P[1] == "-";
		if (!Same) std::printf("address '%s': got %s, web says %s\n", Text.c_str(), A.Ok ? A.Origin.c_str() : "-", P[1].c_str());
		OK(Same);
		++Count;
	}
	OK(Count > 30);
	std::ifstream Players(Out + "/players.tsv");
	while (std::getline(Players, Line))
	{
		const std::vector<std::string> P = Split(Line);
		Info I;
		I.Players = std::atoi(P[0].c_str());
		I.MaxPlayers = std::atoi(P[1].c_str());
		OK(PlayersText(I) == P[2]);
	}

	Favourites F;
	OK(F.Add("http://a:3000", "Ana's") && F.Add("http://b:3000"));
	OK(!F.Add("http://a:3000") && !F.Add("not an address"));
	OK(F.List[0].Origin == "http://b:3000");
	OK(F.Rename("http://b:3000", "Bea\tbox") && !F.Rename("http://b:3000", "") && !F.Rename("http://c", "x"));
	Favourites G;
	G.Read(F.Write() + "rubbish line\n");
	OK(G.List.size() == 2 && G.List[0].Name == "Bea box" && G.List[1].Name == "Ana's");
	G.Remove("http://a:3000");
	OK(G.List.size() == 1 && !G.Has("http://a:3000"));
	for (int I = 0; I < 40; ++I) G.Add("http://h" + std::to_string(I));
	OK(G.List.size() == MaxSaved);

	Info I;
	I.Ok = true; I.Players = 2; I.MaxPlayers = 8; I.Ms = 40; I.Locked = true;
	OK(Facts(&I) == "2 / 8   40 ms   password");
	I.Ok = false; I.Why = "no answer";
	OK(Facts(&I) == "Not answering (no answer)" && Facts(nullptr) == "Checking");

	std::printf("online: %d passed, %d failed\n", Passed, Failed);
	return Failed ? 1 : 0;
}
