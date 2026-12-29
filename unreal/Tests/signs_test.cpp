// The finger posts, on the real map's roads: every place is pointed to, and no post stands on a road.
#include "Z1Signs.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace z1;

static int Checks = 0, Failed = 0;
static void Ok(bool bPass, const char* What)
{
	++Checks;
	if (!bPass) { ++Failed; std::printf("FAIL: %s\n", What); }
}

int main(int Argc, char** Argv)
{
	const std::string Dir = Argc > 1 ? Argv[1] : ".";
	std::vector<roads::Line> Lines;
	{
		std::ifstream In(Dir + "/roads.txt");
		std::string Row;
		while (std::getline(In, Row))
		{
			std::istringstream S(Row);
			std::string Kind;
			int Count = 0;
			roads::Line Line;
			S >> Kind >> Line.Half >> Count;
			Line.Type = Kind == "street" ? roads::Kind::Street : Kind == "dirt" ? roads::Kind::Dirt : roads::Kind::Highway;
			for (int I = 0; I < Count * 2; ++I) { double V = 0; S >> V; Line.Xz.push_back(V); }
			Lines.push_back(Line);
		}
	}
	// shared/places.js, and Haven to find the way back to
	const std::vector<signs::Place> Places = {
		{"Millbrook", -680, -640, 80}, {"Cutler Airfield", 380, -725, 60}, {"Harlow Ironworks", 750, -240, 66}, {"Sunfield Orchards", 715, 690, 72},
		{"Greyfield Motel", -70, 800, 46}, {"Blackwater Landing", -600, 620, 40}, {"Stonecut Quarry", -750, 150, 68}, {"Kestrel Station", 380, 800, 36},
		{"Haven", -516, 192, 40},
	};
	const double City[4] = {-175.0, -255.0, 245.0, 165.0};
	const std::vector<signs::Post> Posts = signs::Build(Lines, Places, City);
	Ok(Posts.size() >= 5 && Posts.size() <= 40, "a sensible number of posts");

	std::vector<int> Named(Places.size(), 0);
	int Arms = 0;
	for (const signs::Post& Post : Posts)
	{
		Ok(!Post.Arms.empty(), "a post says something");
		for (const roads::Line& Line : Lines)
		{
			for (size_t I = 0; I + 3 < Line.Xz.size(); I += 2)
			{
				const double Ax = Line.Xz[I], Az = Line.Xz[I + 1], Dx = Line.Xz[I + 2] - Ax, Dz = Line.Xz[I + 3] - Az, L2 = Dx * Dx + Dz * Dz;
				const double T = L2 > 0 ? std::clamp(((Post.X - Ax) * Dx + (Post.Z - Az) * Dz) / L2, 0.0, 1.0) : 0.0;
				Ok(std::hypot(Post.X - Ax - Dx * T, Post.Z - Az - Dz * T) > Line.Half + 0.4, "a post is off the road");
			}
		}
		for (const signs::Arm& Arm : Post.Arms)
		{
			++Arms;
			Ok(std::abs(std::hypot(Arm.Dx, Arm.Dz) - 1.0) < 1e-6, "an arm points somewhere");
			Ok(!Arm.Lines.empty() && Arm.Lines.size() <= 3, "one to three names");
			for (size_t P = 0; P < Places.size(); ++P)
				for (const std::string& Line : Arm.Lines) Named[P] += Line.rfind(Places[P].Name + " ", 0) == 0;
		}
	}
	for (size_t P = 0; P < Places.size(); ++P) Ok(Named[P] > 0, ("pointed to: " + Places[P].Name).c_str());
	Ok(signs::Distance(244) == "240 m", "metres");
	Ok(signs::Distance(1340) == "1.3 km", "kilometres");

	std::printf("signs: %d checks, %d failed (%zu posts, %d arms)\n", Checks, Failed, Posts.size(), Arms);
	return Failed ? 1 : 0;
}
