#include "Z1Acoustics.h"

#include "Z1Constants.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>

namespace z1::audio
{
namespace acoustics
{
	// share of the reach that survives each kind of edge, by Edge: see THROUGH in shared/acoustics.js
	constexpr double ThroughEdge[] = {1, 0.45, 0.95, 0.6, 0.95, 0.7, 0.92, 1, 0.55, 0.85};
	constexpr double Slab = 0.45, Stairwell = 0.9, BoomWalls = 0.75, BoomFloor = 0.92;

	double Softness(double R) { return std::min(1.0, std::max(0.25, 40.0 / R)); }
	double Of(uint8_t Kind, double Soft) { return std::pow(Kind < 10 ? ThroughEdge[Kind] : 1.0, Soft); }
	double Length3(double X, double Y, double Z) { return std::sqrt(X * X + Y * Y + Z * Z); }

	struct Seed { int32_t I; double Len, T; };
	struct Way { double X, Y, Z, Len, T; };

	// best first: the highest margin (reach left) goes first. Ties break as in the JavaScript
	struct Heap
	{
		std::vector<double> M;
		std::vector<int32_t> I;
		void Push(double V, int32_t Id)
		{
			size_t K = M.size();
			M.push_back(V); I.push_back(Id);
			while (K > 0) { const size_t P = (K - 1) >> 1; if (M[P] >= V) break; M[K] = M[P]; I[K] = I[P]; K = P; }
			M[K] = V; I[K] = Id;
		}
		int32_t Pop()
		{
			const int32_t Top = I[0];
			const double V = M.back(); const int32_t Id = I.back();
			M.pop_back(); I.pop_back();
			const size_t N = M.size();
			if (!N) return Top;
			size_t K = 0;
			for (;;)
			{
				size_t C = K * 2 + 1;
				if (C >= N) break;
				if (C + 1 < N && M[C + 1] > M[C]) ++C;
				if (M[C] <= V) break;
				M[K] = M[C]; I[K] = I[C]; K = C;
			}
			M[K] = V; I[K] = Id;
			return Top;
		}
	};

	struct Field
	{
		std::vector<double> Margin, Len, T;
		std::vector<int32_t> From;
		std::vector<Way> Exits;
	};

	Field Flood(const World& W, int32_t B, double R, const std::vector<Seed>& Seeds)
	{
		const Building& Bd = W.Buildings[B];
		const int32_t Wd = Bd.W, Dp = Bd.D, A = Wd * Dp, Size = A * Bd.Floors;
		const double Soft = Softness(R), SlabT = std::pow(Slab, Soft), WellT = std::pow(Stairwell, Soft);
		Field F;
		F.Margin.assign(Size, 0); F.Len.assign(Size, 0); F.T.assign(Size, 0); F.From.assign(Size, -1);
		std::vector<uint8_t> Done(Size, 0);
		std::unordered_map<int64_t, size_t> ExitAt;
		Heap Open;
		auto Offer = [&](int32_t J, double L, double T, int32_t P)
		{
			const double M = R * T - L;
			if (M > F.Margin[J]) { F.Margin[J] = M; F.Len[J] = L; F.T[J] = T; F.From[J] = P; Open.Push(M, J); }
		};
		for (const Seed& S : Seeds) Offer(S.I, S.Len, S.T, -1);
		while (!Open.M.empty())
		{
			const int32_t I = Open.Pop();
			if (Done[I]) continue;
			Done[I] = 1;
			const int32_t Fl = I / A, C = I - Fl * A, X = C % Wd, Z = C / Wd;
			const int32_t N = W.BNode(Bd, Fl, X, Z);
			const double L = F.Len[I], T = F.T[I];
			for (int32_t D = 0; D < 4; ++D)
			{
				const int32_t Nx = X + DIR_X[D], Nz = Z + DIR_Z[D];
				const double K = Of(W.Edges[N * 4 + D], Soft);
				if (Nx >= 0 && Nz >= 0 && Nx < Wd && Nz < Dp) { Offer(Fl * A + Nz * Wd + Nx, L + 1, T * K, I); continue; }
				const Way Out{Bd.Cx + X + 0.5 - MAP_HALF + DIR_X[D] * 0.6, Bd.BaseY + Fl * FLOOR_H + 1.2, Bd.Cz + Z + 0.5 - MAP_HALF + DIR_Z[D] * 0.6, L + 0.6, T * K};
				const double M = R * Out.T - Out.Len;
				if (M <= 0) continue;
				const int64_t Key = (static_cast<int64_t>(Fl) << 32) | ((X >> 2) << 16) | ((Z >> 2) << 2) | D;
				const auto Was = ExitAt.find(Key);    // one way out per few metres of wall is plenty
				if (Was == ExitAt.end()) { ExitAt.emplace(Key, F.Exits.size()); F.Exits.push_back(Out); }
				else if (M > R * F.Exits[Was->second].T - F.Exits[Was->second].Len) F.Exits[Was->second] = Out;
			}
			if (Fl + 1 < Bd.Floors) { const int32_t Up = W.BNode(Bd, Fl + 1, X, Z); Offer(I + A, L + FLOOR_H, T * ((W.Flags[Up] & Nf::HOLE) ? WellT : SlabT), I); }
			if (Fl > 0) Offer(I - A, L + FLOOR_H, T * ((W.Flags[N] & Nf::HOLE) ? WellT : SlabT), I);
		}
		return F;
	}

	// ways into building B from points outside it
	std::vector<Seed> SeedsFrom(const World& W, int32_t B, double R, const std::vector<Way>& Points)
	{
		const Building& Bd = W.Buildings[B];
		const int32_t Wd = Bd.W, Dp = Bd.D, A = Wd * Dp;
		const double Soft = Softness(R);
		std::vector<Seed> Seeds;
		std::vector<const Way*> Near;
		for (int32_t Fl = 0; Fl < Bd.Floors; ++Fl)
		{
			const double Y = Bd.BaseY + Fl * FLOOR_H + 1.2;
			Near.clear();
			for (const Way& P : Points) if (std::fabs(P.Y - Y) < R) Near.push_back(&P);
			if (Near.empty()) continue;
			for (int32_t Z = 0; Z < Dp; ++Z)
				for (int32_t X = 0; X < Wd; X += (Z == 0 || Z == Dp - 1 || Wd == 1) ? 1 : Wd - 1)
					for (int32_t D = 0; D < 4; ++D)
					{
						const int32_t Nx = X + DIR_X[D], Nz = Z + DIR_Z[D];
						if (Nx >= 0 && Nz >= 0 && Nx < Wd && Nz < Dp) continue;
						const double K = Of(W.Edges[W.BNode(Bd, Fl, X, Z) * 4 + D], Soft);
						const double Wx = Bd.Cx + X + 0.5 - MAP_HALF, Wz = Bd.Cz + Z + 0.5 - MAP_HALF;
						double Best = 0, Len = 0, T = 0;
						for (const Way* P : Near)
						{
							const double L = P->Len + Length3(P->X - Wx, P->Y - Y, P->Z - Wz), M = R * P->T * K - L;
							if (M > Best) { Best = M; Len = L; T = P->T * K; }
						}
						if (Best > 0) Seeds.push_back({Fl * A + Z * Wd + X, Len, T});
					}
		}
		return Seeds;
	}

	int32_t CellOf(const World& W, int32_t B, int32_t N)
	{
		const Building& Bd = W.Buildings[B];
		return W.FloorOf(N) * Bd.W * Bd.D + (W.CellZ(N) - Bd.Cz) * Bd.W + (W.CellX(N) - Bd.Cx);
	}

	// walk back from the listener towards the source: the farthest point still in sight is where the sound seems to come from
	void Arrival(const World& W, int32_t B, const Field& F, int32_t Cell, const SoundPoint& Listener, Heard& Out)
	{
		const Building& Bd = W.Buildings[B];
		const int32_t A = Bd.W * Bd.D;
		int32_t I = F.From[Cell];
		for (int32_t Step = 0; I >= 0 && Step < 96; ++Step, I = F.From[I])
		{
			const int32_t Fl = I / A, C = I - Fl * A;
			const double X = Bd.Cx + C % Bd.W + 0.5 - MAP_HALF, Y = Bd.BaseY + Fl * FLOOR_H + 1.2, Z = Bd.Cz + C / Bd.W + 0.5 - MAP_HALF;
			const bool Seen = W.Raycast(Listener.X, Listener.Y, Listener.Z, X, Y, Z) >= 0.98;
			if (!Seen && Step > 0) break;
			Out.FromX = X; Out.FromY = Y; Out.FromZ = Z;
			if (!Seen) break;
		}
	}
}

Heard Trace(const World& W, const SoundPoint& Source, double R, double Reach, const SoundPoint& Listener)
{
	using namespace acoustics;
	Heard Out;
	Out.FromX = Source.X; Out.FromY = Source.Y; Out.FromZ = Source.Z;
	const int32_t Sb = W.BOf[Source.Node], B = W.BOf[Listener.Node];
	const bool Boom = R >= Booming;
	auto Give = [&](double Len, double T) { Out.Reached = true; Out.Length = Len; Out.Through = T; return Out; };
	const double Direct = Length3(Listener.X - Source.X, Listener.Y - Source.Y, Listener.Z - Source.Z);
	if (Sb < 0 && B < 0) return Give(Direct, 1);
	Out.Indoors = true;
	if (Boom)
	{
		if (B == Sb) return Give(Direct, std::pow(BoomFloor, std::abs(W.FloorOf(Listener.Node) - W.FloorOf(Source.Node))));
		return Give(Direct, Sb >= 0 && B >= 0 ? BoomWalls * BoomWalls : BoomWalls);
	}
	if (!(R > 0)) return Out;
	Field Home;
	std::vector<Way> Points{{Source.X, Source.Y, Source.Z, 0, 1}};
	if (Sb >= 0)
	{
		Home = Flood(W, Sb, Reach, {{CellOf(W, Sb, Source.Node), 0, 1}});
		Points = Home.Exits;
	}
	if (B >= 0)
	{
		Field Other;
		const Field* F = &Home;
		if (B != Sb)
		{
			const std::vector<Seed> Seeds = SeedsFrom(W, B, Reach, Points);
			if (Seeds.empty()) return Out;
			Other = Flood(W, B, Reach, Seeds);
			F = &Other;
		}
		const int32_t I = CellOf(W, B, Listener.Node);
		if (!(F->Margin[I] > 0)) return Out;
		if (W.Raycast(Listener.X, Listener.Y, Listener.Z, Source.X, Source.Y, Source.Z) < 0.98) Arrival(W, B, *F, I, Listener, Out);
		return Give(F->Len[I], F->T[I]);
	}
	double Best = -1e300, Len = 0, T = 0;   // out in the open: by whichever way out serves best
	const Way* Via = nullptr;
	for (const Way& P : Points)
	{
		const double L = P.Len + Length3(Listener.X - P.X, Listener.Y - P.Y, Listener.Z - P.Z), M = Reach * P.T - L;
		if (M > Best) { Best = M; Len = L; T = P.T; Via = &P; }
	}
	if (!(Best > 0)) return Out;
	if (Via && W.Raycast(Listener.X, Listener.Y, Listener.Z, Source.X, Source.Y, Source.Z) < 0.98) { Out.FromX = Via->X; Out.FromY = Via->Y; Out.FromZ = Via->Z; }
	return Give(Len, T);
}
}
