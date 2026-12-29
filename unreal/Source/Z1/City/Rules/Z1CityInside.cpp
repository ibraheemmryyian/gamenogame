#include "Z1CityInside.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <iterator>

namespace z1::city
{
namespace
{
	constexpr double RoomFace = 0.108;    // the room side of a wall, from its grid line: just clear of the wall itself
	constexpr double Ceiling = 2.985; // under the slab
	constexpr double Deg = 57.29577951308232;

	struct Decor
	{
		Finish Wall, Low;       // Low: up to LowTop, when that is above 0
		double LowTop = 0;
		Finish Ground, Above;
		Rgb Trim{0.27f, 0.255f, 0.215f};
		double Dirt = 0.35;
		bool bSkirting = true;
	};

	const Rgb Papers[] = {{0.25f, 0.22f, 0.16f}, {0.165f, 0.185f, 0.155f}, {0.23f, 0.175f, 0.15f}, {0.165f, 0.18f, 0.20f}, {0.29f, 0.265f, 0.215f}, {0.18f, 0.125f, 0.105f}};
	const Rgb Paints[] = {{0.29f, 0.28f, 0.24f}, {0.21f, 0.24f, 0.21f}, {0.28f, 0.25f, 0.18f}, {0.22f, 0.23f, 0.25f}};
	const Rgb Greens[] = {{0.095f, 0.14f, 0.115f}, {0.10f, 0.13f, 0.155f}, {0.16f, 0.125f, 0.080f}};
	const Rgb Planks[] = {{0.17f, 0.10f, 0.050f}, {0.10f, 0.055f, 0.030f}, {0.22f, 0.145f, 0.080f}};
	const Rgb Linos[] = {{0.17f, 0.155f, 0.12f}, {0.095f, 0.12f, 0.105f}, {0.15f, 0.075f, 0.055f}, {0.12f, 0.125f, 0.13f}};
	const Rgb Carpets[] = {{0.060f, 0.068f, 0.080f}, {0.085f, 0.070f, 0.055f}, {0.050f, 0.070f, 0.055f}, {0.095f, 0.040f, 0.038f}};
	template <size_t N> const Rgb& Pick(const Rgb (&List)[N], uint32_t H) { return List[H % N]; }

	/** the same all along a corridor or a hall; homes differ room by room */
	Decor DecorOf(const Building& B, RoomKind Kind, uint32_t RoomSeed)
	{
		const uint32_t H = Hash(B.Seed, 811), R = Hash(B.Seed, RoomSeed, 813);
		const bool bHome = B.Type == "apartment" || B.Type == "highrise" || B.Type == "house" || B.Type == "cabin";
		const bool bShed = B.Type == "warehouse" || B.Type == "barn" || B.Type == "barracks";
		Decor D;
		D.Wall = {Skin::Stucco, Pick(Paints, H)};
		D.Ground = {Skin::Paving, {0.17f, 0.165f, 0.15f}};
		D.Above = {Skin::Stucco, {0.31f, 0.30f, 0.265f}};
		switch (Kind)
		{
		case RoomKind::Corridor:
		case RoomKind::Stairs:
			D.Wall = {Skin::Stucco, bHome ? Pick(Papers, H >> 4) : Pick(Paints, H >> 4)};
			D.Low = {Skin::Paint, Pick(Greens, H >> 8)};
			D.LowTop = 1.25;
			D.Ground = {Skin::Checker, Pick(Linos, H >> 12)};
			D.Dirt = 0.5;
			break;
		case RoomKind::Lobby:
			D.Wall = {Skin::Stone, H >> 5 & 1 ? Rgb{0.30f, 0.27f, 0.215f} : Rgb{0.20f, 0.195f, 0.185f}};
			D.Ground = {Skin::Checker, {0.23f, 0.215f, 0.18f}};
			break;
		case RoomKind::Ward:
		case RoomKind::Icu:
		case RoomKind::Pharmacy:
			D.Wall = {Skin::Stucco, {0.33f, 0.33f, 0.295f}};
			D.Low = Kind == RoomKind::Icu ? Finish{Skin::Tile, {0.34f, 0.36f, 0.34f}} : Finish{Skin::Paint, {0.13f, 0.19f, 0.165f}};
			D.LowTop = Kind == RoomKind::Icu ? 1.8 : 1.2;
			D.Ground = {Skin::Checker, {0.21f, 0.22f, 0.20f}};
			D.Above = {Skin::CeilTile, {0.33f, 0.325f, 0.295f}};
			break;
		case RoomKind::Office:
		case RoomKind::Meeting:
			D.Wall = {Skin::Stucco, Pick(Paints, R)};
			D.Ground = {Skin::Cloth, Pick(Carpets, H >> 14)};
			D.Above = {Skin::CeilTile, {0.33f, 0.325f, 0.295f}};
			break;
		case RoomKind::Bedroom:
		case RoomKind::Living:
			D.Wall = {Skin::Wallpaper, Pick(Papers, R)};
			D.Ground = {Skin::Floorboards, Pick(Planks, R >> 6)};
			if (B.Type == "cabin") { D.Wall = {Skin::Boards, {0.21f, 0.135f, 0.075f}}; D.Above = {Skin::Boards, {0.17f, 0.11f, 0.060f}}; }
			break;
		case RoomKind::Kitchen:
		case RoomKind::Bath:
			D.Wall = {Skin::Stucco, Pick(Paints, R)};
			D.Low = {Skin::Tile, R >> 8 & 1 ? Rgb{0.38f, 0.375f, 0.34f} : Rgb{0.22f, 0.29f, 0.265f}};
			D.LowTop = Kind == RoomKind::Bath ? 2.0 : 1.5;
			D.Ground = {Skin::Checker, Pick(Linos, R >> 10)};
			D.bSkirting = false;
			break;
		case RoomKind::Retail:
			D.Wall = {Skin::Paint, Pick(Paints, H >> 3)};
			D.Ground = B.Type == "hardware" ? Finish{Skin::Floorboards, Pick(Planks, H >> 6)} : Finish{Skin::Checker, Pick(Linos, H >> 6)};
			D.Above = H >> 9 & 1 ? Finish{Skin::Boards, {0.27f, 0.255f, 0.21f}} : Finish{Skin::CeilTile, {0.33f, 0.325f, 0.295f}};
			break;
		default:  // storage and armouries stay bare
			D.Wall = bShed ? Finish{Skin::Boards, {0.16f, 0.12f, 0.080f}} : H >> 7 & 1 ? Finish{Skin::Brick, {0.17f, 0.080f, 0.052f}} : Finish{Skin::Concrete, {0.215f, 0.21f, 0.19f}};
			D.Above = bShed ? Finish{Skin::Boards, {0.13f, 0.095f, 0.060f}} : Finish{Skin::Concrete, {0.20f, 0.195f, 0.18f}};
			D.bSkirting = false;
			D.Dirt = 0.55;
			break;
		}
		return D;
	}

	/** a wall's frame seen from the room: S to the right, O into the room, from the building's min corner */
	Frame Facing(int32_t Dir, int32_t X, int32_t Z)
	{
		const double Ox = -DIR_X[Dir], Oz = -DIR_Z[Dir];
		Frame F;
		F.Ox = Ox; F.Oz = Oz; F.Sx = Oz; F.Sz = -Ox;
		// the grid line on that side of the cell, at the corner where S is least
		F.X = X + (Dir == 1 ? 1.0 : 0.0) + (F.Sx < 0 ? 1.0 : 0.0);
		F.Z = Z + (Dir == 2 ? 1.0 : 0.0) + (F.Sz < 0 ? 1.0 : 0.0);
		return F;
	}

	class StoreyMaker
	{
	public:
		StoreyMaker(const World& InMap, const Building& InB, const Layout& InL, int32_t InFl) : Map(InMap), B(InB), L(InL), Fl(InFl), Y0(InFl * FLOOR_H) {}

		Mesh Make()
		{
			for (int32_t Dir = 0; Dir < 4; ++Dir) Walls(Dir);
			for (size_t I = 0; I < L.Rooms.size(); ++I)
			{
				const Room& R = L.Rooms[I];
				if (R.F != Fl || R.Kind == RoomKind::Stairs) continue;
				Flat(R.X, R.Z, R.W, R.D, DecorOf(B, R.Kind, static_cast<uint32_t>(I)), true, true);
			}
			const Decor Plain = DecorOf(B, RoomKind::Stairs, 0);
			for (int32_t Z = 0; Z < B.D; ++Z) for (int32_t X = 0; X < B.W; ++X)
			{
				const int32_t Room = L.At(Fl, X, Z);
				if (Room >= 0 && L.Rooms[Room].Kind != RoomKind::Stairs) continue;
				const bool bHole = Flag(Fl, X, Z) & Nf::HOLE;
				Flat(X, Z, 1, 1, Plain, !bHole, Fl + 1 >= B.Floors || !(Flag(Fl + 1, X, Z) & Nf::HOLE));
				if (bHole) HoleEdge(X, Z);
				if (Map.Ramp[Map.BNode(B, Fl, X, Z)]) Steps(X, Z);
			}
			return std::move(Br.M);
		}

	private:
		const World& Map;
		const Building& B;
		const Layout& L;
		int32_t Fl;
		double Y0;
		Brush Br;

		uint8_t Flag(int32_t F, int32_t X, int32_t Z) const { return Map.Flags[Map.BNode(B, F, X, Z)]; }
		uint8_t Kind(int32_t X, int32_t Z, int32_t Dir) const { return Map.EdgeKind(Map.BNode(B, Fl, X, Z), Dir); }
		static int32_t ClassOf(uint8_t K)
		{
			switch (K)
			{
			case Edge::WALL: return 1;
			case Edge::WINDOW: case Edge::WINDOW_BROKEN: return 2;
			case Edge::DOOR: case Edge::DOOR_OPEN: case Edge::DOORWAY: return 3;
			case Edge::RAIL: return 4;
			default: return 0;
			}
		}
		void Use(const Finish& F, double Lo, double Hi) { Br.Use(F.Kind, F.Tint, Lo, Hi, F.Kind == Skin::Tile ? 0.55 : F.Kind == Skin::Checker ? 0.25 : 0.05); }

		void Flat(int32_t X, int32_t Z, int32_t W, int32_t D, const Decor& Q, bool bFloor, bool bCeiling)
		{
			Br.F = Frame{0, 0, 0, 1, 0, 0, 1};
			const double X1 = X + W, Z1 = Z + D, Fy = Y0 + 0.008, Cy = Y0 + Ceiling;
			if (bFloor) { Use(Q.Ground, Q.Dirt, Q.Dirt); Br.Quad({static_cast<double>(X), Fy, static_cast<double>(Z)}, {X1, Fy, static_cast<double>(Z)}, {X1, Fy, Z1}, {static_cast<double>(X), Fy, Z1}, {0, 1, 0}); }
			if (bCeiling) { Use(Q.Above, 0.3, 0.3); Br.Quad({static_cast<double>(X), Cy, static_cast<double>(Z)}, {X1, Cy, static_cast<double>(Z)}, {X1, Cy, Z1}, {static_cast<double>(X), Cy, Z1}, {0, -1, 0}); }
		}

		void HoleEdge(int32_t X, int32_t Z)
		{
			for (int32_t Dir = 0; Dir < 4; ++Dir)
			{
				const int32_t Nx = X + DIR_X[Dir], Nz = Z + DIR_Z[Dir];
				if (Nx < 0 || Nz < 0 || Nx >= B.W || Nz >= B.D || Flag(Fl, Nx, Nz) & Nf::HOLE) continue;
				Br.F = Facing(Dir, X, Z);
				Br.Use(Skin::Concrete, {0.21f, 0.205f, 0.19f}, 0.5);
				Br.Panel(0, Y0 - 0.215, 1, Y0 + 0.008, 0.004);
			}
		}

		void Walls(int32_t Dir)
		{
			// lines of cells along the wall's own direction, so runs of the same thing are one piece
			const bool bAlongX = Dir == 0 || Dir == 2;
			const int32_t Rows = bAlongX ? B.D : B.W, N = bAlongX ? B.W : B.D;
			for (int32_t Row = 0; Row < Rows; ++Row)
			{
				auto CellAt = [&](int32_t I, int32_t& X, int32_t& Z) { X = bAlongX ? I : Row; Z = bAlongX ? Row : I; };
				for (int32_t I = 0; I < N;)
				{
					int32_t X, Z;
					CellAt(I, X, Z);
					const int32_t C = ClassOf(Kind(X, Z, Dir)), R = L.At(Fl, X, Z);
					int32_t E = I + 1;
					for (; E < N && C != 3 && C != 4; ++E)
					{
						int32_t X2, Z2;
						CellAt(E, X2, Z2);
						if (ClassOf(Kind(X2, Z2, Dir)) != C || L.At(Fl, X2, Z2) != R) break;
					}
					if (C)
					{
						int32_t Xa = X, Za = Z;
						const Frame Probe = Facing(Dir, X, Z);
						if (Probe.Sx < 0 || Probe.Sz < 0) CellAt(E - 1, Xa, Za);
						Br.F = Facing(Dir, Xa, Za);
						Stretch(C, R, E - I, X, Z, Dir);
					}
					I = E;
				}
			}
		}

		void Skirt(const Decor& Q, double A, double C)
		{
			if (!Q.bSkirting) return;
			Br.Use(Skin::Paint, Q.Trim, 0.6, 0.4, 0.15);
			Br.Box(A, Y0, RoomFace, C, Y0 + 0.13, RoomFace + 0.018, Front | Top);
		}
		void Paper(const Decor& Q, double A, double C, double Lo, double Hi)
		{
			// Lo and Hi from the floor; the lower part of the wall may be tiled or painted
			const double Cut = std::clamp(Q.LowTop, Lo, Hi);
			if (Cut > Lo) { Use(Q.Low, Q.Dirt + (Lo < 0.1 ? 0.2 : 0.0), Q.Dirt); Br.Panel(A, Y0 + Lo, C, Y0 + Cut, RoomFace); }
			if (Hi > Cut) { Use(Q.Wall, Q.Dirt, Q.Dirt * 0.8 + (Hi > 2.9 ? 0.15 : 0.0)); Br.Panel(A, Y0 + Cut, C, Y0 + Hi, RoomFace); }
			if (Cut > Lo && Hi > Cut && Q.Low.Kind == Skin::Paint) { Br.Use(Skin::Paint, Q.Trim, 0.4, 0.4, 0.1); Br.Box(A, Y0 + Cut - 0.02, RoomFace, C, Y0 + Cut + 0.02, RoomFace + 0.012, Front | Top | Bottom); }
		}

		void Stretch(int32_t C, int32_t RoomId, int32_t Count, int32_t X, int32_t Z, int32_t Dir)
		{
			const RoomKind K = RoomId >= 0 ? L.Rooms[RoomId].Kind : RoomKind::Corridor;
			const Decor Q = DecorOf(B, K, static_cast<uint32_t>(std::max(0, RoomId)));
			const double N = Count;
			if (C == 1) { Paper(Q, 0, N, 0, Ceiling); Skirt(Q, 0, N); return; }
			if (C == 2)
			{
				Paper(Q, 0, N, 0, SILL_H);
				Paper(Q, 0, N, WIN_TOP, Ceiling);
				Skirt(Q, 0, N);
				Br.Use(Skin::Paint, Q.Trim, 0.5, 0.4, 0.15);
				Br.Box(0, Y0 + SILL_H - 0.035, RoomFace - 0.01, N, Y0 + SILL_H, RoomFace + 0.07, Front | Top | Bottom | Left | Right);
				Br.Box(0, Y0 + WIN_TOP, RoomFace, N, Y0 + WIN_TOP + 0.07, RoomFace + 0.02, Front | Top | Bottom);
				return;
			}
			if (C == 3)
			{
				Paper(Q, 0, 1, DOOR_H, Ceiling);
				Br.Use(Skin::Paint, Q.Trim, 0.55, 0.4, 0.15);
				// two doors side by side share no post
				const int32_t Sx = static_cast<int32_t>(Br.F.Sx), Sz = static_cast<int32_t>(Br.F.Sz);
				auto Door = [&](int32_t Dx, int32_t Dz) { return X + Dx >= 0 && Z + Dz >= 0 && X + Dx < B.W && Z + Dz < B.D && ClassOf(Kind(X + Dx, Z + Dz, Dir)) == 3; };
				if (!Door(-Sx, -Sz))
				{
					Br.Box(-0.06, Y0, RoomFace, 0.035, Y0 + DOOR_H + 0.06, RoomFace + 0.024, Front | Left | Right);
					Br.Box(0.0, Y0, -0.002, 0.035, Y0 + DOOR_H, RoomFace, Right);
				}
				if (!Door(Sx, Sz))
				{
					Br.Box(0.965, Y0, RoomFace, 1.06, Y0 + DOOR_H + 0.06, RoomFace + 0.024, Front | Left | Right);
					Br.Box(0.965, Y0, -0.002, 1.0, Y0 + DOOR_H, RoomFace, Left);
				}
				Br.Box(-0.06, Y0 + DOOR_H - 0.03, RoomFace, 1.06, Y0 + DOOR_H + 0.06, RoomFace + 0.026, Front | Top | Bottom);
				Br.Box(0, Y0 + DOOR_H - 0.03, -0.002, 1, Y0 + DOOR_H, RoomFace, Bottom);
				Br.Use(Skin::RawWood, {0.10f, 0.065f, 0.040f}, 0.6);
				Br.Box(0, Y0, 0, 1, Y0 + 0.016, RoomFace + 0.01, Top | Front);
				return;
			}
			if (Dir == 0 || Dir == 3) Rail(X, Z, Dir);
		}

		void Rail(int32_t X, int32_t Z, int32_t Dir)
		{
			// follows the stair when there is one on either side of it
			double A = 0, E = 0;
			for (const int32_t Off : {0, 1})
			{
				const int32_t Cx = X + DIR_X[Dir] * Off, Cz = Z + DIR_Z[Dir] * Off;
				if (Cx < 0 || Cz < 0 || Cx >= B.W || Cz >= B.D) continue;
				const int32_t Node = Map.BNode(B, Fl, Cx, Cz);
				if (!Map.Ramp[Node]) continue;
				const int32_t Up = Map.Ramp[Node] - 1;
				const double Low = Map.RampStep[Node] * FLOOR_H / STAIR_LEN, High = Low + FLOOR_H / STAIR_LEN, Way = DIR_X[Up] * Br.F.Sx + DIR_Z[Up] * Br.F.Sz;
				if (std::fabs(Way) < 0.5) continue;
				A = Way > 0 ? Low : High; E = Way > 0 ? High : Low;
				break;
			}
			Br.Use(Skin::Metal, {0.050f, 0.052f, 0.050f}, 0.4, 0.4, 0.2);
			for (int32_t I = 0; I < 7; ++I)
			{
				const double T = (I + 0.5) / 7;
				Br.Box(T - 0.008, Y0 + A + (E - A) * T, -0.008, T + 0.008, Y0 + A + (E - A) * T + 0.96, 0.008, Front | Back | Left | Right);
			}
			Br.Bar({0, Y0 + A + 0.08, 0}, {1, Y0 + E + 0.08, 0}, 0.025, 0.02);
			Br.Use(Skin::RawWood, {0.095f, 0.045f, 0.025f}, 0.35, 0.35, 0.35);
			Br.Bar({-0.01, Y0 + A + 0.99, 0}, {1.01, Y0 + E + 0.99, 0}, 0.06, 0.045);
		}

		/** four treads to a metre, along the server's slope, closed down to the floor */
		void Steps(int32_t X, int32_t Z)
		{
			const int32_t Node = Map.BNode(B, Fl, X, Z), Up = Map.Ramp[Node] - 1;
			const double Rise = FLOOR_H / STAIR_LEN, Base = Map.RampStep[Node] * Rise;
			// seen from the foot of the stair: O runs down it, S to the right
			Br.F = Facing(Up, X, Z);
			auto Same = [&](double Way)
			{
				const int32_t Cx = X + static_cast<int32_t>(Br.F.Sx * Way), Cz = Z + static_cast<int32_t>(Br.F.Sz * Way);
				if (Cx < 0 || Cz < 0 || Cx >= B.W || Cz >= B.D) return true;
				return Map.Ramp[Map.BNode(B, Fl, Cx, Cz)] == Up + 1;
			};
			const bool bLeft = !Same(-1.0), bRight = !Same(1.0);
			for (int32_t I = 0; I < 4; ++I)
			{
				const double O1 = 1.0 - I * 0.25, O0 = O1 - 0.25, Y = Base + Rise * (I + 0.75) / 4;
				Br.Use(Skin::Concrete, {0.18f, 0.175f, 0.16f}, 0.55, 0.45);
				Br.Panel(0, Y0 + std::max(0.0, Y - Rise * 0.25), 1, Y0 + Y - 0.025, O1);
				Br.Use(Skin::Stone, {0.24f, 0.23f, 0.205f}, 0.45, 0.45, 0.25);
				Br.Box(0, Y0 + Y - 0.03, O0, 1, Y0 + Y, O1 + 0.018, Front | Top | Bottom);
				Br.Use(Skin::Paint, {0.15f, 0.145f, 0.13f}, 0.55, 0.4);
				if (bLeft) Br.Box(0.0, Y0, O0, 0.01, Y0 + Y, O1, Left);
				if (bRight) Br.Box(0.99, Y0, O0, 1.0, Y0 + Y, O1, Right);
			}
		}
	};

	Part PartOf(Furn What) { return static_cast<Part>(static_cast<int32_t>(Part::BedHospital) + static_cast<int32_t>(What)); }
	static_assert(static_cast<int32_t>(Part::PlantPot) - static_cast<int32_t>(Part::BedHospital) == static_cast<int32_t>(Furn::PlantPot));
}

Mesh Inside(const World& Map, const Building& B, const Layout& L, int32_t Floor)
{
	if (L.Rooms.empty()) return {};
	return StoreyMaker(Map, B, L, Floor).Make();
}

void FurnishStorey(const World& Map, const Building& B, const Layout& L, int32_t Floor, std::vector<Placed>& Out)
{
	if (L.Rooms.empty()) return;
	const double X0 = B.Cx - MAP_HALF, Z0 = B.Cz - MAP_HALF, Y0 = B.BaseY + Floor * FLOOR_H + 0.008;
	auto KindAt = [&](int32_t X, int32_t Z, int32_t Dir) { return Map.EdgeKind(Map.BNode(B, Floor, X, Z), Dir); };
	auto Shut = [&](int32_t X, int32_t Z, int32_t Dir) { const uint8_t K = KindAt(X, Z, Dir); return K != Edge::OPEN && K != Edge::DOOR_OPEN; };
	std::vector<uint8_t> Taken(static_cast<size_t>(B.W) * B.D, 0);
	for (const Furnishing& F : L.Furniture) if (F.F == Floor) Taken[F.Z * B.W + F.X] = F.bBlocks ? 2 : 1;
	/** Dir: where the front points. O metres out from the wall behind, S to the right */
	auto Put = [&](Part What, int32_t Variant, int32_t X, int32_t Z, int32_t Dir, double S, double Up, double O, double Turn = 0, double Sx = 1, double Sy = 1, double Sz = 1)
	{
		const double Ox = DIR_X[Dir], Oz = DIR_Z[Dir], Cx = X + 0.5 - Ox * (0.5 - 0.108 - O) + Oz * S, Cz = Z + 0.5 - Oz * (0.5 - 0.108 - O) - Ox * S;
		Out.push_back({What, static_cast<uint8_t>(Variant % Info(What).Variants), X0 + Cx, Y0 + Up, Z0 + Cz, std::atan2(Oz, Ox) * Deg + Turn, Sx, Sy, Sz, B.Id});
	};

	int32_t InRoom = 0, LastRoom = -1;
	for (const Furnishing& F : L.Furniture)
	{
		if (F.F != Floor) continue;
		InRoom = F.Room == LastRoom ? InRoom + 1 : 0;
		LastRoom = F.Room;
		const RoomKind Kind = L.Rooms[F.Room].Kind;
		const uint32_t H = Hash(B.Seed, static_cast<uint32_t>(F.X * 97 + F.Z), static_cast<uint32_t>(Floor));
		const int32_t R = static_cast<int32_t>(H >> 8 & 0xFFFF);
		Part What = PartOf(F.What);
		int32_t Look = R;
		double Turn = 0;
		switch (F.What)
		{
		case Furn::ShelfMetal:
			Look = Kind == RoomKind::Retail && B.Type != "hardware" ? (R % 8 == 0 ? 5 : R % 3 == 0 ? 0 : 1)
				: Kind == RoomKind::Pharmacy ? (R & 1 ? 1 : 5) : Kind == RoomKind::Armory ? (R % 3 ? 5 : 4) : 2 + R % 4;
			break;
		case Furn::CabinetMetal:
			if (Kind == RoomKind::Bath) { static const Part Suite[] = {Part::Tub, Part::Toilet, Part::Basin}; What = Suite[InRoom % 3]; }
			else Look = Kind == RoomKind::Ward || Kind == RoomKind::Icu ? R % 5 / 3 : 1 + R % 2;
			break;
		case Furn::CabinetWood:
			if (Kind == RoomKind::Kitchen) What = R % 3 == 0 ? Part::Fridge : Part::KitchenUnit;
			break;
		case Furn::DeskOffice: Look = Kind == RoomKind::Lobby ? 2 : Kind == RoomKind::Armory ? 3 : R % 3 / 2; break;
		case Furn::Chair: Look = R % 4 == 0 ? 2 : Kind == RoomKind::Office || Kind == RoomKind::Meeting ? 1 : 0; Turn = R % 41 - 20.0; break;
		case Furn::Wheelchair: case Furn::Cart: case Furn::MedicalBox: Turn = R % 31 - 15.0; break;
		default: break;
		}
		// long pieces keep out of the walls and of what stands beside them
		const double Half = What == Part::BedFrame ? 0.79 : What == Part::BedHospital ? 0.82 : What == Part::Sofa ? 0.77 : What == Part::Tub ? 0.73
			: What == Part::DeskOffice || What == Part::Register ? 0.63 : What == Part::KitchenUnit || What == Part::TableWood || What == Part::TableRound || What == Part::CabinetWood ? 0.58 : 0.53;
		double Shift = 0, Wide = 1;
		{
			auto Reach = [&](int32_t Way)
			{
				// S to the right of the front is (Oz, -Ox)
				const int32_t Dx = DIR_Z[F.Rot] * Way, Dz = -DIR_X[F.Rot] * Way;
				const int32_t Side = Dx > 0 ? 1 : Dx < 0 ? 3 : Dz > 0 ? 2 : 0;
				if (Shut(F.X, F.Z, Side)) return 0.385;
				return Taken[(F.Z + Dz) * B.W + F.X + Dx] == 2 ? 0.5 : 0.92;
			};
			const double RoomR = Reach(1), RoomL = Reach(-1);
			Wide = std::min(1.0, (RoomR + RoomL) / (2 * Half));
			const double Fit = Half * Wide;
			Shift = std::clamp(0.0, -RoomL + Fit, RoomR - Fit);
		}
		Put(What, Look, F.X, F.Z, F.Rot, Shift, 0, What == Part::TableRound ? 0.18 : F.What == Furn::Wheelchair || F.What == Furn::Chair ? 0.06 : 0.0, Turn, 1, Wide, 1);
	}

	for (size_t I = 0; I < L.Rooms.size(); ++I)
	{
		const Room& R = L.Rooms[I];
		if (R.F != Floor || R.Kind == RoomKind::Stairs) continue;
		Dice D(Hash(B.Seed, static_cast<uint32_t>(I), 907));
		const bool bHome = R.Kind == RoomKind::Bedroom || R.Kind == RoomKind::Living, bWork = R.Kind == RoomKind::Office || R.Kind == RoomKind::Meeting || R.Kind == RoomKind::Lobby;
		// lights down the middle
		const bool bLongX = R.W >= R.D;
		const int32_t Long = bLongX ? R.W : R.D, Lamps = std::max(1, Long / 5);
		const bool bBulb = bHome || R.Kind == RoomKind::Kitchen || R.Kind == RoomKind::Bath || (R.Kind == RoomKind::Storage && B.Type != "hospital");
		for (int32_t K = 0; K < Lamps; ++K)
		{
			const double A = Long * (K + 0.5) / Lamps, Lx = X0 + R.X + (bLongX ? A : R.W * 0.5), Lz = Z0 + R.Z + (bLongX ? R.D * 0.5 : A);
			const int32_t Look = bBulb ? 0 : D.Chance(0.12) ? 2 : 1;
			// a strip turned to run along the room: the piece runs across the way it faces
			Out.push_back({Part::CeilingLamp, static_cast<uint8_t>(Look), Lx, Y0 + Ceiling - 0.012, Lz, bLongX ? 90.0 : 0.0, 1, 1, 1, B.Id});
		}
		if (bHome && R.W >= 4 && R.D >= 4 && D.Chance(0.6)) Out.push_back({Part::Rug, static_cast<uint8_t>(D.Int(0, 2)), X0 + R.X + R.W * 0.5, Y0, Z0 + R.Z + R.D * 0.5, (bLongX ? 90.0 : 0.0) + D.Range(-6, 6), 1, 1, 1, B.Id});
		// what the last people left on the floor
		const int32_t Litter = R.W * R.D / (R.bBare ? 9 : 14);
		for (int32_t K = 0; K < Litter; ++K)
		{
			const double Size = std::min(0.62, 0.2 * std::min(R.W, R.D)), Edge1 = std::min(1.9 * Size + 0.1, 0.5 * std::min(R.W, R.D)), Lx = D.Range(Edge1, R.W - Edge1), Lz = D.Range(Edge1, R.D - Edge1), Yaw = D.Range(0, 360);
			const int32_t Sort = D.Int(0, 9);
			if (R.W < 3 || R.D < 3) { if (Sort < 5) Out.push_back({Part::Papers, static_cast<uint8_t>(Sort % 3), X0 + R.X + Lx, Y0 - 0.012, Z0 + R.Z + Lz, Yaw, Size, Size, 0.55, B.Id}); continue; }
			const Part What = Sort < 6 ? Part::Papers : Sort < 8 || !R.bBare ? Part::Junk : Part::Rubble;
			const int32_t Look = What == Part::Junk ? (Sort & 1 ? 2 : 4) : Sort % 3;
			Out.push_back({What, static_cast<uint8_t>(Look), X0 + R.X + Lx, Y0 - 0.012, Z0 + R.Z + Lz, Yaw, Size, Size, Size, B.Id});
		}
		for (int32_t Z = R.Z; Z < R.Z + R.D; ++Z) for (int32_t X = R.X; X < R.X + R.W; ++X) for (int32_t Dir = 0; Dir < 4; ++Dir)
		{
			const uint8_t K = KindAt(X, Z, Dir);
			const int32_t Front1 = (Dir + 2) % 4, Here = Taken[Z * B.W + X];
			if (K == Edge::WINDOW || K == Edge::WINDOW_BROKEN)
			{
				const uint32_t H = Hash(B.Seed, static_cast<uint32_t>(X * 131 + Z * 7 + Dir), static_cast<uint32_t>(Floor) + 77u);
				const bool bEnd = X == R.X || Z == R.Z || X == R.X + R.W - 1 || Z == R.Z + R.D - 1;
				if (!Here && bEnd && H % 3 == 0 && R.Kind != RoomKind::Retail && R.Kind != RoomKind::Storage && R.Kind != RoomKind::Lobby) Put(Part::Radiator, 0, X, Z, Front1, 0, 0, 0);
				if (bHome && B.Type != "cabin" && H % 5 < 3) Put(Part::Curtain, static_cast<int32_t>(H >> 5 & 1), X, Z, Front1, 0, 0, 0.02);
			}
			else if (K == Edge::WALL)
			{
				if (Here < 2 && (bHome || bWork) && Hash(B.Seed, static_cast<uint32_t>(X * 57 + Z * 3 + Dir), static_cast<uint32_t>(Floor) + 99u) % 6 == 0) Put(Part::Picture, D.Int(0, 3), X, Z, Front1, 0, D.Range(-0.06, 0.06), 0);
			}
			else if (K == Edge::DOORWAY && R.Kind != RoomKind::Corridor)
			{
				// the leaf stands folded back against the wall beside the opening, on whichever side is free
				for (const int32_t Way : {1, -1})
				{
					const int32_t Nx = X + DIR_Z[Front1] * Way, Nz = Z - DIR_X[Front1] * Way;
					if (Nx < R.X || Nz < R.Z || Nx >= R.X + R.W || Nz >= R.Z + R.D || KindAt(Nx, Nz, Dir) != Edge::WALL || Taken[Nz * B.W + Nx] == 2) continue;
					const uint32_t H = Hash(B.Seed, static_cast<uint32_t>(X * 11 + Z), static_cast<uint32_t>(Floor) + 55u);
					if (H % 4 == 0) break;  // taken off for firewood
					// right: hinged at the right jamb, leaf running on to the right. Left: the same turned about
					const double Ajar = 4.0 + H % 9;
					if (Way > 0) Put(Part::InnerDoor, static_cast<int32_t>(B.Seed >> 4), X, Z, Front1, 0.52, 0, 0.03, Ajar);
					else Put(Part::InnerDoor, static_cast<int32_t>(B.Seed >> 4), X, Z, Front1, -0.52, 0, 0.07, 180.0 - Ajar);
					break;
				}
			}
		}
	}
	LiveIn(Map, B, L, Floor, Out);
}
}
