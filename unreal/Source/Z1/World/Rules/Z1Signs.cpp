#include "Z1Signs.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

namespace z1::signs
{
namespace
{
	constexpr double Touch = 7.0;      // road ends this close to a road join it
	constexpr double Apart = 45.0;     // no two posts closer than this
	constexpr double FarEnough = 2000; // places further than this by road are not named
	constexpr int MostLines = 3;

	struct Segment { double Ax, Az, Bx, Bz, Half; bool bStreet; };
	struct Link { int To; double Length, Half; bool bStreet; };
	struct Meet { double X, Z; std::vector<Link> Out; };

	/** how far along s (0..1) the nearest point to x, z lies, and how far off it is */
	double Along(const Segment& S, double X, double Z, double& Off)
	{
		const double Dx = S.Bx - S.Ax, Dz = S.Bz - S.Az, L2 = Dx * Dx + Dz * Dz;
		const double T = L2 > 0 ? std::clamp(((X - S.Ax) * Dx + (Z - S.Az) * Dz) / L2, 0.0, 1.0) : 0.0;
		Off = std::hypot(X - (S.Ax + Dx * T), Z - (S.Az + Dz * T));
		return T;
	}

	int NodeAt(std::vector<Meet>& Nodes, double X, double Z)
	{
		for (size_t I = 0; I < Nodes.size(); ++I)
			if (std::hypot(Nodes[I].X - X, Nodes[I].Z - Z) < Touch) return static_cast<int>(I);
		Nodes.push_back({X, Z, {}});
		return static_cast<int>(Nodes.size()) - 1;
	}

	std::vector<Meet> Graph(const std::vector<Segment>& Segments)
	{
		std::vector<Meet> Nodes;
		for (const Segment& S : Segments)
		{
			// cut where another road ends on this one, or crosses it
			std::vector<double> Cuts{0.0, 1.0};
			for (const Segment& O : Segments)
			{
				if (&O == &S) continue;
				for (const auto& [X, Z] : {std::pair<double, double>{O.Ax, O.Az}, std::pair<double, double>{O.Bx, O.Bz}})
				{
					double Off = 0;
					const double T = Along(S, X, Z, Off);
					if (Off < Touch) Cuts.push_back(T);
				}
				const double Rx = S.Bx - S.Ax, Rz = S.Bz - S.Az, Qx = O.Bx - O.Ax, Qz = O.Bz - O.Az, Cross = Rx * Qz - Rz * Qx;
				if (std::abs(Cross) < 1e-9) continue;
				const double T = ((O.Ax - S.Ax) * Qz - (O.Az - S.Az) * Qx) / Cross, U = ((O.Ax - S.Ax) * Rz - (O.Az - S.Az) * Rx) / Cross;
				if (T >= 0 && T <= 1 && U >= 0 && U <= 1) Cuts.push_back(T);
			}
			std::sort(Cuts.begin(), Cuts.end());
			int Last = -1;
			for (const double T : Cuts)
			{
				const int Here = NodeAt(Nodes, S.Ax + (S.Bx - S.Ax) * T, S.Az + (S.Bz - S.Az) * T);
				if (Last >= 0 && Here != Last)
				{
					const double Length = std::hypot(Nodes[Here].X - Nodes[Last].X, Nodes[Here].Z - Nodes[Last].Z);
					auto Join = [&](int From, int To)
					{
						for (const Link& E : Nodes[From].Out)
							if (E.To == To) return;
						Nodes[From].Out.push_back({To, Length, S.Half, S.bStreet});
					};
					Join(Last, Here);
					Join(Here, Last);
				}
				Last = Here;
			}
		}
		return Nodes;
	}
}

std::string Distance(double Metres)
{
	const int Tens = static_cast<int>(std::floor(Metres / 10.0 + 0.5)) * 10;
	if (Tens < 1000) return std::to_string(Tens) + " m";
	const int Tenths = static_cast<int>(std::floor(Metres / 100.0 + 0.5));
	return std::to_string(Tenths / 10) + "." + std::to_string(Tenths % 10) + " km";
}

std::vector<Post> Build(const std::vector<roads::Line>& Roads, const std::vector<Place>& Places, const double (&Skip)[4])
{
	std::vector<Segment> Segments;
	for (const roads::Line& Road : Roads)
		for (size_t I = 0; I + 3 < Road.Xz.size(); I += 2)
			Segments.push_back({Road.Xz[I], Road.Xz[I + 1], Road.Xz[I + 2], Road.Xz[I + 3], Road.Half, Road.Type == roads::Kind::Street});
	std::vector<Meet> Nodes = Graph(Segments);
	const size_t N = Nodes.size();

	// from each place outwards: how far every node is, and which neighbour is the way back to it
	std::vector<std::vector<double>> Far(Places.size(), std::vector<double>(N, std::numeric_limits<double>::infinity()));
	std::vector<std::vector<int>> Way(Places.size(), std::vector<int>(N, -1));
	for (size_t P = 0; P < Places.size() && N > 0; ++P)
	{
		size_t Start = 0;
		double Best = std::numeric_limits<double>::infinity();
		for (size_t I = 0; I < N; ++I)
		{
			const double D = std::hypot(Nodes[I].X - Places[P].X, Nodes[I].Z - Places[P].Z);
			if (D < Best) { Best = D; Start = I; }
		}
		using Entry = std::pair<double, int>;
		std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> Open;
		Far[P][Start] = Best;
		Open.push({Best, static_cast<int>(Start)});
		while (!Open.empty())
		{
			const auto [D, At] = Open.top();
			Open.pop();
			if (D > Far[P][At]) continue;
			for (const Link& E : Nodes[At].Out)
			{
				if (D + E.Length >= Far[P][E.To]) continue;
				Far[P][E.To] = D + E.Length;
				Way[P][E.To] = At;
				Open.push({D + E.Length, E.To});
			}
		}
	}

	std::vector<Post> Posts;
	for (size_t J = 0; J < N; ++J)
	{
		const Meet& Here = Nodes[J];
		if (Here.Out.size() < 3) continue;
		if (Here.X > Skip[0] && Here.Z > Skip[1] && Here.X < Skip[2] && Here.Z < Skip[3]) continue;
		double Wide = 0;
		bool bCountry = false;
		for (const Link& E : Here.Out) { Wide = std::max(Wide, E.Half); bCountry = bCountry || !E.bStreet; }
		if (!bCountry) continue;

		// stand it beside the roads: the clearest of the spots round the junction
		Post Sign;
		double Clearest = -std::numeric_limits<double>::infinity();
		for (double Reach = Wide + 2.0; Reach <= Wide + 8.0 && Clearest < 1.0; Reach += 2.0)
		{
			for (int K = 0; K < 16; ++K)
			{
				const double A = K * 0.39269908169872414, X = Here.X + std::cos(A) * Reach, Z = Here.Z + std::sin(A) * Reach;
				double Clear = std::numeric_limits<double>::infinity();
				for (const Segment& S : Segments)
				{
					double Off = 0;
					Along(S, X, Z, Off);
					Clear = std::min(Clear, Off - S.Half);
				}
				if (Clear > Clearest) { Clearest = Clear; Sign.X = X; Sign.Z = Z; }
			}
		}
		if (Clearest < 0.5) continue;
		bool bCrowded = false;
		for (const Post& Other : Posts) bCrowded = bCrowded || std::hypot(Other.X - Sign.X, Other.Z - Sign.Z) < Apart;
		if (bCrowded) continue;

		// one arm for each road out that leads to something
		for (const Link& E : Here.Out)
		{
			std::vector<std::pair<double, size_t>> That;
			for (size_t P = 0; P < Places.size(); ++P)
			{
				if (Way[P][J] != E.To || Far[P][J] > FarEnough) continue;
				if (std::hypot(Here.X - Places[P].X, Here.Z - Places[P].Z) < Places[P].R + 25.0) continue;
				That.push_back({Far[P][J], P});
			}
			if (That.empty()) continue;
			std::sort(That.begin(), That.end());
			const double Length = std::max(1e-6, E.Length);
			Arm Way1;
			Way1.Dx = (Nodes[E.To].X - Here.X) / Length;
			Way1.Dz = (Nodes[E.To].Z - Here.Z) / Length;
			for (size_t I = 0; I < That.size() && I < MostLines; ++I) Way1.Lines.push_back(Places[That[I].second].Name + " " + Distance(That[I].first));
			Sign.Arms.push_back(Way1);
		}
		if (!Sign.Arms.empty()) Posts.push_back(Sign);
	}
	return Posts;
}
}
