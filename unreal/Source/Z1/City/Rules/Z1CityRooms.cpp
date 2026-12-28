#include "Z1CityRooms.h"
#include "Z1Rng.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

namespace z1::city
{
namespace
{
	const char* const RoomNames[] = {"corridor", "stairs", "lobby", "ward", "icu", "pharmacy", "office", "meeting", "storage", "bedroom", "living", "kitchen", "bath", "retail", "armory"};
	const char* const FurnNames[] = {
		"bed_hospital", "wheelchair", "cabinet_metal", "chair", "cart", "shelf_metal", "medical_box", "desk_office", "cabinet_drawer", "shelf_wood",
		"table_round", "crate_wood", "box_cardboard", "barrel", "bed_frame", "nightstand", "cabinet_wood", "sofa", "table_coffee", "armchair",
		"television", "stove", "table_wood", "register", "crate_plastic", "crate_military", "plant_pot"};
	static_assert(sizeof(RoomNames) / sizeof(RoomNames[0]) == static_cast<size_t>(RoomKind::Count));
	static_assert(sizeof(FurnNames) / sizeof(FurnNames[0]) == static_cast<size_t>(Furn::Count));

	using RK = RoomKind;
	struct TypeRow
	{
		const char* Type;
		int32_t Corridor;               // its width; 0 for an open plan
		std::vector<RK> Rooms;
		int32_t RoomLo, RoomHi;
		double Win, Front;              // Front below 0: not given
		int32_t WideDoor;
		double Thin;                    // share of rooms above the lobby floors with nothing in them
	};
	const std::vector<TypeRow>& Types()
	{
		// BTYPES
		static const std::vector<TypeRow> Rows = {
			{"hospital", 3, {RK::Ward, RK::Ward, RK::Ward, RK::Icu, RK::Pharmacy, RK::Office, RK::Storage}, 5, 8, 0.72, -1, 1, 0},
			{"apartment", 2, {RK::Bedroom, RK::Living, RK::Kitchen, RK::Bedroom}, 4, 6, 0.5, -1, 1, 0},
			{"office", 2, {RK::Office, RK::Office, RK::Meeting, RK::Storage}, 4, 8, 0.75, -1, 1, 0},
			{"tower", 2, {RK::Office, RK::Office, RK::Meeting, RK::Storage, RK::Office}, 5, 9, 1, 0.85, 1, 0.7},
			{"highrise", 2, {RK::Bedroom, RK::Living, RK::Kitchen, RK::Bedroom, RK::Bath}, 4, 7, 1, 0.7, 1, 0.65},
			{"house", 2, {RK::Living, RK::Kitchen, RK::Bedroom, RK::Bath}, 3, 6, 0.35, -1, 1, 0},
			{"store", 0, {RK::Retail}, 0, 0, 0.3, 0.9, 1, 0},
			{"hardware", 0, {RK::Retail}, 0, 0, 0.2, 0.8, 1, 0},
			{"gas", 0, {RK::Retail}, 0, 0, 0.3, 0.8, 1, 0},
			{"police", 2, {RK::Office, RK::Armory, RK::Office, RK::Storage}, 4, 6, 0.4, -1, 1, 0},
			{"barracks", 0, {RK::Armory}, 0, 0, 0.3, 0.3, 1, 0},
			{"warehouse", 0, {RK::Storage}, 0, 0, 0.12, 0.1, 3, 0},
			{"cabin", 0, {RK::Living}, 0, 0, 0.3, 0.3, 1, 0},
			{"barn", 0, {RK::Storage}, 0, 0, 0.08, 0.0, 3, 0},
		};
		return Rows;
	}
	struct Item { Furn What; bool bBlocks; };
	const std::vector<Item>& ListOf(RK Kind)
	{
		// FURN
		static const std::vector<Item> Lists[] = {
			{}, {},
			{{Furn::Chair, false}, {Furn::PlantPot, true}, {Furn::DeskOffice, true}},
			{{Furn::BedHospital, true}, {Furn::BedHospital, true}, {Furn::Wheelchair, true}, {Furn::CabinetMetal, true}, {Furn::Chair, false}},
			{{Furn::BedHospital, true}, {Furn::Cart, true}, {Furn::CabinetMetal, true}},
			{{Furn::ShelfMetal, true}, {Furn::ShelfMetal, true}, {Furn::MedicalBox, false}},
			{{Furn::DeskOffice, true}, {Furn::Chair, false}, {Furn::CabinetDrawer, true}, {Furn::ShelfWood, true}},
			{{Furn::TableRound, true}, {Furn::Chair, false}, {Furn::Chair, false}},
			{{Furn::ShelfMetal, true}, {Furn::CrateWood, true}, {Furn::BoxCardboard, false}, {Furn::Barrel, true}},
			{{Furn::BedFrame, true}, {Furn::Nightstand, true}, {Furn::CabinetWood, true}},
			{{Furn::Sofa, true}, {Furn::TableCoffee, true}, {Furn::Armchair, true}, {Furn::Television, true}, {Furn::ShelfWood, true}},
			{{Furn::Stove, true}, {Furn::TableWood, true}, {Furn::Chair, false}, {Furn::CabinetWood, true}},
			{{Furn::CabinetMetal, true}},
			{{Furn::ShelfMetal, true}, {Furn::ShelfMetal, true}, {Furn::ShelfMetal, true}, {Furn::Register, true}, {Furn::CratePlastic, false}},
			{{Furn::ShelfMetal, true}, {Furn::CrateMilitary, true}, {Furn::CrateMilitary, true}, {Furn::DeskOffice, true}},
		};
		return Lists[static_cast<size_t>(Kind)];
	}

	struct Storey { std::vector<uint8_t> Edges, Flags; };

	/** free cells that can be walked to on one storey, from the first one beside a door */
	int32_t Reach(const Storey& F, int32_t W, int32_t D)
	{
		const int32_t N = W * D;
		int32_t Seed = -1;
		for (int32_t I = 0; I < N && Seed < 0; ++I)
		{
			if (F.Flags[I] & Nf::BLOCKED) continue;
			for (int32_t Q = 0; Q < 4; ++Q) if (F.Edges[I * 4 + Q] == Edge::DOOR || F.Edges[I * 4 + Q] == Edge::DOORWAY) { Seed = I; break; }
		}
		for (int32_t I = 0; I < N && Seed < 0; ++I) if (!(F.Flags[I] & Nf::BLOCKED)) Seed = I;
		if (Seed < 0) return 0;
		std::vector<uint8_t> Seen(static_cast<size_t>(N), 0);
		std::vector<int32_t> Stack{Seed};
		Seen[Seed] = 1;
		int32_t Count = 0;
		while (!Stack.empty())
		{
			const int32_t I = Stack.back();
			Stack.pop_back();
			++Count;
			for (int32_t Q = 0; Q < 4; ++Q)
			{
				const uint8_t K = F.Edges[I * 4 + Q];
				const int32_t X = I % W + DIR_X[Q], Z = I / W + DIR_Z[Q];
				if ((K != Edge::OPEN && K != Edge::DOORWAY && K != Edge::DOOR) || X < 0 || Z < 0 || X >= W || Z >= D) continue;
				const int32_t J = Z * W + X;
				if (Seen[J] || (F.Flags[J] & Nf::BLOCKED)) continue;
				Seen[J] = 1;
				Stack.push_back(J);
			}
		}
		return Count;
	}

	class Maker
	{
	public:
		Maker(const Building& InB, const TypeRow& InT) : B(InB), T(InT), Dice(InB.Seed), W(InB.W), D(InB.D), bAlongX(InB.W >= InB.D), L(bAlongX ? W : D), Deep(bAlongX ? D : W)
		{
			PU = bAlongX ? 1 : 2; MU = (PU + 2) % 4; PV = bAlongX ? 2 : 1; MV = (PV + 2) % 4;
		}

		Layout Make()
		{
			const bool bCorridor = T.Corridor > 0;
			const int32_t Sd = B.Floors > 2 ? 4 : 2, Cw = T.Corridor;
			if (bCorridor) C0 = std::max(B.Floors > 1 ? Sd : 3, static_cast<int32_t>(std::floor((Deep - Cw) / 2.0)));
			std::vector<int32_t> Stairs;
			if (B.Floors > 1) { Stairs.push_back(0); if (L >= 36) Stairs.push_back(L - 7); }
			bLongFace = bCorridor && (B.Face == PV || B.Face == MV);
			for (Fl = 0; Fl < B.Floors; ++Fl)
			{
				Floors.push_back({std::vector<uint8_t>(static_cast<size_t>(W) * D * 4, 0), std::vector<uint8_t>(static_cast<size_t>(W) * D, Nf::INDOOR)});
				Outside();
				if (bCorridor) CorridorPlan(Stairs, Sd, Cw);
				else OpenPlan();
			}
			Furnish();
			Out.W = W; Out.D = D;
			Out.RoomAt.assign(static_cast<size_t>(W) * D * B.Floors, -1);
			for (size_t I = 0; I < Out.Rooms.size(); ++I)
			{
				const Room& R = Out.Rooms[I];
				for (int32_t Z = R.Z; Z < R.Z + R.D; ++Z) for (int32_t X = R.X; X < R.X + R.W; ++X) Out.RoomAt[(static_cast<size_t>(R.F) * D + Z) * W + X] = static_cast<int16_t>(I);
			}
			return std::move(Out);
		}

	private:
		const Building& B;
		const TypeRow& T;
		Rng Dice;
		int32_t W, D;
		bool bAlongX;
		int32_t L, Deep, PU, MU, PV, MV, C0 = 0, Fl = 0;
		bool bLongFace = false;
		std::vector<Storey> Floors;
		Layout Out;

		int32_t Cell(int32_t U, int32_t V) const { return bAlongX ? V * W + U : U * W + V; }
		void Set(int32_t U, int32_t V, int32_t Dir, uint8_t K)
		{
			std::vector<uint8_t>& E = Floors[Fl].Edges;
			E[Cell(U, V) * 4 + Dir] = K;
			const int32_t Nu = U + (Dir == PU ? 1 : Dir == MU ? -1 : 0), Nv = V + (Dir == PV ? 1 : Dir == MV ? -1 : 0);
			if (Nu >= 0 && Nv >= 0 && Nu < L && Nv < Deep) E[Cell(Nu, Nv) * 4 + (Dir + 2) % 4] = K;
		}
		void LineU(int32_t U0, int32_t U1, int32_t V, int32_t Dir, uint8_t K) { for (int32_t U = U0; U < U1; ++U) Set(U, V, Dir, K); }
		void LineV(int32_t V0, int32_t V1, int32_t U, int32_t Dir, uint8_t K) { for (int32_t V = V0; V < V1; ++V) Set(U, V, Dir, K); }
		void AddRoom(int32_t U, int32_t V, int32_t Lu, int32_t Lv, RK Kind)
		{
			Room R;
			R.F = Fl; R.X = bAlongX ? U : V; R.Z = bAlongX ? V : U; R.W = bAlongX ? Lu : Lv; R.D = bAlongX ? Lv : Lu; R.Kind = Kind;
			Out.Rooms.push_back(R);
		}
		uint8_t Win(int32_t Dir)
		{
			const double P = B.Face == Dir && T.Front >= 0.0 && Fl == 0 ? T.Front : T.Win;
			return Dice.Next() < P ? Edge::WINDOW : Edge::WALL;
		}

		void Outside()
		{
			for (int32_t U = 0; U < L; ++U)
			{
				const bool bCorner = U == 0 || U == L - 1;
				Set(U, 0, MV, bCorner ? static_cast<uint8_t>(Edge::WALL) : Win(MV));
				Set(U, Deep - 1, PV, bCorner ? static_cast<uint8_t>(Edge::WALL) : Win(PV));
			}
			for (int32_t V = 0; V < Deep; ++V)
			{
				const bool bCorner = V == 0 || V == Deep - 1;
				Set(0, V, MU, bCorner ? static_cast<uint8_t>(Edge::WALL) : Win(MU));
				Set(L - 1, V, PU, bCorner ? static_cast<uint8_t>(Edge::WALL) : Win(PU));
			}
		}

		void Split(int32_t V0, int32_t V1, const std::vector<std::pair<int32_t, int32_t>>& Ranges, int32_t DoorV, int32_t DoorDir)
		{
			for (const auto& [A, C] : Ranges)
			{
				for (int32_t U = A; U < C;)
				{
					int32_t Rw = Dice.Int(T.RoomLo, T.RoomHi);
					if (C - U - Rw < T.RoomLo) Rw = C - U;
					const bool bLobby = Fl == 0 && bLongFace && DoorDir == (B.Face + 2) % 4 && U <= L / 2.0 && U + Rw > L / 2.0;
					if (U + Rw < L) LineV(V0, V1, U + Rw - 1, PU, Edge::WALL);
					if (bLobby)
					{
						LineU(U, U + Rw, DoorV, DoorDir, Edge::OPEN);
						const int32_t M = U + (Rw >> 1), Ev = B.Face == MV ? 0 : Deep - 1;
						Set(M, Ev, B.Face, Edge::DOOR);
						if (Rw > 3) Set(M - 1, Ev, B.Face, Edge::DOOR);
					}
					else
					{
						const int32_t Du = U + 1 + static_cast<int32_t>(std::floor(Dice.Next() * std::max(1, Rw - 2)));
						Set(std::min(Du, U + Rw - 1), DoorV, DoorDir, Edge::DOORWAY);
					}
					AddRoom(U, V0, Rw, V1 - V0, bLobby ? RK::Lobby : T.Rooms[static_cast<size_t>(std::floor(Dice.Next() * static_cast<double>(T.Rooms.size())))]);
					U += Rw;
				}
			}
		}

		void CorridorPlan(const std::vector<int32_t>& Stairs, int32_t Sd, int32_t Cw)
		{
			const int32_t C1 = C0 + Cw;
			std::vector<uint8_t>& Edges = Floors[Fl].Edges;
			std::vector<uint8_t>& Flags = Floors[Fl].Flags;
			LineU(0, L, C0, MV, Edge::WALL);
			LineU(0, L, C1 - 1, PV, Edge::WALL);
			AddRoom(0, C0, L, Cw, RK::Corridor);
			std::vector<std::pair<int32_t, int32_t>> Free;
			int32_t A = 0;
			for (const int32_t S : Stairs) { if (S > A) Free.push_back({A, S}); A = S + 7; }
			if (A < L) Free.push_back({A, L});
			for (const int32_t S : Stairs)
			{
				if (S > 0) LineV(0, C0, S, MU, Edge::WALL);
				if (S + 7 < L) LineV(0, C0, S + 6, PU, Edge::WALL);
			}
			Split(0, C0, Free, C0 - 1, PV);
			if (Deep - C1 > 0) Split(C1, Deep, {{0, L}}, C1, MV);
			for (const int32_t S : Stairs)
			{
				const int32_t R0 = C0 - Sd;
				if (R0 > 0)
				{
					LineU(S, S + 7, R0, MV, Edge::WALL);
					if (S == 0) Set(6, Dice.Int(0, R0 - 1), PU, Edge::DOORWAY);
					else Set(S, Dice.Int(0, R0 - 1), MU, Edge::DOORWAY);
					AddRoom(S, 0, 7, R0, RK::Storage);
				}
				Set(S, C0 - 1, PV, Edge::DOORWAY);
				Set(S + 6, C0 - 1, PV, Edge::DOORWAY);
				AddRoom(S, R0, 7, Sd, RK::Stairs);
				auto Flight = [&](bool bOdd, bool bHole)
				{
					const int32_t V = R0 + (bOdd ? 2 : 0), Up = bOdd ? MU : PU, Steps = static_cast<int32_t>(STAIR_LEN);
					for (int32_t K = 0; K < Steps; ++K)
					{
						const int32_t U = S + 1 + K;
						for (int32_t Q = 0; Q < 2; ++Q)
						{
							const int32_t I = Cell(U, V + Q);
							if (bHole) Flags[I] = Nf::INDOOR | Nf::HOLE | Nf::BLOCKED;
							else Flags[I] |= Nf::RAMP;
						}
						if (V > 0 && Edges[Cell(U, V) * 4 + MV] == Edge::OPEN) Set(U, V, MV, Edge::RAIL);
						if (Edges[Cell(U, V + 1) * 4 + PV] == Edge::OPEN) Set(U, V + 1, PV, Edge::RAIL);
					}
					const int32_t LowU = bOdd ? S + 5 : S + 1, HighU = bOdd ? S + 1 : S + 5;
					for (int32_t Q = 0; Q < 2; ++Q)
					{
						if (bHole) Set(LowU, V + Q, bOdd ? PU : MU, Edge::RAIL);
						else
						{
							Set(HighU, V + Q, Up, Edge::WALL);
							Edges[Cell(HighU, V + Q) * 4 + Up] = Edge::OPEN;
						}
					}
				};
				if (Fl < B.Floors - 1) Flight(Fl % 2 == 1, false);
				if (Fl > 0) Flight((Fl - 1) % 2 == 1, true);
			}
			if (Fl == 0)
			{
				const int32_t M = C0 + (Cw >> 1);
				if (B.Face == MU || !bLongFace) Set(0, M, MU, Edge::DOOR);
				Set(L - 1, M, PU, Edge::DOOR);
			}
		}

		void OpenPlan()
		{
			int32_t BackAt = 0;
			if (L >= 12 && B.Type != "barn" && B.Type != "warehouse")
			{
				BackAt = L - Dice.Int(3, 4);
				LineV(0, Deep, BackAt - 1, PU, Edge::WALL);
				Set(BackAt - 1, Dice.Int(1, Deep - 2), PU, Edge::DOORWAY);
				AddRoom(BackAt, 0, L - BackAt, Deep, RK::Storage);
			}
			const int32_t Main = BackAt ? BackAt : L;
			AddRoom(0, 0, Main, Deep, T.Rooms[0]);
			for (int32_t Q = 0; Q < T.WideDoor; ++Q)
			{
				if (B.Face == MV || B.Face == PV) Set(((Main - T.WideDoor) >> 1) + Q, B.Face == MV ? 0 : Deep - 1, B.Face, Edge::DOOR);
				else Set(B.Face == MU ? 0 : L - 1, ((Deep - T.WideDoor) >> 1) + Q, B.Face, Edge::DOOR);
			}
			if (BackAt && B.Face != PU) Set(L - 1, Deep >> 1, PU, Edge::DOOR);
		}

		void Furnish()
		{
			std::vector<int32_t> Total;
			for (const Storey& F : Floors) Total.push_back(Reach(F, W, D));
			for (size_t Index = 0; Index < Out.Rooms.size(); ++Index)
			{
				Room& R = Out.Rooms[Index];
				if (R.Kind == RK::Corridor || R.Kind == RK::Stairs) continue;
				if (T.Thin > 0.0 && R.F > 1 && Dice.Next() < T.Thin) { R.bBare = true; continue; }
				Storey& F = Floors[R.F];
				const int32_t Size = R.W * R.D;
				const bool bFree = R.Kind == RK::Retail || R.Kind == RK::Storage;
				const int32_t Want = std::min(26, static_cast<int32_t>(std::ceil(Size * (bFree ? 0.16 : 0.13))));
				const std::vector<Item>& List = ListOf(R.Kind);
				for (int32_t K = 0, Tries = 0; K < Want && Tries < Want * 5; ++Tries)
				{
					const int32_t X = R.X + Dice.Int(0, R.W - 1), Z = R.Z + Dice.Int(0, R.D - 1), I = Z * W + X;
					if (F.Flags[I] & Nf::BLOCKED) continue;
					int32_t Back = -1;
					bool bDoor = false;
					for (int32_t Q = 0; Q < 4; ++Q)
					{
						const uint8_t E = F.Edges[I * 4 + Q];
						bDoor |= E == Edge::DOOR || E == Edge::DOORWAY;
						if (Back < 0 && (E == Edge::WALL || E == Edge::WINDOW)) Back = Q;
					}
					if (bDoor || (Back < 0 && !bFree)) continue;
					const Item& Next = List[static_cast<size_t>(K) % List.size()];
					if (Next.bBlocks)
					{
						F.Flags[I] |= Nf::BLOCKED;
						if (Reach(F, W, D) != Total[R.F] - 1) { F.Flags[I] &= static_cast<uint8_t>(~Nf::BLOCKED); continue; }
						--Total[R.F];
					}
					Out.Furniture.push_back({Next.What, R.F, X, Z, Back < 0 ? (bAlongX ? 2 : 1) : (Back + 2) % 4, static_cast<int32_t>(Index), Next.bBlocks});
					++K;
				}
				// the finds come from the server; only the draws are repeated, to stay in step
				const int32_t Finds = T.Thin > 0.0 && R.F > 1 ? 1 : std::max(1, static_cast<int32_t>(std::floor(Size / 16.0 + 0.5)));
				for (int32_t K = 0; K < Finds; ++K) for (int32_t Try = 0; Try < 8; ++Try)
				{
					const int32_t X = R.X + Dice.Int(0, R.W - 1), Z = R.Z + Dice.Int(0, R.D - 1);
					if (!(F.Flags[Z * W + X] & Nf::BLOCKED)) break;
				}
			}
		}
	};
}

const char* RoomName(RoomKind K) { return RoomNames[static_cast<size_t>(K)]; }
const char* FurnName(Furn What) { return FurnNames[static_cast<size_t>(What)]; }

Layout LayoutRooms(const Building& B)
{
	for (const TypeRow& T : Types()) if (B.Type == T.Type) return Maker(B, T).Make();
	return {};
}
}
