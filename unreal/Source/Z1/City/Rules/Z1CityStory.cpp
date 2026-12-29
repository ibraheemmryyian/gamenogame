// Who was here and what became of them: camps, looted shops, barricades, crashes, the covered dead. Each building and
// each car gets at most one or two tales, chosen from what it is and where it stands, so that streets differ and make
// sense. Nothing here may stop a body: see Z1CityStoryKit.cpp. unreal/Tests/city_test.cpp checks it. Plain C++.
#include "Z1CityKit.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace z1::city
{
namespace
{
	constexpr double StoryDeg = 57.29577951308232;

	class Teller
	{
	public:
		Teller(const World& InMap, const uint8_t* InSurface, std::vector<Placed>& InOut, std::vector<Claim>& InClaims) : Map(InMap), Surface(InSurface), Out(InOut), Claims(InClaims) {}

		bool Road(double X, double Z) const
		{
			const int32_t S = Surface[Map.GroundCell(X, Z)];
			return S == 1 || S == 2;
		}
		/** flat, open ground all over a disc: nothing blocked, built on or under water */
		bool Open(double X, double Z, double R) const
		{
			const double Here = Map.HeightAt(X, Z);
			for (const double Dx : {-1.0, -0.5, 0.0, 0.5, 1.0}) for (const double Dz : {-1.0, -0.5, 0.0, 0.5, 1.0})
			{
				const double Px = X + Dx * R, Pz = Z + Dz * R;
				if (std::fabs(Px) > MAP_HALF - 4 || std::fabs(Pz) > MAP_HALF - 4) return false;
				const int32_t Cell = Map.GroundCell(Px, Pz);
				if (Map.BOf[Cell] >= 0 || (Map.Flags[Cell] & (Nf::BLOCKED | Nf::WATER)) || std::fabs(Map.HeightAt(Px, Pz) - Here) > 0.05 + 0.04 * R) return false;
			}
			return true;
		}
		void Lay(Part What, int32_t Variant, double X, double Z, double Yaw, double Size = 1, int32_t House = -1)
		{
			// flat things in the same place lie a hair's breadth apart
			const double Lift = (Road(X, Z) ? 0.058 : 0.012) + 0.0015 * (Out.size() % 7);
			Out.push_back({What, static_cast<uint8_t>(Variant % Info(What).Variants), X, Map.HeightAt(X, Z) + Lift, Z, Yaw, Size, Size, Size, House});
		}

		// ---- walls
		void Use(const Plan& InP) { P = &InP; }
		/** middle of a free stretch of wall Wide long with open ground Deep in front of it, or a negative number */
		double Stretch(Dice& D, int32_t Side, double Wide, double Deep, bool bSolid)
		{
			const int32_t N = P->Len(Side);
			if (N < Wide + 0.6) return -1;
			for (int32_t Try = 0; Try < 10; ++Try)
			{
				const double S = D.Range(Wide * 0.5 + 0.3, N - Wide * 0.5 - 0.3);
				if (Fits(Side, S, Wide, Deep, bSolid)) return S;
			}
			return -1;
		}
		bool Fits(int32_t Side, double S, double Wide, double Deep, bool bSolid) const
		{
			const double A = S - Wide * 0.5, C = S + Wide * 0.5;
			const int32_t N = P->Len(Side);
			if (A < 0.05 || C > N - 0.05) return false;
			for (int32_t K = static_cast<int32_t>(A); K < C && K < N; ++K)
			{
				const uint8_t Kind = P->Kind(Side, 0, K);
				if (IsDoor(Kind) || (bSolid && Kind != Edge::WALL)) return false;
			}
			for (const Claim& Q : Claims) if (Q.Building == P->Id && Q.Side == Side && Q.A < C + 0.1 && Q.C > A - 0.1) return false;
			const Frame F = P->Side(Side);
			double Lo = 1e9, Hi = -1e9;
			for (double Q = A; Q <= C + 0.01; Q += (C - A) / 4) for (double O = 0.6; O <= std::max(0.7, Deep + 0.2); O += 0.7)
			{
				const V3 At = F.At(Q, 0, O);
				const double X = P->X0 + At.X, Z = P->Z0 + At.Z, Y = Map.HeightAt(X, Z);
				Lo = std::min(Lo, Y);
				Hi = std::max(Hi, Y);
				const int32_t Cell = Map.GroundCell(X, Z);
				if (Map.BOf[Cell] >= 0 || (Map.Flags[Cell] & (Nf::BLOCKED | Nf::WATER))) return false;
			}
			return Hi - Lo < 0.16;
		}
		void Take(int32_t Side, double S, double Wide) { Claims.push_back({P->Id, Side, S - Wide * 0.5, S + Wide * 0.5}); }
		/** a piece on or against a wall. O counts from the wall's outside face */
		void Hang(Part What, int32_t Variant, int32_t Side, double S, double O = 0, double Turn = 0)
		{
			const Frame F = P->Side(Side);
			const V3 At = F.At(S, 0, P->Look.Stand + O), Ahead = F.At(S, 0, P->Look.Stand + O + 0.45);
			const double Y = Map.HeightAt(P->X0 + Ahead.X, P->Z0 + Ahead.Z);
			Out.push_back({What, static_cast<uint8_t>(Variant % Info(What).Variants), P->X0 + At.X, Y + 0.006 + 0.0015 * (Out.size() % 5), P->Z0 + At.Z, std::atan2(F.Oz, F.Ox) * StoryDeg + Turn, 1, 1, 1, P->Id});
		}
		bool Place(Dice& D, Part What, int32_t Variant, int32_t Side, double Wide, double Deep, bool bSolid = true)
		{
			const double S = Stretch(D, Side, Wide, Deep, bSolid);
			if (S < 0) return false;
			Take(Side, S, Wide);
			Hang(What, Variant, Side, S);
			return true;
		}

		/** beds under a sheet, a fire, and what they ate */
		bool Camp(Dice& D, int32_t Side)
		{
			const double S = Stretch(D, Side, 4.6, 3.4, false);
			if (S < 0) return false;
			Take(Side, S, 4.6);
			const int32_t Look = D.Int(0, 2);
			Hang(Part::Canopy, Look, Side, S - 0.7);
			Hang(Part::Bedding, Look, Side, S - 0.9);
			if (D.Chance(0.6)) Hang(Part::Bedding, Look + 1, Side, S - 0.7, 1.0, D.Range(-6, 6));
			Hang(Part::Hearth, D.Int(0, 1), Side, S + 1.4, 1.5, D.Range(0, 360));
			Hang(Part::Luggage, 2 + D.Int(0, 1), Side, S + 1.6, 0.35, D.Range(-30, 30));
			return true;
		}
		/** goods from the door out over the pavement */
		void Looted(Dice& D, int32_t Kind)
		{
			const int32_t N = P->Len(P->Face);
			for (int32_t S = 0; S < N; ++S)
			{
				if (!IsDoor(P->Kind(P->Face, 0, S))) continue;
				const Frame F = P->Side(P->Face);
				const V3 At = F.At(S + 1.0, 0, 2.6);
				if (!Open(P->X0 + At.X, P->Z0 + At.Z, 1.3)) return;
				Hang(Part::Goods, Kind, P->Face, S + 1.0, 0.9);
				if (D.Chance(0.6)) Hang(Part::Goods, Kind == 0 ? 2 : Kind, P->Face, S + 1.0 + D.Range(-1.5, 1.5), 1.6, D.Range(-40, 40));
				if (D.Chance(0.3)) Hang(Part::Stain, 2, P->Face, S + 0.6, 0.8, D.Range(-25, 25));
				return;
			}
		}
		/** cupboards and sofas dragged up beside the way in, ready to be pushed across it */
		void Barricade(Dice& D)
		{
			const int32_t N = P->Len(P->Face);
			for (int32_t S = 0; S < N; ++S)
			{
				if (!IsDoor(P->Kind(P->Face, 0, S))) continue;
				const int32_t End = S + (S + 1 < N && IsDoor(P->Kind(P->Face, 0, S + 1)) ? 2 : 1);
				int32_t Look = D.Int(0, 2);
				for (const double At : {S - 1.45, End + 1.45})
				{
					if (!Fits(P->Face, At, 2.4, 1.0, false)) continue;
					Take(P->Face, At, 2.4);
					Hang(Part::Heap, Look++, P->Face, At);
				}
				return;
			}
		}

		const World& Map;
		const uint8_t* Surface;
		std::vector<Placed>& Out;
		std::vector<Claim>& Claims;
		const Plan* P = nullptr;
	};

	void AtBuilding(Teller& T, const Plan& P)
	{
		T.Use(P);
		Dice D(Hash(P.Seed, 7001));
		const int32_t Face = P.Face, Behind = (Face + 2) % 4, Beside = (Face + (P.Seed & 1 ? 1 : 3)) % 4;
		const bool bCity = P.Site == "city", bShop = P.Type == "store" || P.Type == "hardware" || P.Type == "gas", bFlats = P.Type == "apartment" || P.Type == "highrise";
		const bool bEmpty = P.Site == "haven" || P.Site == "raiders" || P.Site == "military";  // lived in still: their yards are kept clear
		if (P.Type == "hospital")
		{
			for (int32_t K = 0; K < 5; ++K) T.Place(D, Part::Covered, K % 2, K < 3 ? Face : Beside, 2.7, 2.2, false);
			for (int32_t K = 0; K < 4; ++K) T.Place(D, Part::Posters, K, K < 2 ? Face : Beside, 1.6, 0.8);
			T.Place(D, Part::Memorial, 1, Face, 2.3, 0.8, false);
			T.Place(D, Part::Tape, 0, Face, 7.0, 1.6, false);
			T.Camp(D, Beside);
		}
		else if (P.Type == "police")
		{
			T.Barricade(D);
			T.Place(D, Part::Posters, 2, Face, 1.6, 0.8);
			if (T.Place(D, Part::Casings, 0, Face, 1.6, 1.4, false)) T.Place(D, Part::Covered, 1, Beside, 2.7, 2.2, false);
			T.Place(D, Part::Graffiti, 13, Beside, GraffitiWidth(13), 0.7);
		}
		else if (bShop)
		{
			if (P.Rank % 2 == 0) T.Looted(D, P.Type == "hardware" ? 1 : P.Rank % 6 == 4 ? 3 : 0);
			else if (P.Rank % 4 == 1) T.Barricade(D);
			T.Place(D, Part::Vending, P.Rank, D.Chance(0.5) ? Face : Beside, 1.1, 0.8);
		}
		else if (bFlats && !bEmpty)
		{
			if (P.Rank % 3 == 0) T.Barricade(D);
			if (P.Rank % 3 != 2 && !T.Place(D, Part::Posters, P.Rank, Face, 1.6, 0.8)) T.Place(D, Part::Posters, P.Rank, Beside, 1.6, 0.8);
			if (P.Rank % 5 == 2) T.Place(D, Part::Memorial, P.Rank, Face, 2.3, 0.8, false);
		}
		else if ((P.Type == "house" || P.Type == "barn" || P.Type == "cabin") && !bEmpty)
		{
			if (P.Rank % 3 == 0) T.Barricade(D);
			else if (P.Rank % 4 == 1) T.Place(D, Part::Memorial, 1, Behind, 2.3, 0.8, false);
			else if (P.Rank % 4 == 2) T.Place(D, Part::Covered, P.Rank % 2, Beside, 2.7, 2.2, false);
		}
		if (bEmpty) return;

		// somebody slept behind here, out of sight of the street
		if ((bCity ? P.Seed % 3 == 0 : P.Type == "warehouse" || P.Seed % 5 == 0) && !T.Camp(D, Behind)) T.Camp(D, Beside);
		// and somebody had something to say
		if (P.Type != "cabin" && P.Look.How != Facade::Curtain && (P.Seed >> 4) % 5 < (bCity ? 3u : 1u))
		{
			const int32_t Said = (P.Id * 7 + 3) % 16;
			if (!T.Place(D, Part::Graffiti, Said, Beside, GraffitiWidth(Said), 0.7)) T.Place(D, Part::Graffiti, Said, Behind, GraffitiWidth(Said), 0.7);
		}
		// the ordinary things that were there before
		if (bCity || P.Site == "millbrook" || P.Site == "motel")
		{
			for (const int32_t Side : {Behind, Beside})
			{
				if (!D.Chance(0.75)) continue;
				const int32_t Many = D.Int(2, 4);
				const double S = T.Stretch(D, Side, Many * 0.66, 0.8, false);
				if (S < 0) continue;
				T.Take(Side, S, Many * 0.66);
				for (int32_t K = 0; K < Many; ++K) T.Hang(Part::Bin, D.Int(0, 5) == 0 ? 1 : P.Id + K / 2 * 2, Side, S + (K - (Many - 1) * 0.5) * 0.64, D.Range(0, 0.02), D.Range(-5, 5));
			}
			if (P.Seed % 7 == 1) T.Place(D, Part::Phone, 0, D.Chance(0.5) ? Face : Beside, 0.9, 0.7);
		}
	}

	void AtCar(Teller& T, const Car& C)
	{
		Dice D(Hash(static_cast<uint32_t>(C.Id), 7101));
		const double Yaw = 90.0 - C.Rot * StoryDeg, Fx = std::cos(Yaw / StoryDeg), Fz = std::sin(Yaw / StoryDeg);
		auto Off = [&](double Along, double Across, double R, double& X, double& Z) { X = C.X + Fx * Along - Fz * Across; Z = C.Z + Fz * Along + Fx * Across; return T.Open(X, Z, R); };
		double X, Z;
		const int32_t Tale = D.Int(0, 9);
		const double Side = D.Chance(0.5) ? 1.0 : -1.0;
		if (Tale < 4)
		{
			// braked hard and hit something: tracks behind, glass and oil in front
			bool bFlat = true;
			for (const double Q : {3.2, 5.0, 7.0, 9.0}) { bFlat &= Off(-Q, 0, 0.9, X, Z); bFlat &= T.Road(X, Z); }
			if (bFlat && Off(-1.9, 0, 0, X, Z), bFlat) T.Lay(Part::Skid, C.Id, X, Z, Yaw + 180.0);
			if (Off(3.1, 0.3 * Side, 0.5, X, Z)) T.Lay(Part::GlassSpill, C.Id, X, Z, D.Range(0, 360), D.Range(0.9, 1.4));
			if (Off(2.9, -0.4 * Side, 0.4, X, Z)) T.Lay(Part::Stain, 0, X, Z, D.Range(0, 360));
			if (Tale == 0 && Off(0.4, 2.0 * Side, 0.6, X, Z)) T.Lay(Part::Stain, 1, X, Z, Yaw + (Side > 0 ? 90 : -90) + D.Range(-20, 20));
		}
		else if (Tale < 7)
		{
			// left with all they could carry, and then with less
			for (int32_t K = 0; K < D.Int(1, 3); ++K) if (Off(-2.9 - 1.5 * K, D.Range(-1.2, 1.2), 0.8, X, Z)) T.Lay(Part::Luggage, D.Int(0, 3), X, Z, D.Range(0, 360));
			if (D.Chance(0.4) && Off(0.2, 1.9 * Side, 0.7, X, Z)) T.Lay(Part::Goods, 3, X, Z, Yaw + 90.0 * Side, 0.7);
		}
		else if (Tale == 7)
		{
			if (Off(0.0, 2.2 * Side, 1.0, X, Z)) { T.Lay(Part::Stain, 2, X, Z, D.Range(0, 360)); T.Lay(Part::Casings, 0, X, Z, D.Range(0, 360)); }
			if (Off(1.0, 1.5 * Side, 0.3, X, Z)) T.Lay(Part::GlassSpill, 1, X, Z, D.Range(0, 360));
		}
		else if (Tale == 8)
		{
			// lived beside for a while
			if (Off(0.0, 1.25 * Side, 0.4, X, Z)) T.Lay(Part::Bedding, C.Id, X, Z, Yaw + 90.0 * Side);
			if (Off(2.2, 2.6 * Side, 0.7, X, Z)) T.Lay(Part::Hearth, 0, X, Z, D.Range(0, 360));
		}
	}
}

void TellStories(const World& Map, const Area& Within, const uint8_t* Surface, const std::vector<Plan>& Plans, const std::vector<Car>& Cars, const std::vector<Prop>& Props, std::vector<Placed>& Out, std::vector<Claim>& Claims)
{
	Teller T(Map, Surface, Out, Claims);
	const Area Anywhere{{0, 0}, {MAP_N, MAP_N}};
	const Area& Where = Within.Lo[0] == WholeCity().Lo[0] ? Anywhere : Within;  // the whole city stands for the whole map
	for (const Plan& P : Plans) if (Where.Holds(P.X0 + MAP_HALF, P.Z0 + MAP_HALF)) AtBuilding(T, P);
	for (const Car& C : Cars) if (Where.Holds(C.X + MAP_HALF, C.Z + MAP_HALF)) AtCar(T, C);

	// where soldiers held a line
	int32_t Line = 0;
	for (const Prop& Q : Props)
	{
		if (Q.What != Part::Barrier || !Where.Holds(Q.X + MAP_HALF, Q.Z + MAP_HALF)) continue;
		Dice D(Hash(static_cast<uint32_t>(++Line), 7201));
		const double Yaw = 90.0 - Q.Rot * StoryDeg, Side = D.Chance(0.8) ? 1.0 : -1.0;
		const double Fx = std::cos(Yaw / StoryDeg) * Side, Fz = std::sin(Yaw / StoryDeg) * Side;
		const int32_t Tale = D.Int(0, 5);
		const double Far = Tale == 1 ? 4.0 : 1.7, X = Q.X + Fx * Far, Z = Q.Z + Fz * Far;
		if (!T.Open(X, Z, Tale == 1 ? 1.6 : 0.7)) continue;
		if (Tale == 0 || Tale == 3) T.Lay(Part::Casings, 0, X, Z, D.Range(0, 360));
		else if (Tale == 1) T.Lay(Part::Stain, 3, X, Z, D.Range(0, 360), 0.7);
		else if (Tale == 2) T.Lay(Part::Stain, 1, X, Z, D.Range(0, 360));
		else if (Tale == 4) T.Lay(Part::Luggage, D.Int(0, 3), X, Z, D.Range(0, 360));
	}

	// and in the open street, where people ran
	Dice D(7301);
	constexpr int32_t Size = CityBlocks * CityBlock + (CityBlocks + 1) * CityStreet;
	for (int32_t K = 0; K < 230; ++K)
	{
		const double X = CityX0 + D.Range(4, Size - 4.0) - MAP_HALF, Z = CityZ0 + D.Range(4, Size - 4.0) - MAP_HALF, Yaw = D.Range(0, 360);
		const int32_t Pick = D.Int(0, 11), Look = D.Int(0, 3);
		const bool bLong = Pick < 2 || Pick == 2;
		if (!Where.Holds(X + MAP_HALF, Z + MAP_HALF) || Surface[Map.GroundCell(X, Z)] == 0 || !T.Open(X, Z, bLong ? 3.0 : 1.2)) continue;
		if (Pick < 2) T.Lay(Part::Tape, Look, X, Z, Yaw);
		else if (Pick == 2) T.Lay(Part::Stain, 3, X, Z, Yaw);
		else if (Pick < 6) T.Lay(Part::Luggage, Look, X, Z, Yaw);
		else if (Pick < 9) T.Lay(Part::Stain, 1 + Look % 2, X, Z, Yaw);
		else if (Pick == 9) T.Lay(Part::Casings, 0, X, Z, Yaw);
		else T.Lay(Part::Goods, 2 + Look % 2, X, Z, Yaw, 0.8);
	}
}
}
