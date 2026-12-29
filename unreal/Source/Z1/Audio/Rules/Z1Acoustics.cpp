#include "Z1Acoustics.h"

#include "Z1Constants.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <utility>

namespace z1::audio
{
namespace acoustics
{
	// low, middle, high: the same numbers as shared/acoustics.js
	struct Bands { double Lo = 1, Mid = 1, Hi = 1; };
	Bands Times(const Bands& A, const Bands& B) { return {A.Lo * B.Lo, A.Mid * B.Mid, A.Hi * B.Hi}; }
	double Weigh(const Bands& Mix, const Bands& T) { return Mix.Lo * T.Lo + Mix.Mid * T.Mid + Mix.Hi * T.Hi; }

	Bands MixOf(const std::string& Kind)
	{
		static const std::unordered_map<std::string, Bands> Mix = {
			{"explosion", {0.7, 0.25, 0.05}}, {"helicopter", {0.75, 0.2, 0.05}}, {"tree_fall", {0.6, 0.3, 0.1}}, {"generator", {0.6, 0.3, 0.1}}, {"body_fall", {0.65, 0.25, 0.1}},
			{"door_bash", {0.55, 0.35, 0.1}}, {"land", {0.55, 0.3, 0.15}}, {"pistol", {0.45, 0.35, 0.2}}, {"rifle", {0.45, 0.35, 0.2}}, {"shotgun", {0.55, 0.3, 0.15}},
			{"pistol_suppressed", {0.3, 0.45, 0.25}}, {"rifle_suppressed", {0.3, 0.45, 0.25}}, {"moan", {0.4, 0.5, 0.1}}, {"herd", {0.5, 0.4, 0.1}}, {"scream", {0.1, 0.55, 0.35}},
			{"glass", {0.05, 0.3, 0.65}}, {"tin_alarm", {0.05, 0.4, 0.55}}, {"car_alarm", {0.1, 0.55, 0.35}}, {"siren", {0.15, 0.6, 0.25}}, {"radio", {0.2, 0.6, 0.2}},
			{"noisemaker", {0.05, 0.4, 0.55}}, {"sawmill", {0.2, 0.45, 0.35}}, {"chop", {0.3, 0.45, 0.25}}, {"hammer", {0.2, 0.45, 0.35}}, {"crate_pry", {0.2, 0.45, 0.35}}};
		const auto Found = Mix.find(Kind);
		return Found == Mix.end() ? Bands{0.35, 0.4, 0.25} : Found->second;
	}

	// share of the reach each band keeps through each kind of edge, by Edge
	constexpr Bands ThroughEdge[] = {{1, 1, 1}, {0.65, 0.42, 0.22}, {0.98, 0.95, 0.92}, {0.78, 0.58, 0.4}, {0.98, 0.95, 0.92},
		{0.85, 0.68, 0.52}, {0.96, 0.92, 0.88}, {1, 1, 1}, {0.72, 0.52, 0.34}, {0.95, 0.85, 0.72}};
	const Bands Slab{0.62, 0.42, 0.24}, Stairwell{0.95, 0.9, 0.82}, BoomWalls{0.9, 0.72, 0.55}, BoomFloor{0.96, 0.92, 0.86};
	constexpr double Wave[] = {2.72, 0.34, 0.086}, BoomShadow = 0.6;

	Bands Of(uint8_t Kind) { return Kind < 10 ? ThroughEdge[Kind] : Bands{}; }
	double Length3(double X, double Y, double Z) { return std::sqrt(X * X + Y * Y + Z * Z); }

	struct Seed { int32_t I; double Len; Bands T; };
	struct Way { double X, Y, Z, Len; Bands T; };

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
		std::vector<double> Margin, Len;
		std::vector<Bands> T;
		std::vector<int32_t> From;
		std::vector<Way> Exits;
	};

	Field Flood(const World& W, int32_t B, double R, const Bands& Mix, const std::vector<Seed>& Seeds)
	{
		const Building& Bd = W.Buildings[B];
		const int32_t Wd = Bd.W, Dp = Bd.D, A = Wd * Dp, Size = A * Bd.Floors;
		Field F;
		F.Margin.assign(Size, 0); F.Len.assign(Size, 0); F.T.assign(Size, Bands{0, 0, 0}); F.From.assign(Size, -1);
		std::vector<uint8_t> Done(Size, 0);
		std::unordered_map<int64_t, size_t> ExitAt;
		Heap Open;
		auto Offer = [&](int32_t J, double L, const Bands& T, int32_t P)
		{
			const double M = R * Weigh(Mix, T) - L;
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
			const double L = F.Len[I];
			const Bands T = F.T[I];
			for (int32_t D = 0; D < 4; ++D)
			{
				const int32_t Nx = X + DIR_X[D], Nz = Z + DIR_Z[D];
				const Bands K = Of(W.Edges[N * 4 + D]);
				if (Nx >= 0 && Nz >= 0 && Nx < Wd && Nz < Dp) { Offer(Fl * A + Nz * Wd + Nx, L + 1, Times(T, K), I); continue; }
				const Way Out{Bd.Cx + X + 0.5 - MAP_HALF + DIR_X[D] * 0.6, Bd.BaseY + Fl * FLOOR_H + 1.2, Bd.Cz + Z + 0.5 - MAP_HALF + DIR_Z[D] * 0.6, L + 0.6, Times(T, K)};
				const double M = R * Weigh(Mix, Out.T) - Out.Len;
				if (M <= 0) continue;
				const int64_t Key = (static_cast<int64_t>(Fl) << 32) | ((X >> 2) << 16) | ((Z >> 2) << 2) | D;
				const auto Was = ExitAt.find(Key);    // one way out per few metres of wall is plenty
				if (Was == ExitAt.end()) { ExitAt.emplace(Key, F.Exits.size()); F.Exits.push_back(Out); }
				else if (M > R * Weigh(Mix, F.Exits[Was->second].T) - F.Exits[Was->second].Len) F.Exits[Was->second] = Out;
			}
			if (Fl + 1 < Bd.Floors) { const int32_t Up = W.BNode(Bd, Fl + 1, X, Z); Offer(I + A, L + FLOOR_H, Times(T, (W.Flags[Up] & Nf::HOLE) ? Stairwell : Slab), I); }
			if (Fl > 0) Offer(I - A, L + FLOOR_H, Times(T, (W.Flags[N] & Nf::HOLE) ? Stairwell : Slab), I);
		}
		return F;
	}

	// ways into building B from points outside it
	std::vector<Seed> SeedsFrom(const World& W, int32_t B, double R, const Bands& Mix, const std::vector<Way>& Points)
	{
		const Building& Bd = W.Buildings[B];
		const int32_t Wd = Bd.W, Dp = Bd.D, A = Wd * Dp;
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
						const Bands K = Of(W.Edges[W.BNode(Bd, Fl, X, Z) * 4 + D]);
						const double Wx = Bd.Cx + X + 0.5 - MAP_HALF, Wz = Bd.Cz + Z + 0.5 - MAP_HALF;
						double Best = 0;
						Seed Got{-1, 0, {}};
						for (const Way* P : Near)
						{
							const Bands T = Times(P->T, K);
							const double L = P->Len + Length3(P->X - Wx, P->Y - Y, P->Z - Wz), M = R * Weigh(Mix, T) - L;
							if (M > Best) { Best = M; Got = {Fl * A + Z * Wd + X, L, T}; }
						}
						if (Got.I >= 0) Seeds.push_back(Got);
					}
		}
		return Seeds;
	}

	// does the segment pass through the box, on the ground plan?
	bool Crosses(double X0, double Z0, double X1, double Z1, double L, double R, double T, double Bt)
	{
		double T0 = 0, T1 = 1;
		const double Dx = X1 - X0, Dz = Z1 - Z0;
		if (Dx == 0) { if (X0 <= L || X0 >= R) return false; }
		else { double P = (L - X0) / Dx, Q = (R - X0) / Dx; if (P > Q) std::swap(P, Q); if (P > T0) T0 = P; if (Q < T1) T1 = Q; }
		if (Dz == 0) { if (Z0 <= T || Z0 >= Bt) return false; }
		else { double P = (T - Z0) / Dz, Q = (Bt - Z0) / Dz; if (P > Q) std::swap(P, Q); if (P > T0) T0 = P; if (Q < T1) T1 = Q; }
		return T1 - T0 > 1e-6;
	}

	// the way round one building standing in the line: the extra metres and the last corner passed
	struct Around { double Extra = -1, X = 0, Z = 0; };
	Around Round(const Building& Bd, double Sx, double Sy, double Sz, double Lx, double Ly, double Lz)
	{
		Around Out;
		const double Top = Bd.BaseY + Bd.Floors * FLOOR_H;
		if (Sy > Top && Ly > Top) return Out;
		const double L = Bd.Cx - MAP_HALF + 0.1, R = Bd.Cx + Bd.W - MAP_HALF - 0.1, T = Bd.Cz - MAP_HALF + 0.1, Bt = Bd.Cz + Bd.D - MAP_HALF - 0.1;
		if (!Crosses(Sx, Sz, Lx, Lz, L, R, T, Bt)) return Out;
		const double Cx[4] = {L - 0.4, R + 0.4, R + 0.4, L - 0.4}, Cz[4] = {T - 0.4, T - 0.4, Bt + 0.4, Bt + 0.4};
		auto Sees = [&](double X, double Z, int32_t I) { return !Crosses(X, Z, Cx[I], Cz[I], L, R, T, Bt); };
		double Best = 1e300;
		for (int32_t I = 0; I < 4; ++I)
		{
			if (!Sees(Sx, Sz, I)) continue;
			const double First = std::hypot(Cx[I] - Sx, Cz[I] - Sz);
			if (Sees(Lx, Lz, I)) { const double D = First + std::hypot(Lx - Cx[I], Lz - Cz[I]); if (D < Best) { Best = D; Out.X = Cx[I]; Out.Z = Cz[I]; } }
			for (const int32_t J : {(I + 1) % 4, (I + 3) % 4})
			{
				if (!Sees(Lx, Lz, J)) continue;
				const double D = First + std::hypot(Cx[J] - Cx[I], Cz[J] - Cz[I]) + std::hypot(Lx - Cx[J], Lz - Cz[J]);
				if (D < Best) { Best = D; Out.X = Cx[J]; Out.Z = Cz[J]; }
			}
		}
		if (Best < 1e300) Out.Extra = std::max(0.0, Best - std::hypot(Lx - Sx, Lz - Sz));
		return Out;
	}

	// Maekawa's barrier formula, halved: streets bounce sound into the shadow
	double Bend(double Extra, int32_t Band) { return std::pow(10.0, -std::log10(3 + 40 * Extra / Wave[Band]) / 4); }

	// the worst shadow any building casts between two points in the open, among those within Within of the source
	Around Shadow(const World& W, double Within, double Sx, double Sy, double Sz, double Lx, double Ly, double Lz)
	{
		Around Worst;
		for (const Building& Bd : W.Buildings)
		{
			const double L = Bd.Cx - MAP_HALF, T = Bd.Cz - MAP_HALF;
			if (L > Sx + Within || L + Bd.W < Sx - Within || T > Sz + Within || T + Bd.D < Sz - Within) continue;
			const Around A = Round(Bd, Sx, Sy, Sz, Lx, Ly, Lz);
			if (A.Extra > Worst.Extra) Worst = A;
		}
		return Worst;
	}

	// what fences and player-built walls let through along a straight run out of doors; the run is from a source at Sy
	// to the ears of someone whose feet are at Ly. Stopped false: nothing stands in it
	struct Walled { bool Stopped = false; Bands T; };
	Walled WallsBetween(const World& W, double Sx, double Sy, double Sz, double Lx, double Ly, double Lz)
	{
		constexpr double WallTop = 2.6;    // past the second wall the sound goes over
		constexpr int32_t WallsCount = 2;
		Walled Out;
		const double X0 = Sx + MAP_HALF, Z0 = Sz + MAP_HALF, Dx = Lx - Sx, Dz = Lz - Sz;
		const int32_t Ex = static_cast<int32_t>(std::floor(Lx + MAP_HALF)), Ez = static_cast<int32_t>(std::floor(Lz + MAP_HALF));
		int32_t Gx = static_cast<int32_t>(std::floor(X0)), Gz = static_cast<int32_t>(std::floor(Z0)), Count = 0;
		if (Gx < 0 || Gz < 0 || Gx >= MAP_N || Gz >= MAP_N || Ex < 0 || Ez < 0 || Ex >= MAP_N || Ez >= MAP_N) return Out;
		double Tx = Dx > 0 ? (Gx + 1 - X0) / Dx : Dx < 0 ? (X0 - Gx) / -Dx : 1e300;
		double Tz = Dz > 0 ? (Gz + 1 - Z0) / Dz : Dz < 0 ? (Z0 - Gz) / -Dz : 1e300;
		for (int32_t Left = std::abs(Ex - Gx) + std::abs(Ez - Gz); Left > 0 && Count < WallsCount; --Left)
		{
			const bool AlongX = Gz == Ez || (Gx != Ex && Tx < Tz);
			const double At = AlongX ? Tx : Tz;
			const int32_t D = AlongX ? (Dx > 0 ? 1 : 3) : (Dz > 0 ? 2 : 0);
			const uint8_t Kind = W.Edges[(Gz * MAP_N + Gx) * 4 + D];
			if (AlongX) { Gx += DIR_X[D]; Tx += 1 / std::fabs(Dx); }
			else { Gz += DIR_Z[D]; Tz += 1 / std::fabs(Dz); }
			if (Kind != Edge::STRUCT && Kind != Edge::FENCE) continue;
			if (Sy + (Ly + 1.5 - Sy) * At > W.HeightAt(Sx + Dx * At, Sz + Dz * At) + WallTop) continue;
			Out.T = Times(Out.T, Of(Kind));
			Out.Stopped = true;
			++Count;
		}
		return Out;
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

Heard Trace(const World& W, const SoundPoint& Source, double R, double Reach, const SoundPoint& Listener, const std::string& Kind)
{
	using namespace acoustics;
	const Bands Mix = MixOf(Kind);
	Heard Out;
	Out.FromX = Source.X; Out.FromY = Source.Y; Out.FromZ = Source.Z;
	const int32_t Sb = W.BOf[Source.Node], B = W.BOf[Listener.Node];
	const bool Boom = R >= Booming;
	auto Give = [&](double Len, const Bands& T)
	{
		Out.Reached = true; Out.Length = Len; Out.Through = Weigh(Mix, T);
		Out.Clear = T.Lo > 0 ? std::min(1.0, T.Hi / T.Lo) : 0.0;
		return Out;
	};
	const double Direct = Length3(Listener.X - Source.X, Listener.Y - Source.Y, Listener.Z - Source.Z);
	if (Sb < 0 && B < 0)
	{
		const Around A = Direct < Reach ? Shadow(W, Reach, Source.X, Source.Y, Source.Z, Listener.X, Listener.Y, Listener.Z) : Around();
		const Walled Fence = !Boom && Direct < Reach ? WallsBetween(W, Source.X, Source.Y, Source.Z, Listener.X, Listener.Y, Listener.Z) : Walled();
		if (A.Extra < 0)
		{
			Out.Shaped = Fence.Stopped;
			return Give(Direct, Fence.T);
		}
		Bands T{Bend(A.Extra, 0), Bend(A.Extra, 1), Bend(A.Extra, 2)};
		if (Boom) T = {std::max(T.Lo, BoomShadow), std::max(T.Mid, BoomShadow * 0.8), std::max(T.Hi, BoomShadow * 0.6)};
		T = Times(T, Fence.T);
		Out.Shaped = true;
		Out.FromX = A.X; Out.FromZ = A.Z;   // it comes round that corner
		return Give(Direct + A.Extra, T);
	}
	Out.Shaped = true;
	if (Boom)
	{
		if (B == Sb)
		{
			const int32_t N = std::abs(W.FloorOf(Listener.Node) - W.FloorOf(Source.Node));
			return Give(Direct, {std::pow(BoomFloor.Lo, N), std::pow(BoomFloor.Mid, N), std::pow(BoomFloor.Hi, N)});
		}
		return Give(Direct, Sb >= 0 && B >= 0 ? Times(BoomWalls, BoomWalls) : BoomWalls);
	}
	if (!(R > 0)) return Out;
	Field Home;
	std::vector<Way> Points{{Source.X, Source.Y, Source.Z, 0, Bands{}}};
	if (Sb >= 0)
	{
		Home = Flood(W, Sb, Reach, Mix, {{CellOf(W, Sb, Source.Node), 0, Bands{}}});
		Points = Home.Exits;
	}
	if (B >= 0)
	{
		Field Other;
		const Field* F = &Home;
		if (B != Sb)
		{
			const std::vector<Seed> Seeds = SeedsFrom(W, B, Reach, Mix, Points);
			if (Seeds.empty()) return Out;
			Other = Flood(W, B, Reach, Mix, Seeds);
			F = &Other;
		}
		const int32_t I = CellOf(W, B, Listener.Node);
		if (!(F->Margin[I] > 0)) return Out;
		if (W.Raycast(Listener.X, Listener.Y, Listener.Z, Source.X, Source.Y, Source.Z) < 0.98) Arrival(W, B, *F, I, Listener, Out);
		return Give(F->Len[I], F->T[I]);
	}
	double Best = -1e300, Len = 0;   // out in the open: by whichever way out serves best
	const Way* Via = nullptr;
	for (const Way& P : Points)
	{
		const double L = P.Len + Length3(Listener.X - P.X, Listener.Y - P.Y, Listener.Z - P.Z), M = Reach * Weigh(Mix, P.T) - L;
		if (M > Best) { Best = M; Len = L; Via = &P; }
	}
	if (!Via || !(Best > 0)) return Out;
	if (W.Raycast(Listener.X, Listener.Y, Listener.Z, Source.X, Source.Y, Source.Z) < 0.98) { Out.FromX = Via->X; Out.FromY = Via->Y; Out.FromZ = Via->Z; }
	const Walled Fence = Len < Reach ? WallsBetween(W, Via->X, Via->Y, Via->Z, Listener.X, Listener.Y, Listener.Z) : Walled();
	return Give(Len, Times(Via->T, Fence.T));
}

namespace acoustics
{
	// share of a sound that one touch of the surfaces takes, by what the building is
	double Soak(const std::string& Type)
	{
		if (Type == "hospital" || Type == "police" || Type == "barracks") return 0.07;                      // tile and concrete
		if (Type == "warehouse" || Type == "barn") return 0.1;                                             // big, bare, metal and boards
		if (Type == "store" || Type == "hardware" || Type == "gas") return 0.18;                            // shelves
		if (Type == "office" || Type == "tower" || Type == "highrise") return 0.2;
		return 0.32;                                                                                       // homes: cloth and furniture
	}
}

RoomShape MeasureRoom(const World& W, const SoundPoint& Ears)
{
	RoomShape Out;
	const int32_t B = W.BOf[Ears.Node];
	if (B < 0) return Out;
	const Building& Bd = W.Buildings[B];
	constexpr int32_t Ways = 12;
	constexpr double Far = 30, Turn = 6.283185307179586;
	const double West = Bd.Cx - MAP_HALF, North = Bd.Cz - MAP_HALF, East = West + Bd.W, South = North + Bd.D;
	double Sum = 0, Out_ = 0;
	for (int32_t I = 0; I < Ways; ++I)
	{
		const double Dx = std::cos(Turn * (I + 0.5) / Ways), Dz = std::sin(Turn * (I + 0.5) / Ways);
		// how far this way the outer wall is
		const double ToX = Dx > 1e-9 ? (East - Ears.X) / Dx : Dx < -1e-9 ? (West - Ears.X) / Dx : Far;
		const double ToZ = Dz > 1e-9 ? (South - Ears.Z) / Dz : Dz < -1e-9 ? (North - Ears.Z) / Dz : Far;
		const double Edge = std::max(0.0, std::min(ToX, ToZ)), Reach = std::min(Far, Edge + 1.0);
		const double Hit = Reach * W.Raycast(Ears.X, Ears.Y, Ears.Z, Ears.X + Dx * Reach, Ears.Y, Ears.Z + Dz * Reach);
		if (Hit > Edge + 0.5) Out_ += 1;    // nothing stopped it before it was out of doors
		Sum += std::max(0.5, std::min(Hit, Edge));
	}
	const double Radius = Sum / Ways, Floor = Turn / 2 * Radius * Radius, Walls = Turn * Radius * FLOOR_H, Soaks = acoustics::Soak(Bd.Type);
	Out.Indoors = true;
	Out.Open = Out_ / Ways;
	Out.Volume = Floor * FLOOR_H;
	Out.Surface = 2 * Floor + Walls;
	Out.Absorb = (2 * Floor * Soaks + Walls * (Soaks * (1 - Out.Open) + Out.Open)) / Out.Surface;
	Out.Rt60 = 0.161 * Out.Volume / (Out.Surface * Out.Absorb);
	Out.Delay = 4 * Out.Volume / Out.Surface / 343.0;
	Out.Damp = 7000 - 12000 * std::min(0.4, Out.Absorb);
	return Out;
}

double WeatherHearing(double Rain, double Wind, bool Indoors, double Radius)
{
	double Lost = Indoors ? 0.15 * Rain : 0.35 * Rain + 0.15 * std::max(0.0, (Wind - 0.3) / 0.7);
	if (Radius >= 80) Lost *= 0.5;
	return 1 - Lost;
}

std::vector<Echo> Echoes(const World& W, const SoundPoint& Source, const SoundPoint& Listener, int32_t Max)
{
	using namespace acoustics;
	std::vector<Echo> Out;
	if (W.BOf[Source.Node] >= 0 || W.BOf[Listener.Node] >= 0) return Out;
	constexpr double Within = 90, LateBy = 17;   // 17 m more than the direct way is a twentieth of a second: heard apart
	const double Direct = Length3(Listener.X - Source.X, Listener.Y - Source.Y, Listener.Z - Source.Z);
	for (const Building& Bd : W.Buildings)
	{
		const double L = Bd.Cx - MAP_HALF, T = Bd.Cz - MAP_HALF, R = L + Bd.W, Bt = T + Bd.D, Top = Bd.BaseY + Bd.Floors * FLOOR_H;
		if (L > Listener.X + Within || R < Listener.X - Within || T > Listener.Z + Within || Bt < Listener.Z - Within) continue;
		for (int32_t Face = 0; Face < 4; ++Face)
		{
			const bool AlongX = Face == 0 || Face == 2;               // the face runs along x: north and south
			const double Plane = Face == 0 ? T : Face == 1 ? R : Face == 2 ? Bt : L, Side = Face == 1 || Face == 2 ? 1.0 : -1.0;
			const double Sa = (AlongX ? Source.Z : Source.X) - Plane, La = (AlongX ? Listener.Z : Listener.X) - Plane;
			if (Sa * Side <= 0.5 || La * Side <= 0.5) continue;        // both must stand in front of it
			const double F = Sa / (Sa + La);                           // the mirror image of the source, seen from the listener
			const double Along = AlongX ? Source.X + (Listener.X - Source.X) * F : Source.Z + (Listener.Z - Source.Z) * F;
			const double Y = Source.Y + (Listener.Y - Source.Y) * F;
			if (Along < (AlongX ? L : T) || Along > (AlongX ? R : Bt) || Y > Top) continue;
			const double Px = AlongX ? Along : Plane + Side * 0.3, Pz = AlongX ? Plane + Side * 0.3 : Along;
			const double Len = Length3(Px - Source.X, Y - Source.Y, Pz - Source.Z) + Length3(Listener.X - Px, Listener.Y - Y, Listener.Z - Pz);
			if (Len - Direct < LateBy) continue;
			if (Shadow(W, Within * 2, Source.X, Source.Y, Source.Z, Px, Y, Pz).Extra >= 0 || Shadow(W, Within * 2, Px, Y, Pz, Listener.X, Listener.Y, Listener.Z).Extra >= 0) continue;
			Out.push_back({Px, Y, Pz, Len});
		}
	}
	std::sort(Out.begin(), Out.end(), [](const Echo& A, const Echo& B) { return A.Length < B.Length; });
	if (static_cast<int32_t>(Out.size()) > Max) Out.resize(Max);
	return Out;
}
}
