// Where the pieces go. Nothing solid may stand where the server lets a body walk: solid pieces go in cells the server
// blocks, flat against a wall, above head height, or low enough to step over. unreal/Tests/city_test.cpp checks it.
#include "Z1CityKit.h"
#include <algorithm>
#include <initializer_list>
#include <cmath>

namespace z1::city
{
namespace
{
	constexpr double Deg = 57.29577951308232;

	/** Unreal yaw of a piece whose front (+X) faces the ground direction (Dx, Dz) */
	double Facing(double Dx, double Dz) { return std::atan2(Dz, Dx) * Deg; }

	struct Placer
	{
		const Plan& P;
		std::vector<Placed>& Out;
		Frame F;
		double Yaw = 0;
		void Use(int32_t Side) { F = P.Side(Side); Yaw = Facing(F.Ox, F.Oz); }
		void Put(Part What, int32_t Variant, double S, double Y, double O, double Turn = 0, double Sx = 1, double Sy = 1, double Sz = 1)
		{
			const V3 At = F.At(S, Y, O);
			Out.push_back({What, static_cast<uint8_t>(Variant), P.X0 + At.X, P.BaseY + At.Y, P.Z0 + At.Z, Yaw + Turn, Sx, Sy, Sz, P.Id});
		}
	};

	void OnWalls(const Plan& P, const std::vector<Claim>& Claims, Placer& Pl)
	{
		const Style& L = P.Look;
		const double T = L.Stand;
		const bool bRural = P.Look.Pitch > 0.0 && P.Type != "warehouse";
		for (int32_t Side = 0; Side < 4; ++Side)
		{
			Pl.Use(Side);
			const int32_t N = P.Len(Side);
			const bool bFront = Side == P.Face;
			Dice D(Hash(P.Seed, static_cast<uint32_t>(Side), 501));
			auto Solid = [&](int32_t Floor, double A, double C)
			{
				for (int32_t S = static_cast<int32_t>(std::floor(A)); S < C; ++S) if (P.Kind(Side, Floor, S) != Edge::WALL) return false;
				if (Floor == 0) for (const Claim& Q : Claims) if (Q.Building == P.Id && Q.Side == Side && Q.A < C && Q.C > A) return false;
				return A >= 0 && C <= N;
			};

			// the iron stair down the side of a walk-up
			const bool bEscape = P.Type == "apartment" && P.Floors >= 3 && L.How == Facade::Punched && Side == (P.Face + (P.Seed & 1 ? 0 : 1)) % 4;
			const double Es = std::floor(N * 0.5) + (bFront ? 5.0 : 0.0) > N - 3.2 ? 3.6 : std::floor(N * 0.5) + (bFront ? 5.0 : 0.0);
			if (bEscape)
			{
				for (int32_t F = 1; F < P.Floors; ++F) Pl.Put(Part::FireEscape, 0, Es, F * FLOOR_H, T);
				Pl.Put(Part::EscapeLadder, 0, Es + 1.9, FLOOR_H, T + 0.9);
			}

			if (P.Type == "apartment" || P.Type == "highrise" || P.Type == "office")
			{
				for (int32_t F = 0; F < P.Floors; ++F) for (int32_t S = 1; S + 1 < N; ++S)
				{
					// an old unit hung in the odd window. On the ground floor only heads would meet it, so not there
					if (F == 0 || !IsWindow(P.Kind(Side, F, S)) || Hash(P.Seed, static_cast<uint32_t>(F * 97 + S), static_cast<uint32_t>(Side)) % (P.Type == "highrise" ? 17 : 11) != 0) continue;
					if (bEscape && std::fabs(S + 0.5 - Es) < 3.1) continue;
					Pl.Put(Part::WindowAc, 0, S + 0.5, F * FLOOR_H + SILL_H + 0.02, T);
				}
			}

			if (L.bBalconies)
			{
				// stacks of balconies between the piers
				const int32_t Gap = L.Piers * 2;
				for (int32_t S = L.Piers; S + L.Piers <= N - 1; S += Gap)
				{
					if ((Hash(P.Seed, static_cast<uint32_t>(S), static_cast<uint32_t>(Side)) & 3) == 0) continue;
					const int32_t Look = static_cast<int32_t>(P.Seed >> 5) % 3;
					for (int32_t F = std::max(1, L.StoneFloors); F < P.Floors; ++F) Pl.Put(Part::Balcony, Look, S + L.Piers * 0.5, F * FLOOR_H, T, 0, 1, (L.Piers - 0.5) / 3.0);
				}
			}

			if (bFront && P.Floors > 1 && L.How != Facade::Curtain && P.Type != "police" && P.Type != "hospital" && P.Type != "tower" && P.Type != "house" && !L.bGallery && D.Chance(0.6))
			{
				Pl.Put(Part::BladeSign, D.Int(0, 4), 1.0, P.Type == "apartment" ? 3.7 : 3.9, T);
			}

			// low on the wall, always within a hand's breadth of it
			if (L.How != Facade::Curtain) for (int32_t K = 0; K < N / 8; ++K)
			{
				const double S = D.Range(1.0, N - 1.0);
				const int32_t Look = D.Int(0, 1);
				if (Solid(0, S - 0.4, S + 0.4)) Pl.Put(Part::MeterBox, Look, S, 0, T);
			}
			for (int32_t K = 0; K < N / 6 && L.How != Facade::Curtain; ++K)
			{
				// vents, a dead lamp, an alarm: over head height or flat to the wall
				const double S = D.Range(0.8, N - 0.8);
				const int32_t Look = D.Int(0, 2), F = Look == 0 ? D.Int(0, P.Floors - 1) : 0;
				if (Solid(F, S - 0.3, S + 0.3) && !(bFront && L.How == Facade::Shop)) Pl.Put(Part::WallBit, Look, S, F * FLOOR_H + 2.45, T);
			}
			for (int32_t K = 0; K < N / 7; ++K)
			{
				const double S = D.Range(1.2, N - 1.2);
				const int32_t Look = D.Int(0, 2);
				const double Turn = D.Range(-4, 4);
				if (!Solid(0, S - 0.9, S + 0.9)) continue;
				if (bRural && Look < 2) continue;
				if (Look < 2 || bFront) Pl.Put(Part::Bags, D.Int(0, 2), S, P.GroundAt(Side, S), T - 0.02, Turn);
				else if (D.Chance(0.35)) Pl.Put(Part::Pallet, 0, S, P.GroundAt(Side, S), T - 0.02);
				else Pl.Put(Part::Leaning, D.Int(0, 3), S, P.GroundAt(Side, S), T - 0.02);
			}
			// creeper takes the blind walls and climbs past the odd window
			const int32_t Creepers = L.How == Facade::Curtain ? 0 : D.Int(0, bFront ? 2 : 4);
			for (int32_t K = 0; K < Creepers; ++K)
			{
				const double S = D.Chance(0.5) ? D.Range(0.6, 2.4) : D.Range(N - 2.4, N - 0.6), Size = D.Range(0.7, P.Floors > 1 ? 1.7 : 0.95);
				const int32_t Look = D.Int(0, 2);
				if (Solid(0, std::max(0.0, S - 0.5), std::min<double>(N, S + 0.5))) Pl.Put(Part::Ivy, Look, S, P.GroundAt(Side, S) - 0.03, T, 0, 1, Size, Size);
			}
			for (int32_t K = 0; K < N / 2; ++K)
			{
				const double S = D.Range(-0.3, N + 0.3), O = T + D.Range(0.03, 0.12), Size = D.Range(0.6, 1.25);
				const int32_t Look = D.Int(0, 2) ;
				bool bDoor = false;
				for (int32_t C = static_cast<int32_t>(S) - 1; C <= static_cast<int32_t>(S) + 1; ++C) bDoor |= C >= 0 && C < N && IsDoor(P.Kind(Side, 0, C));
				if (!bDoor) Pl.Put(Part::Weeds, Look, S, P.GroundAt(Side, S) - 0.01, O, D.Range(0, 360), Size, Size, Size);
			}
			for (int32_t K = 0; K < 1 + N / 12; ++K)
			{
				const double S = D.Range(1.5, N - 1.5);
				if (D.Chance(0.55)) { if (Solid(0, S - 1.0, S + 1.0)) Pl.Put(Part::Rubble, D.Int(0, 2), S, P.GroundAt(Side, S), T + 0.1, D.Range(-10, 10)); }
				else Pl.Put(Part::Leaves, D.Int(0, 1), S, P.GroundAt(Side, S), T);
			}
		}
	}

	void OnRoof(const Plan& P, Placer& Pl)
	{
		if (P.Look.Pitch > 0.0 || P.Site == "airfield" || (P.Site == "station" && P.Type == "police")) return;
		Pl.F = Frame{0, 0, static_cast<double>(P.D), 1, 0, 0, -1};  // S along game x, O along game z from the south edge inwards
		Pl.Yaw = 0;
		const double Y = P.Deck(), W = P.W, D2 = P.D, Rim = 0.6 + (P.Look.Mansard > 0.0 ? MansardIn : 0.0);
		Dice D(Hash(P.Seed, 601));
		struct Taken { double S, O, R; };
		std::vector<Taken> Used;
		auto Free = [&](double S, double O, double R)
		{
			if (S < R + Rim || O < R + Rim || S > W - R - Rim || O > D2 - R - Rim) return false;
			for (const Taken& U : Used) if (std::hypot(U.S - S, U.O - O) < U.R + R) return false;
			Used.push_back({S, O, R});
			return true;
		};
		if (P.Floors <= 4 && P.Look.Mansard <= 0.0 && !P.Look.bStepped && (P.Type == "store" || P.Type == "hardware" || P.Type == "apartment" || P.Type == "office") && P.Rank % 3 == 0)
		{
			// a hoarding along the street front, looking over the parapet
			const int32_t N = P.Len(P.Face);
			const double S = N * D.Range(0.35, 0.65), Behind = 1.7;
			const Frame Roofs = Pl.F, Street = P.Side(P.Face);
			for (const double Q : {-2.4, 0.0, 2.4})
			{
				const V3 At = Street.At(S + Q, 0, -Behind);
				Used.push_back({At.X, D2 - At.Z, 1.7});
			}
			Pl.Use(P.Face);
			Pl.Put(Part::Billboard, P.Rank / 3 % 6, S, Y, -Behind);
			Pl.F = Roofs;
			Pl.Yaw = 0;
		}
		if (P.Type == "tower" || P.Type == "highrise" || P.Type == "hospital")
		{
			const double Kx = W * D.Range(0.38, 0.55) / 10.0, Ky = D2 * D.Range(0.38, 0.55) / 8.0;
			Used.push_back({W * 0.5, D2 * 0.5, std::hypot(Kx * 5, Ky * 4)});
			Pl.Put(Part::PlantRoom, 0, W * 0.5, Y, D2 * 0.5, 90, Ky, Kx, D.Range(0.8, 1.25));
			if (P.Floors >= 18) Pl.Put(Part::Mast, 0, W * 0.5, Y + 4.0, D2 * 0.5, 0, 1, 1, P.Floors / 24.0);
		}
		else if (P.Floors > 1 && Free(W * 0.3, D2 * 0.5, 2.4)) Pl.Put(Part::RoofHut, 0, W * 0.3, Y, D2 * 0.5, 90.0 * D.Int(0, 3));
		if (P.Type == "apartment" && P.Floors >= 3 && Free(W * 0.7, D2 * 0.4, 1.7)) Pl.Put(Part::WaterTank, 0, W * 0.7, Y, D2 * 0.4, D.Range(0, 90));
		for (int32_t K = 0; K < static_cast<int32_t>(W * D2 / 90.0); ++K)
		{
			const double S = D.Range(1.5, W - 1.5), O = D.Range(1.5, D2 - 1.5);
			const int32_t Look = D.Int(0, 1);
			if (Free(S, O, Look ? 1.9 : 1.2)) Pl.Put(Part::RoofAc, Look, S, Y, O, 90.0 * D.Int(0, 3));
		}
		for (int32_t K = 0; K < 5; ++K)
		{
			const double S = D.Range(1.0, W - 1.0), O = D.Range(1.0, D2 - 1.0);
			if (Free(S, O, 0.35)) Pl.Put(D.Chance(0.3) ? Part::Dish : Part::RoofVent, 0, S, Y, O, D.Range(0, 360));
		}
	}
}

/** what marks a place from a long way off, up on its roofs where it is in nobody's way */
static void Landmarks(const Plan& P, Placer& Pl)
{
	Pl.F = Frame{0, 0, static_cast<double>(P.D), 1, 0, 0, -1};
	Pl.Yaw = 0;
	const double Y = P.Top(), W = P.W, D2 = P.D, Ridge = 0.1 * std::min(W, D2);  // how high a shed's roof stands in its middle
	const double Along = W >= D2 ? 90.0 : 0.0;
	if (P.Site == "airfield")
	{
		if (P.Type == "police") Pl.Put(Part::TowerCab, 0, W * 0.5, P.Deck(), D2 * 0.5);
		if (P.Type == "warehouse" && P.SiteRank % 3 == 0) Pl.Put(Part::Windsock, 0, 2.0, Y + Ridge + 0.3, D2 * 0.5, 40);
	}
	else if (P.Site == "ironworks" && P.Type == "warehouse" && P.SiteRank != 3 && P.SiteRank != 4) Pl.Put(Part::Stack, 0, W * (P.SiteRank == 1 ? 0.7 : 0.25), Y + 0.8, D2 * 0.5, 0, 1, 1, P.SiteRank == 0 ? 1.15 : 0.85);
	else if (P.Site == "quarry" && P.Type == "warehouse") Pl.Put(Part::Hopper, 0, W >= D2 ? W * 0.68 : W * 0.5, Y + Ridge, W >= D2 ? D2 * 0.5 : D2 * 0.35, Along);
	else if (P.Site == "station" && P.Type == "police")
	{
		Pl.Put(Part::Mast, 0, W * 0.72, P.Deck(), D2 * 0.35, 0, 1, 1, 1.3);
		Pl.Put(Part::Dish, 0, W * 0.3, P.Deck(), D2 * 0.35, -60, 2.6, 2.6, 2.6);
		Pl.Put(Part::Dish, 0, W * 0.5, P.Deck(), D2 * 0.7, 20, 2.0, 2.0, 2.0);
	}
}

void DressFences(const World& Map, std::vector<Placed>& Out)
{
	// a fence is as its owners built it: the nearest building tells whose it is
	std::vector<const Building*> Owners;
	for (const Building& B : Map.Buildings) if (B.Site != "city" && B.Site != "suburb" && B.Site != "cabin") Owners.push_back(&B);
	for (int32_t Node = 0; Node < MAP_N * MAP_N; ++Node)
	{
		if (Map.BOf[Node] >= 0) continue;
		// every edge is stored on both sides, so sides 0 (-z) and 3 (-x) of each cell see each fence once
		for (const int32_t Dir : {0, 3})
		{
			if (Map.EdgeKind(Node, Dir) != Edge::FENCE) continue;
			const double X = Map.WorldX(Node) + DIR_X[Dir] * 0.5, Z = Map.WorldZ(Node) + DIR_Z[Dir] * 0.5;
			const Building* Whose = nullptr;
			double Best = 1e18;
			for (const Building* B : Owners)
			{
				const double Dx = B->Cx + B->W * 0.5 - MAP_HALF - X, Dz = B->Cz + B->D * 0.5 - MAP_HALF - Z, Away = Dx * Dx + Dz * Dz;
				if (Away < Best) { Best = Away; Whose = B; }
			}
			if (!Whose) continue;
			const Part What = Whose->Site == "haven" ? Part::FenceLog : Whose->Site == "raiders" ? Part::FenceScrap : Part::FenceConcrete;
			const uint32_t H = Hash(static_cast<uint32_t>(Node), static_cast<uint32_t>(Dir), 87);
			// a slab's post comes every third metre
			const int32_t Along = Dir == 0 ? Node % MAP_N : Node / MAP_N;
			const int32_t Variant = What == Part::FenceConcrete ? (Along % 3 == 0 ? 0 : H % 9 == 0 ? 2 : 1) : static_cast<int32_t>(H % static_cast<uint32_t>(Info(What).Variants));
			// its face looks away from the owners
			const double In = Dir == 0 ? Whose->Cz + Whose->D * 0.5 - MAP_HALF - Z : Whose->Cx + Whose->W * 0.5 - MAP_HALF - X;
			const double Way = In > 0 ? -1.0 : 1.0;
			Out.push_back({What, static_cast<uint8_t>(Variant), X, Map.HeightAt(X, Z), Z, Dir == 0 ? Facing(0, Way) : Facing(Way, 0)});
		}
	}
}

void DressBuilding(const Plan& P, const std::vector<Claim>& Claims, std::vector<Placed>& Out)
{
	Placer Pl{P, Out, Frame{}, 0};
	Landmarks(P, Pl);
	OnWalls(P, Claims, Pl);
	OnRoof(P, Pl);
}

void DoorLeaves(const Plan& P, const World& Map, std::vector<Placed>& Out)
{
	const Building& B = Map.Buildings[P.Id];
	Placer Pl{P, Out, Frame{}, 0};
	const Part What = P.Type == "warehouse" || P.Type == "barn" || P.Type == "barracks" ? Part::DoorSteel : P.Type == "apartment" || P.Type == "house" || P.Type == "cabin" ? Part::DoorPanel : Part::DoorShop;
	for (int32_t Side = 0; Side < 4; ++Side)
	{
		Pl.Use(Side);
		const int32_t N = P.Len(Side);
		for (int32_t F = 0; F < P.Floors; ++F) for (int32_t S = 0; S < N; ++S)
		{
			if (!IsDoor(P.Kind(Side, F, S))) continue;
			int32_t X, Z;
			P.Cell(Side, S, X, Z);
			const uint8_t Now = Map.EdgeKind(Map.BNode(B, F, X, Z), Side);
			if (Now != Edge::DOOR && Now != Edge::DOOR_OPEN) continue;
			// the second leaf of a pair hangs on the other jamb
			const bool bRight = S > 0 && IsDoor(P.Kind(Side, F, S - 1));
			const double Swing = Now == Edge::DOOR_OPEN ? 98.0 + Hash(P.Seed, static_cast<uint32_t>(S)) % 25 : 0.0;
			const Part Kind = What == Part::DoorShop && Side != P.Face ? Part::DoorSteel : What;
			const int32_t Look = static_cast<int32_t>(P.Seed >> 6) % Info(Kind).Variants;
			// opens inwards: the pavement side stays clear
			Pl.Put(Kind, Look, bRight ? S + 0.93 : S + 0.07, F * FLOOR_H + 0.005, P.Look.How == Facade::Curtain ? -0.03 : P.Look.Glass, bRight ? 180.0 + Swing : -Swing);
		}
	}
}

Area FirstBlock() { return {{CityX0, CityZ0 + CityBlock + CityStreet}, {CityX0 + CityBlock + 2 * CityStreet, CityZ0 + 2 * CityBlock + 3 * CityStreet}}; }
Area WholeCity() { return {{CityX0 - 8, CityZ0 - 8}, {CityX0 + CityBlocks * (CityBlock + CityStreet) + CityStreet + 8, CityZ0 + CityBlocks * (CityBlock + CityStreet) + CityStreet + 8}}; }

void DressStreets(const World& Map, const Area& Within, const uint8_t* Surface, const std::vector<Plan>& Plans, const std::vector<Prop>& Props, std::vector<Placed>& Out)
{
	const size_t Before = Out.size();
	auto At = [&](int32_t X, int32_t Z) -> int32_t { return X < 0 || Z < 0 || X >= MAP_N || Z >= MAP_N ? 0 : Surface[Z * MAP_N + X]; };
	auto Road = [&](int32_t X, int32_t Z) { const int32_t S = At(X, Z); return S == 1 || S == 2; };
	auto Put = [&](Part What, int32_t Variant, double X, double Z, double Up, double Yaw, double Sx = 1, double Sy = 1, double Sz = 1)
	{
		Out.push_back({What, static_cast<uint8_t>(Variant), X, Map.HeightAt(X, Z) + Up, Z, Yaw, Sx, Sy, Sz, -1});
	};
	constexpr double RoadLift = 0.058;  // World/Rules/Z1Roads.cpp lays asphalt 6 cm and paint 7 cm over the ground
	constexpr int32_t Size = CityBlocks * CityBlock + (CityBlocks + 1) * CityStreet;
	constexpr int32_t Step = CityBlock + CityStreet;

	// --- the map's own furniture
	for (const Prop& P : Props)
	{
		const uint32_t H = Hash(static_cast<uint32_t>(static_cast<int32_t>(P.X * 10)), static_cast<uint32_t>(static_cast<int32_t>(P.Z * 10)), 7);
		double Yaw = 90.0 - P.Rot * Deg;
		const double Cx = P.X + MAP_HALF, Cz = P.Z + MAP_HALF;
		if (P.What != Part::Lamp)
		{
			Out.push_back({P.What, static_cast<uint8_t>(H % static_cast<uint32_t>(Info(P.What).Variants)), P.X, P.Y, P.Z, Yaw});
			continue;
		}
		// a lamp leans over whichever side the street is on
		for (int32_t Dir = 0; Dir < 4; ++Dir)
		{
			if (!Road(static_cast<int32_t>(std::floor(Cx + DIR_X[Dir] * 1.6)), static_cast<int32_t>(std::floor(Cz + DIR_Z[Dir] * 1.6)))) continue;
			Yaw = Facing(DIR_X[Dir], DIR_Z[Dir]);
			break;
		}
		// the one nearest a crossing carries the lights
		const double Nx = std::round((Cx - CityX0 - CityStreet * 0.5) / Step) * Step + CityX0 + CityStreet * 0.5;
		const double Nz = std::round((Cz - CityZ0 - CityStreet * 0.5) / Step) * Step + CityZ0 + CityStreet * 0.5;
		const bool bCrossing = Cx > CityX0 - 2 && Cz > CityZ0 - 2 && Cx < CityX0 + Size + 2 && Cz < CityZ0 + Size + 2 && std::hypot(Cx - Nx, Cz - Nz) < 13.5;
		Out.push_back({bCrossing ? Part::Signal : Part::Lamp, static_cast<uint8_t>(bCrossing ? H % 4 : 0), P.X, P.Y, P.Z, Yaw});
		// company in the lamp's own blocked metre
		if (Cx < CityX0 || Cz < CityZ0 || Cx > CityX0 + Size || Cz > CityZ0 + Size) continue;
		const double Bx = P.X - std::cos(Yaw / Deg) * 0.24, Bz = P.Z - std::sin(Yaw / Deg) * 0.24;  // its middle, behind the post
		const double Half = std::fabs(std::cos(Yaw / Deg)) > 0.7 ? 0.15 : 0.32, Deep = std::fabs(std::cos(Yaw / Deg)) > 0.7 ? 0.32 : 0.15;
		if (std::floor(Bx - Half + 0.16) != std::floor(P.X) || std::floor(Bx + Half - 0.16) != std::floor(P.X)
			|| std::floor(Bz - Deep + 0.16) != std::floor(P.Z) || std::floor(Bz + Deep - 0.16) != std::floor(P.Z)) continue;
		if (H % 5 == 0) Out.push_back({Part::Cabinet, 0, P.X, P.Y, P.Z, Yaw});
		else if (H % 5 < 3) Out.push_back({Part::NewsBox, static_cast<uint8_t>(H / 5 % 3), P.X, P.Y, P.Z, Yaw});
		else if (H % 5 == 3) Out.push_back({Part::Sandbags, 0, P.X, P.Y, P.Z, Yaw});
	}

	// --- kerbs: every edge between a city street and what is not street
	for (int32_t Axis = 0; Axis < 2; ++Axis)
	{
		for (int32_t Line = 0; Line <= Size; ++Line)
		{
			for (const int32_t Way : {-1, 1})  // which side of the line the street is on
			{
				auto Kerbed = [&](int32_t Along)
				{
					const int32_t A = CityX0 + (Axis == 0 ? Along : Line + (Way > 0 ? 0 : -1)), B = CityZ0 + (Axis == 0 ? Line + (Way > 0 ? 0 : -1) : Along);
					const int32_t C = CityX0 + (Axis == 0 ? Along : Line + (Way > 0 ? -1 : 0)), D = CityZ0 + (Axis == 0 ? Line + (Way > 0 ? -1 : 0) : Along);
					return At(A, B) == 1 && !Road(C, D);
				};
				for (int32_t S = 0; S < Size;)
				{
					if (!Kerbed(S)) { ++S; continue; }
					int32_t E = S;
					while (E < Size && Kerbed(E)) ++E;
					const int32_t Pieces = std::max(1, static_cast<int32_t>(std::lround((E - S) / 4.0)));
					for (int32_t K = 0; K < Pieces; ++K)
					{
						const double Mid = S + (E - S) * (K + 0.5) / Pieces, Long = static_cast<double>(E - S) / Pieces;
						const double X = CityX0 + (Axis == 0 ? Mid : Line) - MAP_HALF, Z = CityZ0 + (Axis == 0 ? Line : Mid) - MAP_HALF;
						const double Yaw = Axis == 0 ? Facing(0, Way) : Facing(Way, 0);
						const uint32_t H = Hash(static_cast<uint32_t>(X + 5000), static_cast<uint32_t>(Z + 5000), 21);
						Put(Part::Kerb, static_cast<int32_t>(H % 9 == 0 ? 3 : H % 3), X, Z, 0, Yaw, 1, Long / 4.0);
						if (H % 11 == 0) Put(Part::Drain, 0, X, Z, 0.004 + RoadLift, Yaw);
						if (H % 3 == 0) Put(Part::Leaves, static_cast<int32_t>(H >> 6 & 1), X, Z, RoadLift, Yaw);
						if (H % 4 == 0)
						{
							const double Size1 = 0.5 + (H >> 9 & 7) * 0.09;
							Put(Part::Weeds, static_cast<int32_t>((H >> 12) % 2), X + (Axis == 0 ? 0.7 : Way * -0.3), Z + (Axis == 0 ? Way * -0.3 : 0.7), 0, H % 360, Size1, Size1, Size1);
						}
					}
					S = E;
				}
			}
		}
	}

	// --- in the road and on the pavements: only what a foot can step on
	Dice D(4711);
	for (int32_t I = 0; I <= CityBlocks; ++I) for (int32_t J = 0; J < CityBlocks; ++J) for (int32_t Axis = 0; Axis < 2; ++Axis)
	{
		const double Mid = CityStreet * 0.5 + I * Step + D.Range(-2.5, 2.5), Along = CityStreet + J * Step + D.Range(6, CityBlock - 6.0);
		Put(Part::Manhole, 0, CityX0 + (Axis ? Mid : Along) - MAP_HALF, CityZ0 + (Axis ? Along : Mid) - MAP_HALF, 0.004 + RoadLift, D.Range(0, 360));
	}
	for (int32_t K = 0; K < 2600; ++K)
	{
		const double X = CityX0 + D.Range(1, Size - 1.0), Z = CityZ0 + D.Range(1, Size - 1.0);
		const int32_t Cx = static_cast<int32_t>(X), Cz = static_cast<int32_t>(Z), Look = D.Int(0, 2), Odd = D.Int(0, 14);
		const double Yaw = D.Range(0, 360);
		if (At(Cx, Cz) == 0 || Map.BOf[Cz * MAP_N + Cx] >= 0) continue;
		bool bClear = true;
		for (const int32_t Q : {-2, 2}) bClear &= Map.BOf[Cz * MAP_N + Cx + Q] < 0 && Map.BOf[(Cz + Q) * MAP_N + Cx] < 0;
		if (!bClear) continue;
		// things gather at the edges of the street and in the courts, and lie thin on the open road
		const bool bRoad = Road(Cx, Cz), bEdge = bRoad && (!Road(Cx + 2, Cz) || !Road(Cx - 2, Cz) || !Road(Cx, Cz + 2) || !Road(Cx, Cz - 2));
		if (bRoad && !bEdge && Odd > 6) continue;
		const double Up = bRoad ? RoadLift : 0;
		if (Odd < 8) Put(Part::Papers, Look, X - MAP_HALF, Z - MAP_HALF, Up, Yaw);
		else if (Odd < 11) Put(Part::Weeds, Look, X - MAP_HALF, Z - MAP_HALF, Up, Yaw, 0.8, 0.8, 0.7);
		else if (Odd < 13) Put(Part::Junk, (Look + Odd * 3 + K) % 9, X - MAP_HALF, Z - MAP_HALF, Up + 0.005, Yaw, 0.92, 0.92, 0.9);
		else Put(Part::Rubble, Look, X - MAP_HALF, Z - MAP_HALF, Up, Yaw, 0.8, 0.8, 0.8);
	}

	// tufts pushing up between the slabs, thickest where nobody walked
	for (int32_t K = 0; K < 5200; ++K)
	{
		const bool bAlongX = D.Chance(0.5);
		const double Joint = 1.5 * D.Int(0, static_cast<int32_t>(Size / 1.5)), Along = D.Range(0, Size), Big = 0.28 + 0.5 * D.Next() * D.Next(), Yaw = D.Range(0, 360);
		const int32_t Look = D.Int(0, 1);
		// the paving's joints are counted from the middle of the map
		const double X = std::floor((CityX0 - MAP_HALF) / 1.5) * 1.5 + (bAlongX ? Along : Joint), Z = std::floor((CityZ0 - MAP_HALF) / 1.5) * 1.5 + (bAlongX ? Joint : Along);
		const int32_t Cx = static_cast<int32_t>(X + MAP_HALF), Cz = static_cast<int32_t>(Z + MAP_HALF);
		if (At(Cx, Cz) == 4 && Map.BOf[Cz * MAP_N + Cx] < 0) Put(Part::Weeds, Look, X, Z, 0, Yaw, Big, Big, Big);
	}

	// --- cables, washing and banners between fronts that face each other across a street
	for (const Plan& A : Plans) for (const int32_t Side : {1, 2})
	{
		if (A.Floors < 2) continue;
		const Frame F = A.Side(Side);
		const int32_t N = A.Len(Side);
		for (const Plan& B : Plans)
		{
			if (B.Floors < 2) continue;
			// the far building's near face is 18 m on
			const double Gap = Side == 1 ? B.X0 - (A.X0 + A.W) : B.Z0 - (A.Z0 + A.D);
			if (std::fabs(Gap - 18.0) > 0.5) continue;
			const double Lo = Side == 1 ? std::max(A.Z0, B.Z0) : std::max(A.X0, B.X0), Hi = Side == 1 ? std::min(A.Z0 + A.D, B.Z0 + B.D) : std::min(A.X0 + A.W, B.X0 + B.W);
			if (Hi - Lo < 5.0) continue;
			Dice Q(Hash(A.Seed, B.Seed, 33));
			const double Tie = Lo + (Hi - Lo) * Q.Range(0.25, 0.75), Up = FLOOR_H * std::min({A.Floors, B.Floors, 3}) - 0.35;
			const double S = Side == 1 ? A.Z0 + N - Tie : Tie - A.X0;
			const V3 P0 = F.At(S, 0, A.Look.Stand);
			const int32_t Pick = Q.Int(0, 5);
			const Part What = Pick < 2 ? Part::Banner : Part::Cable;
			const int32_t Look = What == Part::Banner ? Q.Int(0, 2) : A.Type == "apartment" && B.Type == "apartment" ? 1 : 0;
			// a banner hangs from the second storey so that it clears heads and vans
			Out.push_back({What, static_cast<uint8_t>(Look), A.X0 + P0.X, A.BaseY + std::max(Up, 5.9), A.Z0 + P0.Z, Facing(F.Ox, F.Oz), 1, 1, 1, A.Id});
		}
	}

	Out.erase(std::remove_if(Out.begin() + static_cast<std::ptrdiff_t>(Before), Out.end(), [&](const Placed& P) { return !Within.Holds(P.X + MAP_HALF, P.Z + MAP_HALF); }), Out.end());
}
}
