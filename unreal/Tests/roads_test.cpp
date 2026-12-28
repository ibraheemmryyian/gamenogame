// The road ribbons (World/Rules/Z1Roads) on the real map: every piece faces up, lies on the ground as drawn,
// is small enough to follow it, and city junctions are surfaced once. Run by run.sh with the fixtures' folder.
#include "World/Rules/Z1Roads.h"
#include "Z1World.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

using namespace z1;

static long Checks = 0, Failed = 0;
static void Ok(bool bPass, const char* What)
{
	++Checks;
	if (!bPass && ++Failed <= 10) std::printf("FAIL: %s\n", What);
}

int main(int argc, char** argv)
{
	const std::string Dir = argc > 1 ? argv[1] : ".";
	World Map;
	{
		std::ifstream In(Dir + "/height.bin", std::ios::binary);
		Map.Height.resize(static_cast<size_t>(TN) * TN);
		In.read(reinterpret_cast<char*>(Map.Height.data()), static_cast<std::streamsize>(Map.Height.size() * sizeof(float)));
		Ok(In.gcount() == static_cast<std::streamsize>(Map.Height.size() * sizeof(float)), "height.bin read");
	}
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
	Ok(Lines.size() == 37, "all the roads");

	const std::vector<roads::Quad> Quads = roads::Build(Lines, Map);
	Ok(Quads.size() > 20000, "roads are built");
	std::map<std::pair<int, int>, int> PerChunk;
	int Far = 0;
	double Longest = 0.0;
	for (const roads::Quad& Q : Quads)
	{
		bool bFinite = true;
		for (int I = 0; I < 4; ++I) bFinite = bFinite && std::isfinite(Q.X[I]) && std::isfinite(Q.Z[I]) && std::abs(Q.X[I]) < MAP_HALF + 32 && std::abs(Q.Z[I]) < MAP_HALF + 32;
		Ok(bFinite, "corners are on the map");
		// both triangles turn the terrain's way (negative in x, z); a sharp bend may pinch one flat
		auto Turn = [&Q](int A, int B, int C) { return (double(Q.X[B]) - Q.X[A]) * (double(Q.Z[C]) - Q.Z[A]) - (double(Q.Z[B]) - Q.Z[A]) * (double(Q.X[C]) - Q.X[A]); };
		Ok(Turn(0, 1, 2) <= 0.02 && Turn(2, 1, 3) <= 0.02, "faces up");
		for (const auto& [A, B] : {std::pair<int, int>{0, 1}, {0, 2}, {1, 3}, {2, 3}})
			Longest = std::max(Longest, std::hypot(double(Q.X[A]) - Q.X[B], double(Q.Z[A]) - Q.Z[B]));
		Ok(Q.Lift > 0.0f && Q.Lift < 0.2f, "just above the ground");
		if (Q.bFar) ++Far;
		++PerChunk[{static_cast<int>((Q.X[0] + MAP_HALF) / 64), static_cast<int>((Q.Z[0] + MAP_HALF) / 64)}];
	}
	Ok(Longest < 7.0, "pieces are short enough to follow the ground");
	int Most = 0;
	for (const auto& [Cell, N] : PerChunk) Most = std::max(Most, N);
	Ok(Most < 3000, "no chunk is heavy enough to cost frames");

	// the ground as drawn: exact at grid points, continuous across a triangle's diagonal, the server's on fine ground
	for (int I = 0; I < 2000; ++I)
	{
		const double X = -700.0 + std::fmod(I * 37.31, 1400.0), Z = -700.0 + std::fmod(I * 91.77, 1400.0);
		for (const int Step : {1, 4})
		{
			const double Gx = std::floor(X / Step) * Step, Gz = std::floor(Z / Step) * Step;
			Ok(std::abs(roads::GroundY(Map, Gx, Gz, Step) - Map.HeightAt(Gx, Gz)) < 1e-4, "exact at corners");
			const double D = Step * 0.5;
			Ok(std::abs(roads::GroundY(Map, Gx + D - 1e-6, Gz + D, Step) - roads::GroundY(Map, Gx + D + 1e-6, Gz + D, Step)) < 1e-3, "continuous");
		}
		Ok(std::abs(roads::GroundY(Map, X, Z, 1) - Map.HeightAt(X, Z)) < 0.12, "fine ground is where bodies stand");
		const double N = roads::Noise(X / 3.0, Z / 3.0);
		Ok(N >= 0.0 && N <= 1.0, "noise in range");
	}

	// near a ribbon's surface the drawn ground never pokes through it on fine ground
	double Worst = 0.0;
	for (size_t K = 0; K < Quads.size(); K += 7)
	{
		const roads::Quad& Q = Quads[K];
		if (Q.Colour != roads::Paint::Asphalt) continue;
		// the wall of mountains round the map's rim is too steep to care about
		if (std::abs(Q.X[0]) > 730 || std::abs(Q.Z[0]) > 730) continue;
		double Y[4];
		for (int I = 0; I < 4; ++I) Y[I] = roads::GroundY(Map, Q.X[I], Q.Z[I], 1) + Q.Lift;
		// the middle of the shared edge 1-2
		const double Mx = (Q.X[1] + Q.X[2]) * 0.5, Mz = (Q.Z[1] + Q.Z[2]) * 0.5;
		Worst = std::max(Worst, roads::GroundY(Map, Mx, Mz, 1) - (Y[1] + Y[2]) * 0.5);
	}
	Ok(Worst < 0.02, "asphalt stays above the ground");

	// every junction in the grid is surfaced by exactly one street: sample the asphalt over the middle of each
	int Junctions = 0;
	for (const roads::Line& A : Lines) for (const roads::Line& B : Lines)
	{
		if (A.Type != roads::Kind::Street || B.Type != roads::Kind::Street) continue;
		if (!(A.Xz[0] == A.Xz[2]) || !(B.Xz[1] == B.Xz[3])) continue;
		const double X = A.Xz[0] + 1.3, Z = B.Xz[1] + 0.7;
		int Covering = 0;
		for (const roads::Quad& Q : Quads)
		{
			if (Q.Colour != roads::Paint::Asphalt || Q.Lift < 0.055f) continue;
			const float MinX = std::min({Q.X[0], Q.X[1], Q.X[2], Q.X[3]}), MaxX = std::max({Q.X[0], Q.X[1], Q.X[2], Q.X[3]});
			const float MinZ = std::min({Q.Z[0], Q.Z[1], Q.Z[2], Q.Z[3]}), MaxZ = std::max({Q.Z[0], Q.Z[1], Q.Z[2], Q.Z[3]});
			if (X >= MinX && X < MaxX && Z >= MinZ && Z < MaxZ) ++Covering;
		}
		Ok(Covering == 1, "one surface at a junction");
		++Junctions;
	}
	Ok(Junctions == 36, "all the junctions");

	std::printf("roads: %ld checks, %ld failed (%zu pieces, %d drawn far, %d in the busiest chunk, worst poke %.3f m)\n",
		Checks, Failed, Quads.size(), Far, Most, Worst);
	return Failed ? 1 : 0;
}
