// The outside of one building. Every hole in it is an opening of the server's; everything else is dressing that stays
// within a hand's breadth of the wall at street level and sticks out freely above head height.
#include "Z1CityPlan.h"
#include <algorithm>
#include <iterator>
#include <cmath>
#include <functional>

namespace z1::city
{
namespace
{
	constexpr double Inside = -0.1;   // the room side of an outer wall
	constexpr double Jamb = 0.08;     // masonry left at each end of a run of windows

	struct Run { int32_t S0, S1; uint8_t Class; };  // 0 wall, 1 window, 2 door

	class ShellMaker
	{
	public:
		ShellMaker(const Plan& InPlan, int32_t InLod) : P(InPlan), L(InPlan.Look), Lod(InLod), T(InPlan.Look.Stand), G(InPlan.Look.Glass), H(InPlan.Top()) {}

		Mesh Make()
		{
			for (int32_t Q = 0; Q < 4; ++Q)
			{
				Side = Q;
				N = P.Len(Q);
				B.F = P.Side(Q);
				bFront = Q == P.Face;
				const size_t First = B.M.Verts.size();
				Kindle();
				Foot();
				for (int32_t F = 0; F < P.Floors; ++F) Storey(F);
				Dressing();
				Crest();
				Soot(First);
			}
			Roof();
			return std::move(B.M);
		}

	private:
		const Plan& P;
		const Style& L;
		int32_t Lod;
		double T, G, H;
		Brush B;
		int32_t Side = 0, N = 0;
		bool bFront = false;

		// ------------------------------------------------------------------------------------------ small tools

		/** one building in four has had a fire: a few rooms on one side, over one or two storeys */
		std::vector<Run> Burnt[2];
		int32_t FireFloor = -1;
		void Kindle()
		{
			Burnt[0].clear();
			Burnt[1].clear();
			FireFloor = -1;
			Dice D(Hash(P.Seed, 901));
			if (!D.Chance(0.27) || L.How == Facade::Curtain || D.Int(0, 3) != Side) return;
			const int32_t F0 = D.Int(0, P.Floors - 1), S0 = D.Int(2, std::max(2, N - 3));
			for (int32_t K = 0; K < 2 && F0 + K < P.Floors; ++K)
			{
				for (const Run& R : Runs(F0 + K)) if (R.Class == 1 && R.S0 < S0 + 5 - K * 2 && R.S1 > S0 - 4 + K * 2) Burnt[K].push_back(R);
			}
			if (!Burnt[0].empty()) FireFloor = F0;
		}
		/** 0 untouched .. 1 black: a tongue above each burnt window that spreads and thins as it climbs */
		double Sooty(double S, double Y) const
		{
			double Clean = 1.0;
			for (int32_t K = 0; K < 2; ++K) for (const Run& R : Burnt[K])
			{
				const double Up = Y - (FireFloor + K) * FLOOR_H - WIN_TOP, Aside = std::max({0.0, R.S0 - S, S - R.S1}) / (0.8 + 0.25 * std::max(0.0, Up));
				const double Black = std::max(0.0, 1.0 - Aside) * (Up < 0.0 ? std::max(0.0, 1.0 + Up / 1.5) : std::max(0.0, 1.0 - Up / 4.2));
				Clean *= 1.0 - 0.95 * Black * (2.0 - Black);
			}
			return 1.0 - Clean;
		}
		/** a wall panel, cut small where the soot has to fade across it */
		void Sheet(double A, double Y0, double C, double Y1, double Lo, double Hi, const Finish& F, bool bWall)
		{
			bool bNear = false;
			if (FireFloor >= 0 && Lod < 2 && Y1 > FireFloor * FLOOR_H && Y0 < (FireFloor + 1) * FLOOR_H + 7.0)
			{
				for (const std::vector<Run>& List : Burnt) for (const Run& R : List) bNear |= A < R.S1 + 2.2 && C > R.S0 - 2.2;
			}
			if (!bNear) { Paint(F, Lo, Hi, bWall); B.Panel(A, Y0, C, Y1, T); return; }
			const int32_t Ns = std::max(1, static_cast<int32_t>(std::ceil((C - A) / 0.8))), Ny = std::max(1, static_cast<int32_t>(std::ceil((Y1 - Y0) / 0.8)));
			for (int32_t J = 0; J < Ny; ++J)
			{
				Paint(F, Lo + (Hi - Lo) * J / Ny, Lo + (Hi - Lo) * (J + 1) / Ny, bWall);
				for (int32_t I = 0; I < Ns; ++I) B.Panel(A + (C - A) * I / Ns, Y0 + (Y1 - Y0) * J / Ny, A + (C - A) * (I + 1) / Ns, Y0 + (Y1 - Y0) * (J + 1) / Ny, T);
			}
		}
		void Soot(size_t First)
		{
			if (FireFloor < 0) return;
			for (size_t I = First; I < B.M.Verts.size(); ++I)
			{
				Vert& V = B.M.Verts[I];
				const double X = V.X / 100.0 - B.F.X, Z = V.Y / 100.0 - B.F.Z, S = X * B.F.Sx + Z * B.F.Sz, Y = V.Z / 100.0;
				const float Kept = static_cast<float>(1.0 - Sooty(S, Y));
				V.R = V.R * Kept + 0.006f * (1 - Kept);
				V.G = V.G * Kept + 0.006f * (1 - Kept);
				V.B = V.B * Kept + 0.006f * (1 - Kept);
				V.Gloss *= Kept;
			}
		}

		/** dirt gathers at the foot, under the roof edge and under every sill */
		double Dirt(double Y) const
		{
			const double Low = Y < 1.0 ? 0.85 - 0.5 * Y : 0.35;
			const double High = Y > H - 0.9 ? 0.35 + 0.35 * (Y - H + 0.9) / 0.9 : 0.0;
			return std::clamp(std::max(Low, High), 0.0, 1.0);
		}
		void Paint(const Finish& F, double Lo, double Hi, bool bWall = false)
		{
			B.To(bWall ? SlotWall : SlotTrim);
			B.Use(F.Kind, F.Tint, Lo, Hi, F.Kind == Skin::Spandrel ? 1.0 : 0.0);
		}
		void Solid(Skin K, Rgb C, double Grime = 0.35, double Shine = 0.0)
		{
			B.To(SlotTrim);
			B.Use(K, C, Grime, Grime, Shine);
		}
		const Finish& FaceOf(int32_t Floor) const { return Floor < L.StoneFloors ? L.Base : L.Wall; }

		/** the wall itself between two heights: outside, and the plaster inside */
		void Wall(int32_t Floor, double S0, double S1, double Y0, double Y1, double Extra = 0.0)
		{
			if (S1 - S0 < 1e-4 || Y1 - Y0 < 1e-4) return;
			// round the corner, so the two sides meet
			const double A = S0 <= 0.0 ? -T : S0, C = S1 >= N ? N + T : S1;
			const Finish& F = FaceOf(Floor);
			const double Cut = Y0 < 1.0 && Y1 > 1.05 ? 1.0 : Y1;
			const bool bWall = F.Kind == L.Wall.Kind && F.Kind != Skin::Spandrel;
			Sheet(A, Y0, C, Cut, Dirt(Y0) + Extra, Dirt(Cut) + (Cut < Y1 ? 0.0 : Extra * 0.4), F, bWall);
			if (Cut < Y1) Sheet(A, Cut, C, Y1, Dirt(Cut), Dirt(Y1) + Extra * 0.4, F, bWall);
			if (Lod > 0) return;
			Solid(Skin::Stucco, {0.30f, 0.28f, 0.235f}, 0.45);
			B.PanelIn(std::max(S0, 0.1), Y0, std::min(S1, N - 0.1), Y1, Inside);
		}

		std::vector<Run> Runs(int32_t Floor) const
		{
			std::vector<Run> Out;
			for (int32_t S = 0; S < N;)
			{
				auto ClassOf = [&](int32_t At) -> uint8_t
				{
					const uint8_t K = P.Kind(Side, Floor, At);
					return IsWindow(K) ? 1 : IsDoor(K) ? 2 : 0;
				};
				const uint8_t C = ClassOf(S);
				int32_t E = S + 1;
				while (E < N && ClassOf(E) == C) ++E;
				Out.push_back({S, E, C});
				S = E;
			}
			return Out;
		}

		/** the four faces of the hole, from the outside back to the panes, and from the panes into the room */
		void Reveal(int32_t Floor, double S0, double S1, double Y0, double Y1)
		{
			if (Lod > 1) return;
			const Finish& F = FaceOf(Floor);
			Paint({F.Kind == Skin::Spandrel ? Skin::Metal : F.Kind, F.Tint}, 0.55, 0.45);
			Hole(S0, S1, Y0, Y1, G, T);
			if (Lod > 0) return;
			Solid(Skin::Stucco, {0.30f, 0.28f, 0.235f}, 0.5);
			Hole(S0, S1, Y0, Y1, Inside, G);
		}
		void Hole(double S0, double S1, double Y0, double Y1, double O0, double O1)
		{
			B.Quad({S0, Y0, O0}, {S0, Y0, O1}, {S0, Y1, O1}, {S0, Y1, O0}, {1, 0, 0});
			B.Quad({S1, Y0, O0}, {S1, Y0, O1}, {S1, Y1, O1}, {S1, Y1, O0}, {-1, 0, 0});
			B.Quad({S0, Y1, O0}, {S1, Y1, O0}, {S1, Y1, O1}, {S0, Y1, O1}, {0, -1, 0});
			if (Y0 > 0.05) B.Quad({S0, Y0, O0}, {S1, Y0, O0}, {S1, Y0, O1}, {S0, Y0, O1}, {0, 1, 0});
		}

		/** window frames: jambs, head, sill rail, a mullion at every metre and a meeting rail */
		void Frames(double S0, double S1, double Y0, double Y1, bool bSash, double Wide = 0.05)
		{
			const double O0 = G - 0.03, O1 = G + 0.045;
			Solid(Skin::Paint, L.Frame, 0.4, 0.25);
			if (Lod > 0)
			{
				for (double S = std::ceil(S0 + 0.01); S < S1 - 0.01; S += 1.0) B.Panel(S - Wide * 0.6, Y0, S + Wide * 0.6, Y1, O1);
				if (bSash) B.Panel(S0, (Y0 + Y1) * 0.5 - 0.025, S1, (Y0 + Y1) * 0.5 + 0.025, O1);
				return;
			}
			constexpr uint32_t Post = Front | Left | Right | Back, Rail = Front | Top | Bottom | Back;
			B.Box(S0, Y0, O0, S0 + Wide, Y1, O1, Front | Right | Back);
			B.Box(S1 - Wide, Y0, O0, S1, Y1, O1, Front | Left | Back);
			B.Box(S0 + Wide, Y0, O0, S1 - Wide, Y0 + Wide, O1, Front | Top | Back);
			B.Box(S0 + Wide, Y1 - Wide, O0, S1 - Wide, Y1, O1, Front | Bottom | Back);
			for (double S = std::ceil(S0 + 0.01); S < S1 - 0.01; S += 1.0) B.Box(S - Wide * 0.6, Y0 + Wide, O0, S + Wide * 0.6, Y1 - Wide, O1, Post);
			if (bSash)
			{
				const double M = (Y0 + Y1) * 0.5;
				B.Box(S0 + Wide, M - 0.022, O0 + 0.01, S1 - Wide, M + 0.022, O1 - 0.02, Rail);
			}
		}

		/** louvred shutters where there is wall beside the window, some hanging by one hinge, some gone */
		void Shutters(int32_t Floor, const Run& R, double Y0, double Y1)
		{
			if (Lod > 1) return;
			for (const int32_t Way : {-1, 1})
			{
				const int32_t Beside = Way < 0 ? R.S0 - 1 : R.S1;
				const uint32_t Fate = Hash(P.Seed, static_cast<uint32_t>(Floor * 512 + Beside + 7), static_cast<uint32_t>(Side) + 300u) % 9;
				if (Beside < 0 || Beside >= N || P.Kind(Side, Floor, Beside) != Edge::WALL || Fate == 0) continue;
				const double In = Way < 0 ? R.S0 - 0.08 : R.S1 + 0.08, Out = In + Way * 0.36, Drop = Fate == 1 ? 0.11 : 0.0;
				Solid(Skin::Shutter, L.Accent, 0.55);
				if (Drop > 0.0) B.Quad({In, Y0 - 0.02, T + 0.04}, {Out, Y0 - 0.02 - Drop, T + 0.04}, {Out, Y1 + 0.02 - Drop, T + 0.04}, {In, Y1 + 0.02, T + 0.04}, {0, 0, 1});
				else B.Box(std::min(In, Out), Y0 - 0.02, T, std::max(In, Out), Y1 + 0.02, T + 0.04, Lod == 0 ? NoBack : Front);
				if (Lod > 0 || Drop > 0.0) continue;
				Solid(Skin::Paint, L.Accent, 0.5);
				for (const double Y : {Y0 - 0.02, (Y0 + Y1) * 0.5 - 0.03, Y1 - 0.04}) B.Box(std::min(In, Out), Y, T + 0.04, std::max(In, Out), Y + 0.06, T + 0.05, Front | Top | Bottom);
			}
		}

		/** a frame planted on the wall round the window, with a small shelf over it */
		void Surround(double S0, double S1, double Y0, double Y1)
		{
			Paint(L.Trim, 0.5, 0.45);
			const uint32_t Seen = Lod == 0 ? static_cast<uint32_t>(NoBack) : static_cast<uint32_t>(Front);
			for (const double S : {S0 - 0.12, S1 + 0.0}) B.Box(S, Y0, T, S + 0.12, Y1, T + 0.035, Seen);
			B.Box(S0 - 0.12, Y1, T, S1 + 0.12, Y1 + 0.15, T + 0.035, Seen);
			if (Lod == 0 && P.Type != "cabin" && P.Type != "barracks") B.Box(S0 - 0.17, Y1 + 0.15, T, S1 + 0.17, Y1 + 0.2, T + 0.1, NoBack);
		}

		/** a round head over the server's square one: the filling under the arch, and the stones round it */
		void Arch(double S0, double S1, double Y)
		{
			const double M = (S0 + S1) * 0.5, Half = (S1 - S0) * 0.5, Rise = std::min(0.46, Half * 0.62), R = (Half * Half + Rise * Rise) / (2 * Rise), Low = Y + Rise - R;
			const double End = std::asin(std::min(1.0, Half / R)), Ring = 0.17;
			const int32_t Steps = Lod == 0 ? 9 : 4;
			auto On = [&](int32_t I, double Out) { const double A = -End + 2 * End * I / Steps; return std::pair<double, double>{M + std::sin(A) * Out, Low + std::cos(A) * Out}; };
			for (int32_t I = 0; I < Steps; ++I)
			{
				const auto A = On(I, R), C = On(I + 1, R), D = On(I + 1, R + Ring), E = On(I, R + Ring);
				Solid(Skin::Paint, L.Frame, 0.5);
				B.Quad({A.first, Y - 0.001, T + 0.008}, {C.first, Y - 0.001, T + 0.008}, {C.first, C.second, T + 0.008}, {A.first, A.second, T + 0.008}, {0, 0, 1});
				Paint(L.Trim, 0.4, 0.5);
				B.Quad({A.first, A.second, T + 0.05}, {C.first, C.second, T + 0.05}, {D.first, D.second, T + 0.05}, {E.first, E.second, T + 0.05}, {0, 0, 1});
				if (Lod > 0) continue;
				B.Quad({A.first, A.second, T}, {C.first, C.second, T}, {C.first, C.second, T + 0.05}, {A.first, A.second, T + 0.05}, {(M - A.first) * 0.5, -1, 0});
				B.Quad({E.first, E.second, T}, {D.first, D.second, T}, {D.first, D.second, T + 0.05}, {E.first, E.second, T + 0.05}, {(A.first - M) * 0.5, 1, 0});
			}
			if (Lod == 0) B.Bevel(M - 0.09, Y + Rise - 0.03, T, M + 0.09, Y + Rise + Ring + 0.06, T + 0.09, 0.015);
		}

		void SillAndLintel(int32_t Floor, double S0, double S1, double Y0, double Y1)
		{
			if (Lod > 1) return;
			Paint(L.Trim, 0.6, 0.45);
			if (Lod == 0) B.Bevel(S0 - 0.09, Y0 - 0.11, T - 0.04, S1 + 0.09, Y0 + 0.012, T + 0.075, 0.014);
			else B.Box(S0 - 0.09, Y0 - 0.11, T, S1 + 0.09, Y0 + 0.012, T + 0.075, Front | Top | Bottom);
			if (L.bSurrounds) { Surround(S0, S1, Y0, Y1); return; }
			if (L.bArches && S1 - S0 < 3.2) { Arch(S0, S1, Y1); return; }
			if (!(L.Lintels || L.bArches) || Floor < L.StoneFloors) return;
			Paint(L.Trim, 0.35, 0.5);
			B.Box(S0 - 0.15, Y1 - 0.004, T - 0.02, S1 + 0.15, Y1 + 0.21, T + 0.03, Lod == 0 ? NoBack : Front);
			if (Lod == 0 && P.Type == "apartment" && P.Seed % 3 == 0)  // a keystone
			{
				const double M = (S0 + S1) * 0.5;
				B.Bevel(M - 0.1, Y1 - 0.02, T, M + 0.1, Y1 + 0.27, T + 0.07, 0.015);
			}
		}

		// ------------------------------------------------------------------------------------------ storeys

		void Foot()
		{
			// the foundation down to the lowest ground, and a plinth course with gaps for the doors
			Paint({Skin::Concrete, {0.21f, 0.205f, 0.19f}}, 0.95, 0.75);
			B.Panel(-T, -P.Drop - 0.3, N + T, 0.0, T);
			if (Lod > 1) return;
			const double Up = L.How == Facade::Shop ? 0.18 : 0.42, Out = T + 0.045;
			for (const Run& R : Runs(0))
			{
				if (R.Class == 2) continue;
				const double A = R.S0 == 0 ? -Out : R.S0, C = R.S1 == N ? N + Out : R.S1;
				Paint(L.Base, 0.95, 0.6);
				B.Quad({A, -P.Drop - 0.3, Out}, {C, -P.Drop - 0.3, Out}, {C, Up, Out}, {A, Up, Out}, {0, 0, 1});
				B.Quad({A, Up, Out}, {C, Up, Out}, {C, Up + 0.045, T}, {A, Up + 0.045, T}, {0, 1, 0.5});
				if (Lod > 0) continue;
				if (R.S0 > 0) B.Box(A, -P.Drop - 0.3, T, A + 0.001, Up, Out, Left);
				if (R.S1 < N) B.Box(C - 0.001, -P.Drop - 0.3, T, C, Up, Out, Right);
			}
		}

		void Storey(int32_t F)
		{
			const double Y0 = F * FLOOR_H, Y1 = Y0 + FLOOR_H;
			if (L.How == Facade::Shop && bFront) { ShopFront(); return; }
			for (const Run& R : Runs(F))
			{
				if (R.Class == 0) { Blank(F, R, Y0, Y1); continue; }
				if (R.Class == 2) { Entrance(F, R, Y0, Y1); continue; }
				const bool bGlassy = L.How == Facade::Curtain && F >= L.StoneFloors;
				const double A = R.S0 + (bGlassy ? 0.0 : Jamb), C = R.S1 - (bGlassy ? 0.0 : Jamb), Lo = Y0 + SILL_H, Hi = Y0 + WIN_TOP;
				Wall(F, R.S0, R.S1, Y0, Lo, bGlassy ? 0.0 : 0.3);
				Wall(F, R.S0, R.S1, Hi, Y1);
				Wall(F, R.S0, A, Lo, Hi);
				Wall(F, C, R.S1, Lo, Hi);
				Reveal(F, A, C, Lo, Hi);
				if (bGlassy) continue;  // its bars are drawn in one go over the whole height
				if (Lod < 2 && (Lod == 0 || P.Floors <= 6 || F < 3)) Frames(A, C, Lo, Hi, L.Sash);
				if (L.bShutters) Shutters(F, R, Lo, Hi);
				if (L.How == Facade::Punched || L.How == Facade::Shop || F < L.StoneFloors || L.bSurrounds) SillAndLintel(F, A, C, Lo, Hi);
				else if (Lod < 2) { Paint(L.Trim, 0.6, 0.45); B.Box(A - 0.02, Lo - 0.06, T, C + 0.02, Lo + 0.01, T + 0.05, Front | Top | Bottom); }
			}
		}

		/** a stretch with no openings. The server has solid wall here, so a blind window may be boarded right across */
		void Blank(int32_t F, const Run& R, double Y0, double Y1)
		{
			if ((L.How != Facade::Punched && !(L.How == Facade::Shop)) || Lod > 1 || F < 0) { Wall(F, R.S0, R.S1, Y0, Y1); return; }
			double At = R.S0;
			for (int32_t S = R.S0; S < R.S1; ++S)
			{
				const uint32_t H1 = Hash(P.Seed, static_cast<uint32_t>(F * 512 + S), static_cast<uint32_t>(Side) + 40u);
				if (S < 1 || S + 1 >= N || S - At < 0.5 || S + 1.5 > R.S1 || H1 % 5 != 0) continue;
				const double A = S + 0.05, C = S + 0.95, Lo = Y0 + SILL_H, Hi = Y0 + WIN_TOP;
				Wall(F, At, A, Y0, Y1);
				Wall(F, A, C, Y0, Lo, 0.3);
				Wall(F, A, C, Hi, Y1);
				Reveal(F, A, C, Lo, Hi);
				Solid(Skin::Paint, {0.006f, 0.006f, 0.007f}, 0.6);
				B.Panel(A, Lo, C, Hi, G - 0.02);
				if (Lod == 0) { Solid(Skin::Stucco, {0.30f, 0.28f, 0.235f}, 0.45); B.PanelIn(A, Lo, C, Hi, Inside); }
				Frames(A, C, Lo, Hi, L.Sash);
				SillAndLintel(F, A, C, Lo, Hi);
				Boards(A, C, Lo, Hi, H1);
				At = C;
			}
			Wall(F, At, R.S1, Y0, Y1);
		}

		void Boards(double A, double C, double Lo, double Hi, uint32_t Seed)
		{
			Dice D(Seed);
			if (D.Chance(0.4))  // one sheet of plywood
			{
				Solid(Skin::RawWood, {0.27f, 0.17f, 0.085f}, 0.6);
				B.Box(A - 0.04, Lo - 0.03, T + 0.005, C + 0.05, Hi + 0.05, T + 0.028, NoBack);
				return;
			}
			const int32_t Count = D.Int(3, 5);
			for (int32_t I = 0; I < Count; ++I)
			{
				const double Y = Lo + (Hi - Lo) * (I + 0.5) / Count, Tilt = D.Range(-0.09, 0.09), W = D.Range(0.13, 0.19);
				const float Tone = static_cast<float>(D.Range(0.7, 1.15));
				Solid(Skin::RawWood, {0.19f * Tone, 0.135f * Tone, 0.085f * Tone}, 0.5);
				B.Bar({A - D.Range(0.08, 0.16), Y - Tilt, T + 0.02 + 0.006 * (I & 1)}, {C + D.Range(0.08, 0.16), Y + Tilt, T + 0.02 + 0.006 * (I & 1)}, 0.026, W);
			}
		}

		/** the way in: a frame round the server's doorway, a light over it, and a stone surround on the front */
		void Entrance(int32_t F, const Run& R, double Y0, double Y1, bool bShop = false)
		{
			const double A = R.S0 + 0.05, C = R.S1 - 0.05, Hi = Y0 + DOOR_H;
			const bool bGrand = bFront && F == 0 && !bShop && L.How != Facade::Shed && P.Type != "cabin" && P.Type != "barracks";
			const double Fan = L.How == Facade::Shed ? Hi : Y0 + 2.78;  // the transom light is only look: the server has wall above the door
			Wall(F, R.S0, R.S1, Fan, Y1);
			Wall(F, R.S0, A, Y0, Fan);
			Wall(F, C, R.S1, Y0, Fan);
			Reveal(F, A, C, Y0, Fan);
			if (Fan > Hi)
			{
				Solid(Skin::Spandrel, {0.02f, 0.026f, 0.028f}, 0.5, 1.0);
				B.Panel(A, Hi + 0.06, C, Fan, G);
				Solid(Skin::Stucco, {0.30f, 0.28f, 0.235f}, 0.45);
				if (Lod == 0) B.PanelIn(A, Hi, C, Fan, Inside);
			}
			if (Lod > 1) return;
			Solid(Skin::Paint, L.Accent, 0.45, 0.25);
			const double O0 = G - 0.04, O1 = G + 0.07;
			B.Box(A, Y0, O0, A + 0.06, Fan, O1, Front | Right | Back);
			B.Box(C - 0.06, Y0, O0, C, Fan, O1, Front | Left | Back);
			B.Box(A, Hi - 0.05, O0, C, Hi + 0.06, O1 + 0.01, Front | Top | Bottom | Back);
			if (Fan > Hi) B.Box(A, Fan - 0.05, O0, C, Fan, O1, Front | Bottom);
			// doorstep, half a stair high
			Paint({Skin::Stone, {0.2f, 0.195f, 0.18f}}, 0.8, 0.6);
			B.Box(A - 0.12, -P.Drop - 0.1, G - 0.05, C + 0.12, 0.012, T + 0.28, NoBack);
			if (!bGrand) return;
			Paint(L.Trim, 0.6, 0.35);
			for (const double S : {A - 0.32, C + 0.06})
			{
				B.Bevel(S, -0.05, T - 0.02, S + 0.26, 0.3, T + 0.13, 0.015);
				B.Bevel(S + 0.03, 0.3, T - 0.02, S + 0.23, 2.62, T + 0.09, 0.02);
				B.Bevel(S - 0.01, 2.62, T - 0.02, S + 0.27, 2.78, T + 0.13, 0.015);
			}
			if (P.Type == "house") return;  // the porch roof is there
			B.Moulding(A - 0.4, C + 0.4, {{T, 2.78}, {T + 0.1, 2.78}, {T + 0.1, 2.98}, {T + 0.17, 3.0}, {T + 0.24, 3.08}, {T + 0.24, 3.14}, {T, 3.2}});
		}

		// ------------------------------------------------------------------------------------------ shops

		void ShopFront()
		{
			const std::vector<Run> Bays = Runs(0);
			const double Head = 2.82;       // top of the high lights; the server's glass stops at WIN_TOP
			// 0 painted joinery, 1 aluminium with a lit box, 2 chrome bands and a neon name, 3 a market with a painted board
			const int32_t How = L.Shopfront;
			const Finish Joinery = How == 1 ? Finish{Skin::Metal, {0.17f, 0.17f, 0.165f}} : How == 2 ? Finish{Skin::Metal, {0.24f, 0.24f, 0.235f}} : Finish{Skin::Paint, L.Accent};
			const Finish Riser = How == 1 ? Finish{Skin::Tile, {L.Accent.R * 0.8f + 0.05f, L.Accent.G * 0.8f + 0.05f, L.Accent.B * 0.8f + 0.05f}} : How == 2 ? Finish{Skin::Tile, {0.30f, 0.29f, 0.25f}} : How == 3 ? Finish{Skin::Boards, L.Accent} : Joinery;
			for (const Run& R : Bays)
			{
				if (R.Class == 0)
				{
					// a solid stretch between windows is a shutter pulled down; the ends are piers
					const double A = std::max<double>(R.S0, 1.0), C = std::min<double>(R.S1, N - 1.0);
					if (R.S0 < 1) Wall(0, 0, 1, 0, FLOOR_H);
					if (R.S1 > N - 1) Wall(0, N - 1, N, 0, FLOOR_H);
					if (C - A < 0.5) continue;
					Wall(0, A, C, Head, FLOOR_H);
					Wall(0, A, A + 0.07, 0, Head);
					Wall(0, C - 0.07, C, 0, Head);
					Reveal(0, A + 0.07, C - 0.07, 0, Head);
					const uint32_t Look = Hash(P.Seed, static_cast<uint32_t>(R.S0), 71);
					const float Tone = 0.7f + 0.5f * (Look % 100) / 100.0f;
					Solid(Skin::Shutter, {0.20f * Tone, 0.21f * Tone, 0.205f * Tone}, 0.6);
					B.Panel(A + 0.07, 0.0, C - 0.07, Head, G + 0.05);
					Solid(Skin::Stucco, {0.30f, 0.28f, 0.235f}, 0.45);
					if (Lod == 0) B.PanelIn(A, 0, C, FLOOR_H, Inside);
					if (Lod == 0)
					{
						Solid(Skin::Metal, {0.16f, 0.16f, 0.155f}, 0.5);
						B.Box(A + 0.07, Head - 0.3, G + 0.05, C - 0.07, Head, T - 0.01, Front | Bottom);  // the roller box
						B.Box(A + 0.07, 0.0, G + 0.05, C - 0.07, 0.07, G + 0.09, Front | Top);
						Scrawl(A + 0.15, C - 0.15, 0.7, G + 0.058, Look);
					}
					continue;
				}
				if (R.Class == 2) { Entrance(0, R, 0, FLOOR_H, true); continue; }
				const double A = R.S0 + 0.04, C = R.S1 - 0.04;
				Wall(0, R.S0, R.S1, Head, FLOOR_H);
				Wall(0, R.S0, A, 0, Head);
				Wall(0, C, R.S1, 0, Head);
				Reveal(0, A, C, 0.02, Head);
				// panelled stall riser under the glass
				Paint(Riser, 0.75, 0.4);
				B.Panel(A, 0.0, C, SILL_H - 0.02, G + 0.09);
				Paint(Joinery, 0.75, 0.4);
				if (Lod < 2)
				{
					B.Box(A, SILL_H - 0.06, G, C, SILL_H + 0.03, T + 0.02, Front | Top | Bottom);
					B.Box(A, WIN_TOP - 0.03, G - 0.03, C, WIN_TOP + 0.08, G + 0.1, Front | Top | Bottom);
					B.Box(A, Head - 0.06, G, C, Head, G + 0.1, Front | Bottom);
				}
				if (Lod == 0)
				{
					for (int32_t S = R.S0; S < R.S1; ++S)
					{
						const uint32_t Bill = Hash(P.Seed, static_cast<uint32_t>(S), 415);
						if (Bill % (How == 3 ? 2 : 4) == 0) { Poster(S + 0.42, SILL_H + 0.06, G + 0.012, Bill >> 4); Paint(Joinery, 0.75, 0.4); }
						if (How != 0) continue;
						const double Pa = std::max(A, S + 0.0) + 0.1, Pc = std::min(C, S + 1.0) - 0.1;
						B.Box(Pa, 0.17, G + 0.09, Pc, SILL_H - 0.15, G + 0.115, NoBack);
					}
					Solid(Skin::Stucco, {0.30f, 0.28f, 0.235f}, 0.45);
					B.PanelIn(R.S0, 0, R.S1, SILL_H, Inside);
					B.PanelIn(R.S0, WIN_TOP, R.S1, FLOOR_H, Inside);
				}
				Solid(Skin::Spandrel, {0.020f, 0.026f, 0.028f}, 0.55, 1.0);
				B.Panel(A, WIN_TOP + 0.05, C, Head, G);
				if (Lod < 2)
				{
					Paint(Joinery, 0.45, 0.4);
					for (int32_t S = R.S0 + 1; S < R.S1; ++S) B.Box(S - 0.03, SILL_H, G - 0.03, S + 0.03, Head, G + 0.06, Front | Left | Right | Back);
					B.Box(A, SILL_H, G - 0.03, A + 0.06, Head, G + 0.08, Front | Right | Back);
					B.Box(C - 0.06, SILL_H, G - 0.03, C, Head, G + 0.08, Front | Left | Back);
				}
			}
			if (How == 1) LitBox();
			else if (How == 2) Neon();
			else Fascia(Joinery);
			if (Lod < 2 && (How == 0 || How == 3)) Awnings(Bays);
		}

		/** a long box with panels that used to glow. Some have fallen out and show the tubes */
		void LitBox()
		{
			const double Y0 = 2.9, Y1 = 3.78, O = T + 0.26;
			Paint({Skin::Metal, {0.10f, 0.10f, 0.10f}}, 0.6, 0.4);
			B.Box(0.25, Y0, T - 0.01, N - 0.25, Y1, O, Lod == 0 ? NoBack : Front | Top | Bottom);
			if (Lod > 1 || !L.Sign) return;
			const Rgb Glow = P.Seed & 16 ? Rgb{0.40f, 0.39f, 0.34f} : L.Accent;
			const int32_t Cells = std::max(3, static_cast<int32_t>((N - 0.7) / 1.5));
			Dice D(Hash(P.Seed, 431));
			const int32_t Out1 = D.Chance(0.6) ? (D.Chance(0.5) ? 0 : Cells - 1) : -1;
			for (int32_t I = 0; I < Cells; ++I)
			{
				const double A = 0.32 + (N - 0.64) * I / Cells + 0.012, C = 0.32 + (N - 0.64) * (I + 1) / Cells - 0.012;
				if (I == Out1)
				{
					Solid(Skin::Metal, {0.05f, 0.05f, 0.048f}, 0.8);
					B.Panel(A, Y0 + 0.07, C, Y1 - 0.07, O + 0.003);
					Solid(Skin::Paint, {0.33f, 0.33f, 0.32f}, 0.5);
					if (Lod == 0) for (const double Y : {Y0 + 0.25, Y0 + 0.45, Y0 + 0.65}) B.Rod({A + 0.05, Y, O + 0.02}, {C - 0.05, Y, O + 0.02}, 0.014, 6);
					continue;
				}
				Solid(Skin::Paint, Glow, 0.4 + 0.2 * D.Next(), 0.55);
				B.Panel(A, Y0 + 0.07, C, Y1 - 0.07, O + 0.004);
			}
			double Tall = 0.52;
			const double Room = N - 0.9 - (Out1 >= 0 ? 2.0 * (N - 0.64) / Cells : 0.0);
			if (Brush::TextWidth(L.Sign, Tall) > Room) Tall *= Room / Brush::TextWidth(L.Sign, Tall);
			Solid(Skin::Paint, P.Seed & 16 ? L.Accent : Rgb{0.44f, 0.43f, 0.38f}, 0.4, 0.4);
			B.Text(L.Sign, (N - Brush::TextWidth(L.Sign, Tall)) * 0.5, (Y0 + Y1 - Tall) * 0.5, O + 0.004, O + 0.012, Tall, Tall * 0.19, Lod == 0);
		}

		/** three chrome bands round the front, a flat canopy with a round nose, and the name in tube letters on top of it */
		void Neon()
		{
			const double Out = T + 0.95, Y = 2.88;
			for (int32_t I = 0; I < 3; ++I)
			{
				Solid(Skin::Metal, {0.27f, 0.27f, 0.265f}, 0.35, 0.8);
				B.Box(0.2, 3.62 + I * 0.16, T, N - 0.2, 3.69 + I * 0.16, T + 0.05, Lod == 0 ? NoBack : Front);
			}
			Paint({Skin::Paint, L.Accent}, 0.5, 0.4);
			B.Box(0.3, Y, T - 0.01, N - 0.3, Y + 0.28, Out, NoBack);
			if (Lod > 1) return;
			Solid(Skin::Metal, {0.27f, 0.27f, 0.265f}, 0.4, 0.8);
			for (const double Q : {Y + 0.03, Y + 0.2}) B.Rod({0.28, Q + 0.025, Out}, {N - 0.28, Q + 0.025, Out}, 0.035, Lod == 0 ? 8 : 4);
			if (!L.Sign) return;
			double Tall = 0.78;
			const double Room = N - 1.6;
			if (Brush::TextWidth(L.Sign, Tall) > Room) Tall *= Room / Brush::TextWidth(L.Sign, Tall);
			const double W = Brush::TextWidth(L.Sign, Tall), S = (N - W) * 0.5;
			Letters(L.Sign, S, Y + 0.36, Out - 0.22, Tall, P.Seed & 32 ? Rgb{0.42f, 0.10f, 0.07f} : Rgb{0.12f, 0.34f, 0.38f});
			if (Lod > 0) return;
			Solid(Skin::Metal, {0.05f, 0.05f, 0.05f}, 0.6);
			for (const double Q : {Y + 0.33, Y + 0.38 + Tall}) B.Rod({S - 0.1, Q, Out - 0.24}, {S + W + 0.1, Q, Out - 0.24}, 0.018, 5);
			for (double At = S; At < S + W + 0.2; At += 1.1) B.Rod({At, Y + 0.28, Out - 0.24}, {At, Y + 0.38 + Tall, Out - 0.24}, 0.018, 5);
		}

		void Fascia(const Finish& Joinery)
		{
			// the sign board runs the width of the front, over the roof line, between two console brackets
			const double Y0 = 2.92, Y1 = 3.62, O = T + 0.1;
			Paint(Joinery, 0.5, 0.35);
			B.Box(0.35, Y0, T - 0.01, N - 0.35, Y1, O, Lod == 0 ? NoBack : Front | Top | Bottom);
			if (Lod > 1) return;
			Paint(L.Trim, 0.4, 0.5);
			B.Moulding(0.2, N - 0.2, {{T, Y1}, {O + 0.02, Y1}, {O + 0.08, Y1 + 0.06}, {O + 0.16, Y1 + 0.08}, {O + 0.16, Y1 + 0.13}, {T, Y1 + 0.17}});
			B.Box(0.3, Y0 - 0.05, T - 0.01, N - 0.3, Y0, O + 0.03, NoBack);
			for (const double S : {0.12, N - 0.42})
			{
				B.Bevel(S, Y0 - 0.12, T - 0.02, S + 0.3, Y1 + 0.1, O + 0.13, 0.03);
				if (Lod == 0) B.Drum(S + 0.15, O + 0.02, Y0 - 0.3, Y0 - 0.12, 0.05, 0.13, 10, false);
			}
			if (!L.Sign) return;
			double Tall = 0.44;
			const double Room = N - 1.8;
			const double Wide = Brush::TextWidth(L.Sign, Tall);
			if (Wide > Room) Tall *= Room / Wide;
			const double W = Brush::TextWidth(L.Sign, Tall);
			const bool bPale = P.Seed & 8;
			Solid(Skin::Paint, bPale ? Rgb{0.42f, 0.37f, 0.26f} : Rgb{0.46f, 0.43f, 0.37f}, 0.5, 0.2);
			Letters(L.Sign, (N - W) * 0.5, (Y0 + Y1 - Tall) * 0.5, O, Tall, B.Tint);
			if (Lod > 0) return;
			// goose-neck lamps over the board
			Solid(Skin::Metal, {0.03f, 0.03f, 0.03f}, 0.4);
			for (double S = 1.6; S < N - 1.2; S += 2.6)
			{
				B.Rod({S, Y1 + 0.15, T + 0.1}, {S, Y1 + 0.42, T + 0.34}, 0.014, 5);
				B.Rod({S, Y1 + 0.42, T + 0.34}, {S, Y1 + 0.36, T + 0.6}, 0.014, 5);
				B.Drum(S, T + 0.62, Y1 + 0.2, Y1 + 0.36, 0.13, 0.04, 10);
			}
		}

		/** raised letters, some fallen off (their shape stays, paler than the board) and some slipped */
		void Letters(const char* Words, double S, double Y, double O, double Tall, Rgb Colour)
		{
			// one letter gone and one slipped at most, or nobody could read the shop's name
			int32_t Long = 0;
			while (Words[Long]) ++Long;
			const int32_t Lost = 1 + static_cast<int32_t>(Hash(P.Seed, 811) % static_cast<uint32_t>(std::max(1, Long * 3 / 2))), Slipped = 1 + static_cast<int32_t>(Hash(P.Seed, 812) % static_cast<uint32_t>(std::max(1, Long * 2)));
			for (int32_t I = 0; I < Long; ++I)
			{
				const char One[2] = {Words[I], 0};
				const double At = I == 0 ? 0.0 : LetterAt(Words, I, Tall);
				if (Words[I] == ' ') continue;
				if (I == Lost && I + 1 < Long)  // the last one stays: BAKERY without it is another word
				{
					Solid(Skin::Paint, {L.Accent.R * 0.45f + 0.02f, L.Accent.G * 0.45f + 0.02f, L.Accent.B * 0.45f + 0.02f}, 0.8);
					B.Text(One, S + At, Y, O + 0.003, O + 0.003, Tall, Tall * 0.17, false);
					continue;
				}
				Solid(Skin::Paint, Colour, 0.6, 0.2);
				B.Text(One, S + At, I == Slipped ? Y - Tall * 0.24 : Y, O, O + 0.045, Tall, Tall * 0.17, Lod == 0);
			}
		}
		static double LetterAt(const char* Words, int32_t Upto, double Tall)
		{
			double At = 0;
			for (int32_t I = 0; I < Upto; ++I) At += (Words[I] == ' ' ? 3.2 : Words[I] == 'I' || Words[I] == '\'' || Words[I] == '.' ? 3.8 : 5.6) * Tall / 6.0;
			return At;
		}

		/** a bill pasted or taped up: paper, a headline, and lines nobody reads any more */
		void Poster(double S, double Y, double O, uint32_t Seed)
		{
			static const char* const Heads[] = {"MISSING", "CURFEW", "EVACUATE", "BOIL WATER", "HAVE YOU SEEN", "CLOSED", "NO FUEL", "STAY INSIDE"};
			static const Rgb Papers[] = {{0.33f, 0.31f, 0.25f}, {0.30f, 0.29f, 0.26f}, {0.32f, 0.25f, 0.09f}, {0.27f, 0.10f, 0.07f}};
			const double W = 0.36, H1 = 0.5, Tilt = ((Seed >> 3) % 9 - 4.0) * 0.004;
			const char* Head = Heads[Seed % std::size(Heads)];
			Solid(Skin::Cloth, Papers[(Seed >> 7) % std::size(Papers)], 0.7);
			// one corner has come away
			B.Quad({S, Y - Tilt, O}, {S + W, Y + Tilt, O}, {S + W, Y + H1 + Tilt, O + (Seed & 64 ? 0.05 : 0.0)}, {S, Y + H1 - Tilt, O + (Seed & 64 ? 0.0 : 0.012)}, {0, 0, 1});
			Solid(Skin::Paint, {0.02f, 0.02f, 0.02f}, 0.2);
			double Tall = 0.055;
			const double Wide = Brush::TextWidth(Head, Tall);
			if (Wide > W - 0.05) Tall *= (W - 0.05) / Wide;
			B.Text(Head, S + (W - Brush::TextWidth(Head, Tall)) * 0.5, Y + H1 - 0.05 - Tall, O + 0.052 * (Seed & 64 ? 0.5 : 0.0) + 0.006, O + 0.006, Tall, Tall * 0.17, false);
			if (Seed % 8 == 0 || Seed % 8 == 4) { Solid(Skin::Paint, {0.08f, 0.075f, 0.07f}, 0.5); B.Panel(S + 0.09, Y + 0.15, S + W - 0.09, Y + 0.37, O + 0.006); }
			for (int32_t I = 0; I < 3; ++I) B.Panel(S + 0.04, Y + 0.04 + I * 0.032, S + W - 0.04 - 0.05 * ((Seed >> I) & 1), Y + 0.048 + I * 0.032, O + 0.006);
		}

		void Awnings(const std::vector<Run>& Bays)
		{
			if (P.Seed % 4 == 3 && L.Shopfront != 3) return;
			const bool bStripes = L.Shopfront == 3 || (P.Seed >> 4 & 1);
			const Rgb Dark = L.Accent, Pale{0.36f, 0.33f, 0.27f};
			for (const Run& R : Bays)
			{
				if (R.Class == 0 || R.S1 - R.S0 < 2) continue;
				Dice D(Hash(P.Seed, static_cast<uint32_t>(R.S0), 91));
				if (D.Chance(0.25)) continue;  // torn down long ago
				const double A = R.S0 + 0.05, C = R.S1 - 0.05, High = 2.86, Low = 2.40, Out = T + 1.15;
				const int32_t Count = std::max(2, static_cast<int32_t>((C - A) / 0.32));
				for (int32_t I = 0; I < Count; ++I)
				{
					const double Sa = A + (C - A) * I / Count, Sc = A + (C - A) * (I + 1) / Count;
					if (Lod == 0 && D.Chance(0.09)) continue;  // a strip has rotted out
					const double Sag = 0.05 * std::sin((I + 0.5) / Count * 3.14159) + D.Range(0.0, 0.03);
					Solid(Skin::Cloth, bStripes && (I & 1) ? Pale : Dark, 0.7);
					const V3 Q[4] = {{Sa, High, T}, {Sc, High, T}, {Sc, Low, Out}, {Sa, Low, Out}};
					const V3 M0{Sa, (High + Low) * 0.5 - Sag, (T + Out) * 0.5}, M1{Sc, (High + Low) * 0.5 - Sag, (T + Out) * 0.5};
					for (const double Up : {1.0, -1.0})  // seen from above and below
					{
						B.Quad(Q[0], Q[1], M1, M0, {0, Up, Up * 0.4});
						B.Quad(M0, M1, Q[2], Q[3], {0, Up, Up * 0.4});
						const double Hem = Low - 0.17 - (bStripes && (I & 1) ? 0.03 : 0.0);
						B.Quad(Q[3], Q[2], {Sc, Hem, Out + 0.01}, {Sa, Hem, Out + 0.01}, {0, 0, Up});
					}
				}
				if (Lod > 0) continue;
				Solid(Skin::Metal, {0.10f, 0.10f, 0.095f}, 0.6);
				B.Rod({A, Low, Out}, {C, Low, Out}, 0.016, 5);
				for (const double S : {A, (A + C) * 0.5, C})
				{
					B.Rod({S, High, T}, {S, Low, Out}, 0.013, 5);
					B.Rod({S, 2.3, T}, {S, Low, Out}, 0.013, 5);
				}
			}
		}

		/** sprayed letters. Only words of our own */
		void Scrawl(double A, double C, double Y, double O, uint32_t Seed)
		{
			static const char* const Words[] = {"NO FOOD", "KEEP OUT", "THEY HEAR YOU", "GONE NORTH", "HAVEN", "DEAD INSIDE", "STAY QUIET", "TAKEN", "GO HOME", "RUN"};
			static const Rgb Cans[] = {{0.30f, 0.02f, 0.015f}, {0.35f, 0.34f, 0.32f}, {0.01f, 0.01f, 0.012f}, {0.03f, 0.12f, 0.22f}};
			if (Seed % 3 == 0) return;
			const char* W = Words[(Seed >> 4) % std::size(Words)];
			double Tall = 0.55;
			const double Wide = Brush::TextWidth(W, Tall);
			if (Wide > C - A) Tall *= (C - A) / Wide;
			if (Tall < 0.16) return;
			Solid(Skin::Paint, Cans[(Seed >> 9) % std::size(Cans)], 0.35);
			B.Text(W, A + (C - A - Brush::TextWidth(W, Tall)) * 0.5, Y, O, O, Tall, Tall * 0.13, false);
		}

		// ------------------------------------------------------------------------------------------ whole-height dressing

		void Dressing()
		{
			if (L.How == Facade::Curtain) Bars();
			if (L.Piers > 0) Piers();
			if (L.How == Facade::Bands) Ribbons();
			if (L.StoneFloors > 0 && L.StoneFloors < P.Floors) Course(L.StoneFloors * FLOOR_H, 0.32, 0.16);
			else if (L.Belt && P.Floors > 1 && L.How != Facade::Bands) Course(FLOOR_H, 0.24, 0.09);
			if (P.Type == "highrise" && P.Floors > 6) for (int32_t F = 6; F < P.Floors; F += 5) Course(F * FLOOR_H, 0.22, 0.07);
			if (L.bQuoins) Quoins();
			if (L.bBusiness && bFront && Lod < 2) Businesses();
			if (P.Type == "house" && bFront) Porch();
			if (L.bBigDoors && bFront) BigDoors();
			if (L.Painted) Painted();
			if (L.bGallery && bFront) Gallery();
			if (L.RoofSign && bFront) RoofSign();
			if (P.Floors >= 9 && P.Type == "tower") TopSign();
			if (Lod == 0 && bFront && (P.Type == "apartment" || P.Type == "highrise" || P.Type == "house")) Searched();
			if (P.Type == "hospital" && bFront) HospitalFront();
			if (P.Type == "police" && bFront) PoliceFront();
			if ((P.Type == "tower" || P.Type == "highrise") && bFront) Lobby();
			if (Lod == 0) Pipes();
			if (Lod == 0 && !bFront && L.How != Facade::Curtain) Tags();
		}

		/** dressed stones up both corners, long and short by turns */
		void Quoins()
		{
			if (Lod > 1) return;
			Paint(L.Trim, 0.6, 0.5);
			const double Base = 0.47, Tall = 0.42, Up = H - (L.Cornice ? 0.46 : 0.05);
			if (Lod == 1)
			{
				for (const double S : {-T - 0.03, N + T - 0.4}) B.Panel(S, Base, S + 0.43, Up, T + 0.03);
				return;
			}
			int32_t K = 0;
			for (double Y = Base; Y + Tall <= Up + 0.01; Y += Tall, ++K)
			{
				const double Long = (K + Side) & 1 ? 0.56 : 0.34;
				B.Box(-T - 0.03, Y + 0.012, T - 0.01, -T + Long, Y + Tall - 0.012, T + 0.03, Front | Top | Right);
				B.Box(N + T - Long, Y + 0.012, T - 0.01, N + T + 0.03, Y + Tall - 0.012, T + 0.03, Front | Top | Left);
			}
		}

		/** the small firms on the ground floor of an office block: a board over each of their windows, some with a blind */
		void Businesses()
		{
			static const char* const Firms[] = {"TRAVEL", "TAX HELP", "DENTAL", "LAW OFFICE", "INSURANCE", "REALTY", "PRINT & COPY", "OPTICIAN", "BANK", "TAILOR", "EMPLOYMENT", "PHONE REPAIR", "ACCOUNTS", "TRANSLATION", "NOTARY", "PHOTO STUDIO", "TICKETS", "LOANS"};
			uint32_t K = Hash(P.Seed, 641);
			const double Door = DoorMiddle();
			for (const Run& R : Runs(0))
			{
				if (R.Class != 1 || R.S1 - R.S0 < 3) continue;
				// a long run of glass is let to more than one
				const int32_t Lots = std::max(1, (R.S1 - R.S0) / 6);
				for (int32_t I = 0; I < Lots; ++I)
				{
					const double A = R.S0 + (R.S1 - R.S0) * static_cast<double>(I) / Lots + 0.08, C = R.S0 + (R.S1 - R.S0) * static_cast<double>(I + 1) / Lots - 0.08;
					if (std::fabs((A + C) * 0.5 - Door) < 2.6 + (C - A) * 0.5 && P.Type == "tower") continue;  // the lobby's canopy hangs there
					K += 5 + (K >> 9 & 1);
					const uint32_t Look = Hash(K, static_cast<uint32_t>(R.S0), 3);
					const Rgb Colours[] = {{0.020f, 0.055f, 0.110f}, {0.130f, 0.020f, 0.018f}, {0.022f, 0.070f, 0.042f}, {0.330f, 0.310f, 0.260f}, {0.030f, 0.030f, 0.032f}, {0.250f, 0.150f, 0.025f}};
					const uint32_t Pick = Look % std::size(Colours);
					const double Y0 = 2.44, Y1 = 2.98;
					Solid(Skin::Paint, Colours[Pick], 0.5, 0.3);
					B.Box(A, Y0, T, C, Y1, T + 0.09, Lod == 0 ? NoBack : Front);
					if (Lod > 0) continue;
					Solid(Skin::Metal, {0.14f, 0.14f, 0.135f}, 0.5, 0.4);
					for (const double Y : {Y0 - 0.03, Y1}) B.Box(A - 0.02, Y, T, C + 0.02, Y + 0.03, T + 0.11, NoBack);
					const char* Firm = Firms[K % std::size(Firms)];
					double Tall = 0.32;
					const double Wide = Brush::TextWidth(Firm, Tall), Room = C - A - 0.4;
					if (Wide > Room) Tall *= Room / Wide;
					Solid(Skin::Paint, Pick == 3 ? Rgb{0.05f, 0.05f, 0.055f} : Rgb{0.42f, 0.40f, 0.35f}, 0.45, 0.2);
					B.Text(Firm, (A + C) * 0.5 - Brush::TextWidth(Firm, Tall) * 0.5, (Y0 + Y1 - Tall) * 0.5, T + 0.09, T + 0.105, Tall, Tall * 0.17);
				}
			}
		}

		/** a small tiled roof on brackets over a house's door */
		void Porch()
		{
			if (Lod > 1) return;
			const double M = std::clamp(DoorMiddle(), 1.2, N - 1.2), Half = 1.05, Y = 2.62, Deep = 1.05;
			Paint(L.Cover, 0.7, 0.6);
			B.Quad({M - Half, Y, T + Deep}, {M + Half, Y, T + Deep}, {M + Half, Y + 0.52, T}, {M - Half, Y + 0.52, T}, {0, 1, 0.6});
			Paint(L.Trim, 0.5, 0.5);
			B.Quad({M - Half, Y - 0.06, T + Deep}, {M + Half, Y - 0.06, T + Deep}, {M + Half, Y - 0.06, T}, {M - Half, Y - 0.06, T}, {0, -1, 0});
			B.Quad({M - Half, Y - 0.06, T + Deep}, {M + Half, Y - 0.06, T + Deep}, {M + Half, Y, T + Deep}, {M - Half, Y, T + Deep}, {0, 0, 1});
			for (const double Q : {-1.0, 1.0})
			{
				B.Tri({M + Q * Half, Y - 0.06, T + Deep}, {M + Q * Half, Y - 0.06, T}, {M + Q * Half, Y + 0.52, T}, {Q, 0, 0});
				if (Lod == 0) { B.Bar({M + Q * (Half - 0.1), Y - 0.8, T + 0.05}, {M + Q * (Half - 0.1), Y - 0.1, T + Deep - 0.15}, 0.08, 0.08); B.Box(M + Q * (Half - 0.1) - 0.05, Y - 0.95, T, M + Q * (Half - 0.1) + 0.05, Y - 0.06, T + 0.07, NoBack); }
			}
		}

		/** the name of a shed: on a board over the way in, and large on the end walls under the roof */
		void Painted()
		{
			if (Lod > 1) return;
			const Rgb White{0.36f, 0.35f, 0.31f}, Dark{0.030f, 0.032f, 0.034f};
			const float Bright = L.Wall.Tint.R * 0.3f + L.Wall.Tint.G * 0.6f + L.Wall.Tint.B * 0.1f;
			const Rgb Ink = Bright > 0.19f ? Dark : White;
			const bool bEnd = (P.W >= P.D) == ((Side & 1) != 0);  // the ridge runs along the longer side
			if (bEnd)
			{
				// as large as the gable lets it be, with its foot just over the eaves
				const double Peak = (N * 0.5) * (L.Over == Cap::Barrel ? 0.2 : L.Pitch), Y = H + (Peak > 3.0 ? 0.35 : -0.72);
				double Tall = Peak > 3.0 ? 1.15 : 0.95;
				const double Room = Peak > 3.0 ? N * (1.0 - (Y + Tall - H) / Peak) - 0.8 : N - 1.6;
				if (Room < 1.5) return;
				if (Brush::TextWidth(L.Painted, Tall) > Room) Tall *= Room / Brush::TextWidth(L.Painted, Tall);
				Solid(Skin::Paint, Ink, 0.75);
				B.Text(L.Painted, (N - Brush::TextWidth(L.Painted, Tall)) * 0.5, Y, T + 0.02, T + 0.02, Tall, Tall * 0.17, false);
				return;
			}
			if (!bFront) return;
			// a steep roof's eaves hang lower
			const double Hung = L.Pitch > 0.5 ? 2.26 : 2.40, Deep = L.Pitch > 0.5 ? 0.46 : 0.62;
			const double O = T + (L.bBigDoors ? 0.15 : 0.05);  // clear of the doors' rail
			double Tall = Deep * 0.68;
			const double Room = std::min(N - 2.0, 12.0);
			if (Brush::TextWidth(L.Painted, Tall) > Room) Tall *= Room / Brush::TextWidth(L.Painted, Tall);
			const double W = Brush::TextWidth(L.Painted, Tall), S = (N - W) * 0.5;
			Paint({Skin::Boards, Bright > 0.19f ? White : Dark}, 0.6, 0.5);
			B.Box(S - 0.25, Hung, T, S + W + 0.25, Hung + Deep, O, Lod == 0 ? NoBack : Front);
			Solid(Skin::Paint, Ink, 0.45);
			B.Text(L.Painted, S, Hung + (Deep - Tall) * 0.5, O + 0.005, O + 0.005, Tall, Tall * 0.17, false);
		}

		/** a hangar's sliding leaves, run back on either side of the way in for good */
		void BigDoors()
		{
			if (Lod > 1) return;
			const double M = DoorMiddle(), Wide = 2.9;
			Paint({Skin::Metal, {0.12f, 0.12f, 0.115f}}, 0.6, 0.6);
			B.Box(std::max(0.2, M - 1.6 - Wide * 2), 3.04, T, std::min(N - 0.2, M + 1.6 + Wide * 2), 3.16, T + 0.13, Front | Bottom | Left | Right | Top);
			for (int32_t K = -2; K < 2; ++K)
			{
				const double A = K < 0 ? M - 1.6 + K * Wide : M + 1.6 + K * Wide, C = A + Wide - 0.05;
				if (A < 0.3 || C > N - 0.3) continue;
				bool bWall = true;
				for (int32_t S = static_cast<int32_t>(A); S < C; ++S) bWall &= P.Kind(Side, 0, S) == Edge::WALL;
				if (!bWall) continue;
				const double O = T + (K & 1 ? 0.05 : 0.08);
				Paint({Skin::Ribbed, {L.Accent.R * 0.5f + 0.09f, L.Accent.G * 0.5f + 0.09f, L.Accent.B * 0.5f + 0.09f}}, 0.85, 0.5);
				B.Box(A, 0.04, T, C, 3.04, O, Front | Left | Right);
				if (Lod > 0) continue;
				Solid(Skin::Metal, {0.10f, 0.10f, 0.095f}, 0.6);
				for (const double Y : {0.04, 1.5, 2.92}) B.Box(A, Y, O, C, Y + 0.12, O + 0.035, NoBack);
				for (const double S : {A, C - 0.12}) B.Box(S, 0.04, O, S + 0.12, 3.04, O + 0.035, NoBack);
				B.Bar({A + 0.1, 0.16, O + 0.015}, {C - 0.1, 1.5, O + 0.015}, 0.03, 0.09);
			}
		}

		/** the walkway along a motel's upper rooms, on brackets: posts would stand where people walk. Doors are shut for good */
		void Gallery()
		{
			for (int32_t F = 1; F < P.Floors; ++F)
			{
				const double Y = F * FLOOR_H, Out = T + 1.35;
				Paint({Skin::Concrete, {0.24f, 0.235f, 0.215f}}, 0.7, 0.5);
				B.Box(0.0, Y - 0.16, T, N, Y, Out, NoBack);
				if (Lod > 1) continue;
				Paint(L.Trim, 0.55, 0.5);
				B.Box(-0.02, Y - 0.24, Out - 0.02, N + 0.02, Y + 0.02, Out + 0.03, NoBack | Back);
				B.Box(0.0, Y + 0.98, Out - 0.06, N, Y + 1.04, Out, Front | Top | Bottom | Back);
				for (double S = 0.03; S < N; S += 2.4)
				{
					B.Box(S - 0.03, Y, Out - 0.06, S + 0.03, Y + 0.98, Out, Front | Back | Left | Right);
					if (Lod == 0) B.Bar({S, Y - 0.95, T + 0.04}, {S, Y - 0.2, Out - 0.25}, 0.07, 0.07);
				}
				if (Lod == 0) for (double S = 0.2; S < N; S += 0.2) B.Bar({S, Y, Out - 0.03}, {S, Y + 0.98, Out - 0.03}, 0.015, 0.015);
				else B.Panel(0.0, Y + 0.45, N, Y + 0.5, Out - 0.01);
			}
			if (Lod > 0) return;
			// numbered doors wherever there is a metre and more of blind wall
			for (int32_t F = 0; F < P.Floors; ++F)
			{
				int32_t Next = 1, Number = (F + 1) * 100 + 1;
				for (int32_t S = 1; S + 1 < N; ++S)
				{
					if (S < Next || P.Kind(Side, F, S) != Edge::WALL || P.Kind(Side, F, S - 1) != Edge::WALL) continue;
					const double A = S - 0.45, C = S + 0.45, Y = F * FLOOR_H + 0.02;
					Paint(L.Trim, 0.5, 0.5);
					B.Box(A - 0.08, Y, T, C + 0.08, Y + 2.14, T + 0.035, NoBack);
					Solid(Skin::Boards, L.Accent, 0.6);
					B.Panel(A, Y, C, Y + 2.06, T + 0.04);
					Solid(Skin::Metal, {0.20f, 0.17f, 0.10f}, 0.4, 0.8);
					const char Digits[4] = {static_cast<char>('0' + Number / 100), static_cast<char>('0' + Number / 10 % 10), static_cast<char>('0' + Number % 10), 0};
					B.Text(Digits, S - Brush::TextWidth(Digits, 0.13) * 0.5, Y + 1.55, T + 0.045, T + 0.045, 0.13, 0.024, false);
					B.Rod({C - 0.1, Y + 0.98, T + 0.04}, {C - 0.1, Y + 0.98, T + 0.09}, 0.03, 6, true);
					if (F == 0)  // nailed up: nobody gets in this way
					{
						Dice D(Hash(P.Seed, static_cast<uint32_t>(S), 55));
						Solid(Skin::RawWood, {0.19f, 0.135f, 0.085f}, 0.5);
						for (const double Up : {0.6, 1.1, 1.65}) B.Bar({A - 0.16, Y + Up + D.Range(-0.12, 0.12), T + 0.065}, {C + 0.16, Y + Up + D.Range(-0.12, 0.12), T + 0.065}, 0.026, 0.15);
					}
					++Number;
					Next = S + 5;
				}
			}
		}

		/** letters on a frame along the front of a flat roof */
		void RoofSign()
		{
			double Tall = 1.5;
			const double Room = N - 3.0, Y = H + L.Parapet + 0.55, O = -0.35;
			if (Brush::TextWidth(L.RoofSign, Tall) > Room) Tall *= Room / Brush::TextWidth(L.RoofSign, Tall);
			const double W = Brush::TextWidth(L.RoofSign, Tall), S = (N - W) * 0.5;
			Solid(Skin::Paint, {0.300f, 0.055f, 0.030f}, 0.5, 0.2);
			if (Lod > 1) { B.Text(L.RoofSign, S, Y, O, O, Tall, Tall * 0.18, false); return; }
			Letters(L.RoofSign, S, Y, O, Tall, {0.300f, 0.055f, 0.030f});
			Solid(Skin::Metal, {0.045f, 0.045f, 0.045f}, 0.7);
			for (const double Q : {Y + 0.1, Y + Tall - 0.15}) B.Bar({S - 0.3, Q, O - 0.06}, {S + W + 0.3, Q, O - 0.06}, 0.05, 0.05);
			for (double Q = S - 0.2; Q < S + W + 0.4; Q += 2.2)
			{
				B.Bar({Q, H, O - 0.08}, {Q, Y + Tall, O - 0.08}, 0.06, 0.06);
				if (Lod == 0) B.Bar({Q, H, O - 1.3}, {Q, Y + Tall * 0.6, O - 0.1}, 0.05, 0.05);
			}
		}

		/** the owner's name in tall letters under a tower's roof, on the two sides that see furthest */
		void TopSign()
		{
			static const char* const Names[] = {"MERIDIAN", "NORTHGATE", "HARBOR", "UNION", "KESTREL", "ATLAS", "PACIFICA", "CORONA", "VANTAGE"};
			if (Lod > 1 || (Side != P.Face && Side != (P.Face + 1) % 4) || Hash(P.Seed, 75) % 3 == 0) return;
			const char* Name = Names[P.Rank % std::size(Names)];
			double Tall = 2.1;
			const double Room = N * 0.7;
			if (Brush::TextWidth(Name, Tall) > Room) Tall *= Room / Brush::TextWidth(Name, Tall);
			const double W = Brush::TextWidth(Name, Tall);
			Solid(Skin::Paint, {0.40f, 0.39f, 0.36f}, 0.45, 0.2);
			Letters(Name, (N - W) * 0.5, H + L.Parapet - Tall - 0.15, T + 0.24, Tall, {0.40f, 0.39f, 0.36f});
			Solid(Skin::Metal, {0.05f, 0.05f, 0.05f}, 0.6);
			if (Lod == 0) for (const double Y : {0.25, 0.75}) B.Box((N - W) * 0.5 - 0.3, H + L.Parapet - Tall * (1.0 - Y) - 0.15, T, (N + W) * 0.5 + 0.3, H + L.Parapet - Tall * (1.0 - Y) - 0.09, T + 0.2, NoBack);
		}

		/** what the search teams sprayed beside the door before they stopped coming: a cross, the day, who was in there */
		void Searched()
		{
			const uint32_t Look = Hash(P.Seed, 77);
			if (Look % 5 > 2) return;
			const double M = DoorMiddle();
			double At = -1.0;
			for (const double Try : {M + 2.0, M - 2.9, M + 3.4, M - 4.3})
			{
				if (At < 0.0 && Try > 0.2 && Try < N - 1.2 && P.Kind(Side, 0, static_cast<int32_t>(Try)) == Edge::WALL && P.Kind(Side, 0, static_cast<int32_t>(Try + 0.9)) == Edge::WALL) At = Try;
			}
			if (At < 0.0) return;
			Solid(Skin::Paint, Look >> 4 & 1 ? Rgb{0.38f, 0.10f, 0.01f} : Rgb{0.33f, 0.025f, 0.02f}, 0.3);
			const double O = T + 0.007, Y = 1.25, W = 0.9, C = 0.035;
			B.Quad({At, Y, O}, {At + C * 2, Y, O}, {At + W, Y + W, O}, {At + W - C * 2, Y + W, O}, {0, 0, 1});
			B.Quad({At + W - C * 2, Y, O}, {At + W, Y, O}, {At + C * 2, Y + W, O}, {At, Y + W, O}, {0, 0, 1});
			static const char* const Days[] = {"9-14", "9-16", "9-21", "10-2"};
			static const char* const Found[] = {"0", "2", "5", "11"};
			const char* Day = Days[Look >> 6 & 3];
			B.Text(Day, At + W * 0.5 - Brush::TextWidth(Day, 0.15) * 0.5, Y + W - 0.13, O, O, 0.15, 0.028, false);
			B.Text(Found[Look >> 8 & 3], At + W * 0.5 - 0.05, Y - 0.02, O, O, 0.16, 0.03, false);
			B.Text("Z1", At - 0.12, Y + W * 0.42, O, O, 0.15, 0.028, false);
		}

		/** a tower's glass skin: upright fins the whole way up and a slim rail at every head and sill */
		void Bars()
		{
			const double Y0 = L.StoneFloors * FLOOR_H;
			if (P.Floors <= L.StoneFloors) return;
			const int32_t Every = Lod > 1 ? 4 : P.Seed >> 3 & 1 ? 1 : 2;
			const double Deep = P.Seed >> 6 & 1 ? 0.2 : 0.1;
			Solid(Skin::Metal, L.Frame, 0.25, 0.6);
			for (int32_t S = 0; S <= N; S += Every)
			{
				const double At = S == 0 ? -T + 0.05 : S == N ? N + T - 0.05 : S;
				if (Lod > 1) B.Panel(At - 0.06, Y0, At + 0.06, H, T + Deep);
				else B.Box(At - 0.035, Y0, T - 0.16, At + 0.035, H, T + Deep, Front | Left | Right);
			}
			for (int32_t F = L.StoneFloors; F < P.Floors; ++F)
			{
				for (const double Y : {F * FLOOR_H + SILL_H, F * FLOOR_H + WIN_TOP})
				{
					if (Lod > 1) continue;
					if (Lod == 1 && P.Floors > 8) B.Panel(0, Y - 0.03, N, Y + 0.03, T + 0.03);
					else B.Box(0, Y - 0.03, G - 0.03, N, Y + 0.03, T + 0.03, Front | Top | Bottom);
				}
			}
			// the odd spandrel panel has dropped off and shows the works behind
			if (Lod > 1) return;
			Dice D(Hash(P.Seed, 77, static_cast<uint32_t>(Side)));
			for (int32_t I = 0; I < P.Floors / 2; ++I)
			{
				const int32_t F = D.Int(L.StoneFloors, P.Floors - 1), S = D.Int(1, N - 3);
				Solid(Skin::Concrete, {0.055f, 0.05f, 0.042f}, 0.9);
				B.Panel(S + 0.04, F * FLOOR_H + WIN_TOP + 0.04, S + Every - 0.04, F * FLOOR_H + FLOOR_H + (F + 1 < P.Floors ? SILL_H - 0.04 : -0.04), T + 0.006);
			}
		}

		void Piers()
		{
			const double Wide = L.How == Facade::Grid ? (L.Piers == 2 ? 0.16 : 0.24) : 0.24, Deep = L.How == Facade::Grid ? 0.24 : 0.16;
			const double Y0 = L.StoneFloors * FLOOR_H, Up = H + L.Parapet;
			const double Start = Y0 > 0.0 ? Y0 : 0.0;
			for (int32_t S = 0; S <= N; S += L.Piers)
			{
				int32_t At = S;
				if (N - S < L.Piers && S != 0) At = N;
				// never across a doorway
				bool bDoor = false;
				if (Start < 0.1) for (int32_t K = At - 1; K <= At; ++K) bDoor |= IsDoor(P.Kind(Side, 0, K));
				if (bDoor) continue;
				const double A = At == 0 ? -T : At == N ? N + T - Wide * 1.6 : At - Wide, C = At == 0 ? -T + Wide * 1.6 : At == N ? N + T : At + Wide;
				Paint(L.Wall.Kind == Skin::Brick ? L.Wall : L.How == Facade::Grid ? L.Wall : L.Trim, 0.55, 0.55, false);
				// at street level a pier may only stand out a little, or bodies would sink into it
				const double O = T + (Start < 0.1 ? 0.12 : Deep);
				if (Lod == 0) B.Bevel(A, Start, G - 0.02, C, Up, O, 0.025, Front | Left | Right | Top | Back);
				else B.Box(A, Start, T, C, Up, O, Lod > 1 ? static_cast<uint32_t>(Front) : Front | Left | Right | Top);
				if (At == N) break;
			}
		}

		/** heavy level bands between ribbons of glass */
		void Ribbons()
		{
			for (int32_t F = std::max(L.StoneFloors, 1); F <= P.Floors; ++F)
			{
				const double Y0 = (F - 1) * FLOOR_H + WIN_TOP + 0.08, Y1 = F == P.Floors ? H : F * FLOOR_H + SILL_H - 0.06;
				if (F == L.StoneFloors && Y0 < 3.0 && P.Floors < 3) continue;
				Paint(L.Wall, 0.7, 0.3, true);
				if (Lod == 0) B.Bevel(-T - 0.1, Y0, T - 0.02, N + T + 0.1, Y1, T + 0.14, 0.04, Front | Top | Bottom | Left | Right);
				else B.Box(-T - 0.1, Y0, T, N + T + 0.1, Y1, T + 0.14, Lod > 1 ? static_cast<uint32_t>(Front) : Front | Top | Bottom);
			}
		}

		void Course(double Y, double Tall, double Out)
		{
			if (Lod > 1) return;
			Paint(L.Trim, 0.7, 0.45);
			const double E = T + Out;
			if (Lod == 1) { B.Box(-E, Y - Tall * 0.5, T, N + E, Y + Tall * 0.5, E, Front | Top | Bottom); return; }
			B.Moulding(-E, N + E, {{T, Y - Tall * 0.5}, {T + Out * 0.35, Y - Tall * 0.45}, {T + Out * 0.5, Y - Tall * 0.05}, {E, Y + Tall * 0.1}, {E, Y + Tall * 0.36}, {T, Y + Tall * 0.5}}, false);
		}

		/** the top edge: cornice, parapet and coping */
		void Crest()
		{
			if (L.Pitch > 0.0) return;
			if (L.Mansard > 0.0) { Mansard(); return; }
			const double Up = H + L.Parapet;
			const Finish Skirt = L.How == Facade::Curtain ? Finish{Skin::Metal, L.Frame} : L.Wall;
			Paint(Skirt, 0.6, 0.75, Skirt.Kind != Skin::Metal);
			B.Panel(-T, H, N + T, Up, T);
			Paint({Skin::Stucco, {0.19f, 0.185f, 0.17f}}, 0.9, 0.8);
			B.PanelIn(0.1, H, N - 0.1, Up, Inside);
			Paint(L.Trim, 0.75, 0.6);
			if (Lod == 0) B.Bevel(-T - 0.06, Up, Inside - 0.05, N + T + 0.06, Up + 0.1, T + 0.06, 0.02, NoBack | Back);
			else B.Box(-T - 0.06, Up, Inside - 0.05, N + T + 0.06, Up + 0.1, T + 0.06, Lod > 1 ? Front | Top : Front | Top | Bottom | Back);
			if (L.bStepped && (bFront || Side == (P.Face + 2) % 4))
			{
				for (const double Half : {N * 0.34, N * 0.17})
				{
					const double Y = Up + (Half > N * 0.2 ? 0.0 : 0.55);
					Paint(L.Wall, 0.5, 0.65, true);
					B.Box(N * 0.5 - Half, Y, Inside, N * 0.5 + Half, Y + 0.55, T, Front | Back | Left | Right);
					Paint(L.Trim, 0.75, 0.6);
					B.Box(N * 0.5 - Half - 0.05, Y + 0.55, Inside - 0.05, N * 0.5 + Half + 0.05, Y + 0.64, T + 0.06);
				}
			}
			// a stepped gable over the middle of some shops
			if (L.How == Facade::Shop && bFront && P.Seed >> 7 & 1)
			{
				const double M = N * 0.5, Half = std::min(3.2, N * 0.22);
				Paint(L.Wall, 0.5, 0.6, true);
				B.Box(M - Half, Up, Inside, M + Half, Up + 0.5, T, Front | Back | Left | Right);
				Paint(L.Trim, 0.75, 0.6);
				B.Box(M - Half - 0.06, Up + 0.5, Inside - 0.05, M + Half + 0.06, Up + 0.6, T + 0.06);
			}
			if (!L.Cornice || (L.How == Facade::Shop && bFront)) return;
			const double E = T + (P.Type == "apartment" ? 0.55 : 0.2), Y = H - 0.42;
			Paint(P.Type == "apartment" ? Finish{Skin::Metal, L.Accent} : L.Trim, 0.6, 0.5);
			if (Lod > 1) { B.Box(-E, Y + 0.28, T, N + E, Y + 0.6, E, Front | Top | Bottom); return; }
			B.Moulding(-E, N + E, {{T, Y}, {T + 0.05, Y}, {T + 0.05, Y + 0.24}, {T + 0.1, Y + 0.28}, {E - 0.12, Y + 0.32}, {E - 0.04, Y + 0.44}, {E, Y + 0.5}, {E, Y + 0.56}, {T, Y + 0.68}}, true);
			if (Lod > 0 || P.Type != "apartment") return;
			for (double S = 0.35; S < N - 0.1; S += 0.9)  // brackets
			{
				B.Moulding(S, S + 0.13, {{T + 0.05, Y - 0.32}, {T + 0.12, Y - 0.26}, {T + 0.17, Y - 0.02}, {T + 0.36, Y + 0.16}, {T + 0.38, Y + 0.3}, {T + 0.05, Y + 0.3}});
			}
		}

		/** the slated top storey: four leaning faces that meet at the corners, with dormers */
		void Mansard()
		{
			const double Y0 = H + 0.12, Y1 = H + L.Mansard, O0 = T + 0.12, O1 = -MansardIn;
			Paint(L.Trim, 0.6, 0.5);
			const double E = T + 0.4;
			if (Lod > 1) B.Box(-E, H - 0.2, T, N + E, H + 0.14, E, Front | Top | Bottom);
			else B.Moulding(-E, N + E, {{T, H - 0.36}, {T + 0.06, H - 0.34}, {T + 0.1, H - 0.1}, {E - 0.05, H + 0.02}, {E, H + 0.06}, {E, H + 0.14}, {T, H + 0.16}});
			Paint(L.Cover, 0.75, 0.45);
			B.Quad({-O0, Y0, O0}, {N + O0, Y0, O0}, {N - MansardIn, Y1, O1}, {MansardIn, Y1, O1}, {0, 0.5, 1});
			Paint({Skin::Metal, {0.10f, 0.12f, 0.11f}}, 0.6, 0.6);
			if (Lod < 2) B.Rod({MansardIn, Y1, O1}, {N - MansardIn, Y1, O1}, 0.06, 5);
			if (Lod > 1) return;
			const int32_t Count = std::max(1, static_cast<int32_t>(N / 3.4));
			for (int32_t I = 0; I < Count; ++I)
			{
				const double M = N * (I + 0.5) / Count, Half = 0.62, Lo = H + 0.42, Hi = H + 1.92, O = T - 0.08;
				if (M < 1.9 || M > N - 1.9) continue;
				Paint(L.Trim, 0.5, 0.45);
				B.Box(M - Half, Lo, O1, M + Half, Hi, O, Left | Right);
				B.Panel(M - Half, Lo, M + Half, Lo + 0.12, O);
				B.Panel(M - Half, Hi - 0.14, M + Half, Hi, O);
				for (const double Q : {M - Half, M + Half - 0.14}) B.Panel(Q, Lo + 0.12, Q + 0.14, Hi - 0.14, O);
				Solid(Skin::Spandrel, {0.014f, 0.018f, 0.020f}, 0.6, 1.0);
				B.Panel(M - Half + 0.14, Lo + 0.12, M + Half - 0.14, Hi - 0.14, O - 0.06);
				if (Lod == 0)
				{
					Solid(Skin::Paint, {0.380f, 0.370f, 0.330f}, 0.45);
					B.Box(M - 0.025, Lo + 0.12, O - 0.06, M + 0.025, Hi - 0.14, O - 0.03, Front | Left | Right);
					B.Box(M - Half + 0.14, (Lo + Hi) * 0.5 - 0.02, O - 0.06, M + Half - 0.14, (Lo + Hi) * 0.5 + 0.02, O - 0.03, Front | Top | Bottom);
				}
				// a little gable of its own
				Paint(L.Trim, 0.5, 0.5);
				B.Tri({M - Half, Hi, O}, {M + Half, Hi, O}, {M, Hi + 0.42, O}, {0, 0, 1});
				Paint(L.Cover, 0.6, 0.5);
				for (const double Q : {-1.0, 1.0}) B.Quad({M + Q * (Half + 0.1), Hi - 0.05, O + 0.1}, {M, Hi + 0.46, O + 0.1}, {M, Hi + 0.46, O1}, {M + Q * (Half + 0.1), Hi - 0.05, O1}, {Q, 1, 0});
			}
		}

		void Pipes()
		{
			for (const double S : {0.45, N - 0.45})
			{
				if (Hash(P.Seed, static_cast<uint32_t>(S * 10), static_cast<uint32_t>(Side) + 5u) % 2 || L.How == Facade::Curtain) continue;
				if (P.Kind(Side, 0, static_cast<int32_t>(S)) != Edge::WALL) continue;
				const double O = T + 0.09, End = L.Cornice ? H - 0.45 : H - 0.05;
				Solid(Skin::Metal, {0.085f, 0.085f, 0.08f}, 0.75);
				B.Rod({S, 0.35, O}, {S, End, O}, 0.05, 8);
				B.Rod({S, 0.35, O}, {S, 0.08, O + 0.14}, 0.05, 8);
				for (double Y = 1.1; Y < End; Y += 2.4) B.Box(S - 0.07, Y, T, S + 0.07, Y + 0.05, O + 0.06, NoBack);
			}
		}

		void Tags()
		{
			// sprayed on blind walls at reaching height
			int32_t Best = 0, From = 0;
			for (const Run& R : Runs(0)) if (R.Class == 0 && R.S1 - R.S0 > Best) { Best = R.S1 - R.S0; From = R.S0; }
			const uint32_t Look = Hash(P.Seed, static_cast<uint32_t>(Side), 61);
			const Run Wide{From, From + Best, 0};
			if (Best >= 6 && L.Wall.Kind == Skin::Brick) Ghost(Wide, 0.0);
			if (Best >= 3) for (uint32_t K = 0; K < 1 + Look % 3; ++K) Poster(From + 0.5 + K * 0.42 + (Look >> 5) % 100 * 0.01 * (Best - 2.4), 1.15 + 0.07 * (Look >> K & 3), T + 0.006, Hash(Look, K, 3));
			if (Best >= 4 && Look % 2) Scrawl(From + 0.6, From + std::min(Best, 6) - 0.6, 0.95, T + 0.006, Look);
		}

		/** an advertisement painted on the bricks before anyone here was born */
		void Ghost(const Run& R, double Y)
		{
			static const char* const Lines[][2] = {{"FRESH MEAT", "EST 1931"}, {"HARDWARE", "& NAILS"}, {"DRINK MORE", "COFFEE"}, {"FURNISHED", "ROOMS"}, {"FINE SHOES", "REPAIRED"}};
			const char* const* Two = Lines[(P.Seed >> 10) % std::size(Lines)];
			const double Room = R.S1 - R.S0 - 1.0;
			double Tall = 0.8;
			for (int32_t I = 0; I < 2; ++I) Tall = std::min(Tall, 0.8 * Room / Brush::TextWidth(Two[I], 0.8));
			if (Tall < 0.3 || (P.Seed >> 9 & 1)) return;
			const Rgb W = L.Wall.Tint;
			B.To(SlotWall);
			B.Use(L.Wall.Kind, {W.R * 0.6f + 0.10f, W.G * 0.6f + 0.095f, W.B * 0.6f + 0.08f}, 0.55);
			for (int32_t I = 0; I < 2; ++I) B.Text(Two[I], R.S0 + 0.5 + (Room - Brush::TextWidth(Two[I], Tall)) * 0.5, Y + 1.55 - I * Tall * 1.35, T + 0.004, T + 0.004, Tall, Tall * 0.17, false);
		}

		double DoorMiddle() const
		{
			for (const Run& R : Runs(0)) if (R.Class == 2) return (R.S0 + R.S1) * 0.5;
			return N * 0.5;
		}

		void Canopy(double M, double Half, double Deep, double Y)
		{
			// held by rods from the wall: posts would stand where the server lets people walk
			Paint(L.Trim, 0.5, 0.6);
			B.Bevel(M - Half, Y, T, M + Half, Y + 0.32, T + Deep, 0.04, NoBack);
			if (Lod > 0 || Deep < 2.0) return;
			Solid(Skin::Metal, {0.07f, 0.07f, 0.07f}, 0.5);
			for (const double S : {M - Half + 0.3, M + Half - 0.3})
			{
				B.Rod({S, Y + 0.3, T + Deep - 0.35}, {S, Y + 0.3 + Deep * 0.55, T}, 0.03, 6);
				B.Box(S - 0.1, Y + 0.3 + Deep * 0.55 - 0.1, T, S + 0.1, Y + 0.3 + Deep * 0.55 + 0.1, T + 0.03, NoBack);
			}
		}

		/** a name and a canopy over a tall building's way in */
		void Lobby()
		{
			static const char* const Names[] = {"MERIDIAN TRUST", "ALDER HOUSE", "THE CARLOW", "NORTHGATE", "HARBOR POINT", "UNION TOWER", "THE LINDEN", "KESTREL COURT"};
			const double M = std::clamp(DoorMiddle(), 3.0, N - 3.0);
			Canopy(M, 2.4, 1.9, 3.24);
			if (Lod > 1) return;
			const char* Name = Names[Hash(P.Seed, 73) % std::size(Names)];
			const double Tall = 0.36, W = Brush::TextWidth(Name, Tall);
			Solid(Skin::Metal, {0.19f, 0.15f, 0.085f}, 0.45, 0.8);
			B.Box(M - 2.3, 3.29, T + 1.9, M + 2.3, 3.33, T + 1.92);
			B.Text(Name, M - W * 0.5, 3.58, T + 1.82, T + 1.87, Tall, 0.06, Lod == 0);
		}

		void HospitalFront()
		{
			const double M = DoorMiddle();
			Canopy(M, 5.2, 3.6, 2.9);
			if (Lod > 1) return;
			Solid(Skin::Paint, L.Accent, 0.4, 0.3);
			B.Box(M - 4.3, 2.86, T + 3.6, M + 4.3, 3.38, T + 3.66);
			Solid(Skin::Paint, {0.45f, 0.44f, 0.40f}, 0.4, 0.2);
			const double We = Brush::TextWidth("EMERGENCY", 0.34);
			B.Text("EMERGENCY", M - We * 0.5, 2.95, T + 3.66, T + 3.69, 0.34, 0.07, Lod == 0);
			const double Wh = Brush::TextWidth("HOSPITAL", 1.5);
			Solid(Skin::Paint, {0.40f, 0.39f, 0.36f}, 0.45, 0.2);
			B.Text("HOSPITAL", N * 0.5 - Wh * 0.5 + 1.2, H - 0.55, T + 0.15, T + 0.32, 1.5, 0.27);
			Solid(Skin::Paint, L.Accent, 0.4, 0.3);
			const double Cs = N * 0.5 - Wh * 0.5 - 1.0, Cy = H + 0.2;
			B.Box(Cs - 0.25, Cy - 0.75, T + 0.15, Cs + 0.25, Cy + 0.75, T + 0.32);
			B.Box(Cs - 0.75, Cy - 0.25, T + 0.15, Cs + 0.75, Cy + 0.25, T + 0.32);
		}

		void PoliceFront()
		{
			const double M = DoorMiddle();
			Canopy(M, 1.9, 1.5, 3.25);
			if (Lod > 1) return;
			Solid(Skin::Paint, {0.42f, 0.40f, 0.34f}, 0.4, 0.3);
			const char* Name = L.Sign ? L.Sign : "POLICE";
			double Tall = 0.42;
			if (Brush::TextWidth(Name, Tall) > 5.0) Tall *= 5.0 / Brush::TextWidth(Name, Tall);
			const double W = Brush::TextWidth(Name, Tall);
			B.Text(Name, M - W * 0.5, 3.68, T + 1.4, T + 1.47, Tall, Tall * 0.19);
			if (Lod > 0 || P.Site == "airfield") return;
			// bars over the ground-floor windows, and a blue lamp each side of the door
			Solid(Skin::Metal, {0.03f, 0.03f, 0.032f}, 0.5);
			for (const Run& R : Runs(0))
			{
				if (R.Class != 1) continue;
				for (double S = R.S0 + 0.15; S < R.S1; S += 0.14) B.Rod({S, SILL_H - 0.05, T + 0.04}, {S, WIN_TOP + 0.05, T + 0.04}, 0.011, 4);
				for (const double Y : {SILL_H + 0.15, WIN_TOP - 0.15}) B.Box(R.S0 + 0.05, Y, T + 0.02, R.S1 - 0.05, Y + 0.04, T + 0.05, NoBack);
			}
			for (const double S : {M - 1.75, M + 1.75})
			{
				B.Rod({S, 2.5, T}, {S, 2.5, T + 0.22}, 0.025, 6);
				Solid(Skin::Spandrel, {0.02f, 0.05f, 0.16f}, 0.2, 1.0);
				B.Drum(S, T + 0.24, 2.54, 2.86, 0.1, 0.14, 10);
				Solid(Skin::Metal, {0.03f, 0.03f, 0.032f}, 0.5);
			}
		}

		// ------------------------------------------------------------------------------------------ the roof

		void Roof()
		{
			B.F = Frame{0, 0, 0, 0, 1, 1, 0};  // S along game z, O along game x
			const double W = P.W, D = P.D;
			if (L.Pitch > 0.0) { Gables(W, D); return; }
			Paint({Skin::Gravel, {0.115f, 0.11f, 0.10f}}, 0.6, 0.6);
			const double In = L.Mansard > 0.0 ? MansardIn : 0.0, Y = P.Deck();
			B.Quad({In, Y, In}, {D - In, Y, In}, {D - In, Y, W - In}, {In, Y, W - In}, {0, 1, 0});
			if (Lod > 0) return;
			Solid(Skin::Stucco, {0.27f, 0.26f, 0.23f}, 0.55);  // the ceiling of the top storey
			B.Quad({0, H - 0.08, 0}, {D, H - 0.08, 0}, {D, H - 0.08, W}, {0, H - 0.08, W}, {0, -1, 0});
		}

		/** a bow roof, never lower than the plain pitched one the map has there */
		void Barrel(double Len, double Half, double Rise)
		{
			const double Out = Half + T + 0.25, A = -T - 0.3, C = Len + T + 0.3;
			const int32_t Steps = Lod == 0 ? 16 : Lod == 1 ? 10 : 6;
			auto On = [&](int32_t I) { const double Q = -1.0 + 2.0 * I / Steps; return V3{0, H + 0.06 + (Rise + 0.45) * (1.0 - Q * Q), Q * Out}; };
			Paint(L.Wall, 0.5, 0.5, true);  // the walls go up to meet the bow
			for (const double O : {-Half - T, Half + T}) B.Quad({-T, H - 0.02, O}, {Len + T, H - 0.02, O}, {Len + T, H + 0.16, O}, {-T, H + 0.16, O}, {0, 0, O});
			for (int32_t I = 0; I < Steps; ++I)
			{
				const V3 P0 = On(I), P1 = On(I + 1);
				const double Up = P0.Z + P1.Z;
				Paint(L.Cover, 0.8 - 0.3 * std::min(1.0, std::fabs(1.0 - 2.0 * I / Steps)), 0.6);
				B.Quad({A, P0.Y, P0.Z}, {C, P0.Y, P0.Z}, {C, P1.Y, P1.Z}, {A, P1.Y, P1.Z}, {0, 1, Up * 0.05});
				Paint(L.Wall, 0.45, 0.45, true);
				for (const double S : {-T, Len + T}) B.Quad({S, H - 0.02, P0.Z}, {S, H - 0.02, P1.Z}, {S, P1.Y, P1.Z}, {S, P0.Y, P0.Z}, {S < 0 ? -1.0 : 1.0, 0, 0});
				if (Lod > 1) continue;
				Solid(Skin::Metal, {0.10f, 0.10f, 0.095f}, 0.7);
				B.Quad({A, P0.Y - 0.05, P0.Z}, {C, P0.Y - 0.05, P0.Z}, {C, P1.Y - 0.05, P1.Z}, {A, P1.Y - 0.05, P1.Z}, {0, -1, 0});
				for (const double S : {A, C}) B.Bar({S, P0.Y - 0.02, P0.Z}, {S, P1.Y - 0.02, P1.Z}, 0.05, 0.16);
			}
		}

		/** a mill's roof: a row of teeth, each with its glass to one side */
		void Sawtooth(double Len, double Half)
		{
			const int32_t Teeth = std::max(3, static_cast<int32_t>(Len / 4.2));
			const double Step = (Len + 2 * T) / Teeth, Low = H + 0.3, High = H + 2.35, Q = Half + T;
			Paint(L.Wall, 0.5, 0.6, true);
			for (const double O : {-Q, Q}) B.Quad({-T, H, O}, {Len + T, H, O}, {Len + T, Low, O}, {-T, Low, O}, {0, 0, O});
			for (const double S : {-T, Len + T}) B.Quad({S, H, -Q}, {S, H, Q}, {S, Low, Q}, {S, Low, -Q}, {S < 0 ? -1.0 : 1.0, 0, 0});
			for (int32_t I = 0; I < Teeth; ++I)
			{
				const double A = -T + Step * I, C = A + Step;
				Paint(L.Wall, 0.45, 0.6, true);
				for (const double O : {-Q, Q}) B.Tri({A, Low, O}, {C, Low, O}, {A, High, O}, {0, 0, O});
				Paint(L.Cover, 0.85, 0.55);
				B.Quad({A - 0.12, High + 0.06, -Q - 0.15}, {A - 0.12, High + 0.06, Q + 0.15}, {C, Low + 0.02, Q + 0.15}, {C, Low + 0.02, -Q - 0.15}, {0.5, 1, 0});
				Solid(Skin::Spandrel, {0.035f, 0.042f, 0.040f}, 0.85, 1.0);
				B.Quad({A, Low, -Q}, {A, Low, Q}, {A, High, Q}, {A, High, -Q}, {-1, 0, 0});
				if (Lod > 1) continue;
				Solid(Skin::Metal, L.Frame, 0.6);
				for (double O = -Q; O < Q + 0.1; O += Lod == 0 ? 1.1 : 3.3) B.Bar({A - 0.03, Low, O}, {A - 0.03, High, O}, 0.05, 0.05);
				if (Lod == 0) for (const double Y : {Low + 0.05, (Low + High) * 0.5, High - 0.04}) B.Bar({A - 0.03, Y, -Q}, {A - 0.03, Y, Q}, 0.05, 0.05);
			}
		}

		void Chimney(double Len, double Half, double Rise)
		{
			const double S = Len * (P.Seed >> 6 & 1 ? 0.24 : 0.76), O = Half * 0.3 * (P.Seed >> 7 & 1 ? 1 : -1), Low = H + Rise * 0.45, Up = H + Rise + 0.75;
			if (P.Type == "cabin")  // a stove pipe with a hat
			{
				Solid(Skin::Metal, {0.07f, 0.068f, 0.065f}, 0.7);
				B.Drum(S, O, Low, Up, 0.09, 0.09, Lod > 0 ? 5 : 10);
				if (Lod < 2) B.Drum(S, O, Up + 0.08, Up + 0.2, 0.17, 0.03, Lod > 0 ? 5 : 10);
				return;
			}
			Paint({Skin::Brick, {0.165f, 0.066f, 0.045f}}, 0.4, 0.7);
			B.Box(S - 0.38, Low, O - 0.28, S + 0.38, Up, O + 0.28, All & ~Bottom);
			if (Lod > 1) return;
			Paint({Skin::Concrete, {0.22f, 0.215f, 0.20f}}, 0.7, 0.8);
			B.Box(S - 0.45, Up, O - 0.35, S + 0.45, Up + 0.1, O + 0.35);
			Solid(Skin::Stucco, {0.20f, 0.095f, 0.060f}, 0.7);
			for (const double Q : {-0.17, 0.17}) B.Drum(S + Q, O, Up + 0.1, Up + 0.42, 0.1, 0.085, Lod > 0 ? 5 : 10);
		}

		void Gables(double W, double D)
		{
			const bool bAlongX = W >= D;
			// a frame whose S runs along the ridge
			B.F = bAlongX ? Frame{0, 0, D * 0.5, 1, 0, 0, 1} : Frame{W * 0.5, 0, D, 0, -1, 1, 0};
			const double Len = bAlongX ? W : D, Half = (bAlongX ? D : W) * 0.5, Rise = Half * L.Pitch, Over = 0.35, Eave = -(Over + T) * L.Pitch;
			if (L.Over == Cap::Barrel) { Barrel(Len, Half, Rise); return; }
			if (L.Over == Cap::Sawtooth) { Sawtooth(Len, Half); return; }
			Paint(L.Wall, 0.4, 0.5, true);
			B.Tri({-T, H, -Half - T}, {-T, H, Half + T}, {-T, H + Rise, 0}, {-1, 0, 0});
			B.Tri({Len + T, H, -Half - T}, {Len + T, H, Half + T}, {Len + T, H + Rise, 0}, {1, 0, 0});
			for (const double Q : {-1.0, 1.0})
			{
				const double Z = Q * (Half + T + Over);
				Paint(L.Cover, 0.85, 0.6);
				B.Quad({-T - Over, H + Eave + 0.1, Z}, {Len + T + Over, H + Eave + 0.1, Z}, {Len + T + Over, H + Rise + 0.1, 0}, {-T - Over, H + Rise + 0.1, 0}, {0, 1, 0});
				if (Lod > 1) continue;
				B.Quad({-T - Over, H + Eave, Z}, {Len + T + Over, H + Eave, Z}, {Len + T + Over, H + Rise, 0}, {-T - Over, H + Rise, 0}, {0, -1, 0});
				Solid(Skin::Metal, {0.10f, 0.10f, 0.095f}, 0.7);
				B.Box(-T - Over, H + Eave - 0.06, Q > 0 ? Z - 0.02 : Z - 0.13, Len + T + Over, H + Eave + 0.1, Q > 0 ? Z + 0.13 : Z + 0.02);
				for (const double S : {-T - Over, Len + T + Over}) B.Bar({S, H + Eave + 0.03, Z}, {S, H + Rise + 0.03, 0}, 0.05, 0.2);
			}
			if (P.Type == "house" || P.Type == "cabin") Chimney(Len, Half, Rise);
			if (Lod < 2) { Solid(Skin::Metal, {0.10f, 0.10f, 0.095f}, 0.7); B.Rod({-T - Over, H + Rise + 0.1, 0}, {Len + T + Over, H + Rise + 0.1, 0}, 0.09, 8); }
		}
	};
}

Mesh Shell(const Plan& P, int32_t Lod)
{
	return ShellMaker(P, Lod).Make();
}
}
