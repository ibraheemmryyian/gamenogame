// Checks downtown (City/Rules): the openings match the server's, nothing solid stands where a body can walk, the
// shapes are sound, and the first block is cheap enough. Not part of the Unreal build.
#include "Z1CityBreak.h"
#include "Z1CityKit.h"
#include "Z1CityRooms.h"
#include "Z1CityInside.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

using namespace z1;
using namespace z1::city;

static std::string Dir;
static long Checks = 0, Failures = 0;
static void Ok(bool Good, const std::string& What)
{
	++Checks;
	if (!Good) { if (++Failures <= 25) std::printf("FAIL %s\n", What.c_str()); }
}
static std::vector<uint8_t> Bin(const char* Name)
{
	std::ifstream F(Dir + "/" + Name, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(F), {});
}

static void Sound(const Mesh& M, const std::string& Name)
{
	Ok(!M.Empty() && M.Tris.size() == M.Slots.size() * 3, Name + " has triangles");
	bool bGood = true, bFaces = true;
	for (const Vert& V : M.Verts)
	{
		bGood &= std::isfinite(V.X + V.Y + V.Z + V.U + V.V) && std::fabs(V.Nx * V.Nx + V.Ny * V.Ny + V.Nz * V.Nz - 1.0f) < 0.01f;
		bGood &= V.Kind >= 0 && V.Kind < static_cast<float>(Skin::Count) && V.Grime >= 0 && V.Grime <= 1 && V.R >= 0 && V.R < 0.6f && V.G < 0.6f && V.B < 0.6f;
	}
	for (int32_t T = 0; T < M.Triangles(); ++T)
	{
		const Vert &A = M.Verts[M.Tris[T * 3]], &B = M.Verts[M.Tris[T * 3 + 1]], &C = M.Verts[M.Tris[T * 3 + 2]];
		const double E1[3] = {B.X - A.X, B.Y - A.Y, B.Z - A.Z}, E2[3] = {C.X - A.X, C.Y - A.Y, C.Z - A.Z};
		const double N[3] = {E1[1] * E2[2] - E1[2] * E2[1], E1[2] * E2[0] - E1[0] * E2[2], E1[0] * E2[1] - E1[1] * E2[0]};
		bFaces &= N[0] * (A.Nx + B.Nx + C.Nx) + N[1] * (A.Ny + B.Ny + C.Ny) + N[2] * (A.Nz + B.Nz + C.Nz) <= 0;
	}
	Ok(bGood, Name + " has sane numbers");
	Ok(bFaces, Name + " faces the way its normals point");
}

/** how far the triangles of a piece reach at body height, turned into world cells and tested against the server's flags */
static bool Clear(const World& Map, const Placed& P, const Mesh& M, const std::vector<Plan>& Plans, std::string& Why)
{
	const double C = std::cos(P.Yaw / 57.29577951308232), S = std::sin(P.Yaw / 57.29577951308232), Ground = Map.HeightAt(P.X, P.Z);
	for (const Vert& V : M.Verts)
	{
		const double Lx = V.X * P.Sx / 100, Ly = V.Y * P.Sy / 100, Y = P.Y + V.Z * P.Sz / 100 - Ground;
		if (Y < 0.36 || Y > 2.1) continue;  // stepped over, or overhead
		const double X = P.X + Lx * C - Ly * S, Z = P.Z + Lx * S + Ly * C;
		// in a blocked cell or indoors; a body's middle stops 0.32 m short of one, so a hand's breadth over the edge is fine
		bool bShut = false;
		for (const double Qx : {-0.2, 0.0, 0.2}) for (const double Qz : {-0.2, 0.0, 0.2})
		{
			const int32_t Cell = Map.GroundCell(X + Qx, Z + Qz);
			bShut |= Map.BOf[Cell] >= 0 || (Map.Flags[Cell] & Nf::BLOCKED);
		}
		if (bShut) continue;
		// against a wall: a body's middle stops 0.42 m from the wall line
		double Near = 1e9;
		for (const Plan& B : Plans)
		{
			const double Dx = std::max({B.X0 - X, 0.0, X - B.X0 - B.W}), Dz = std::max({B.Z0 - Z, 0.0, Z - B.Z0 - B.D});
			Near = std::min(Near, std::hypot(Dx, Dz));
		}
		if (Near <= 0.62) continue;
		Why = std::to_string(X + MAP_HALF) + "," + std::to_string(Z + MAP_HALF) + " height " + std::to_string(Y) + ", " + std::to_string(Near) + " m from a wall";
		return false;
	}
	return true;
}

int main(int argc, char** argv)
{
	Dir = argc > 1 ? argv[1] : ".";
	const std::string Root = argc > 2 ? argv[2] : std::string(__FILE__).substr(0, std::string(__FILE__).rfind("unreal/Tests"));
	if (std::system(("node \"" + Root + "tools/unreal-fixtures-city.mjs\" \"" + Dir + "\"").c_str()) != 0) return 1;

	World Map;
	const auto H = Bin("height.bin"), Nav = Bin("nav.bin"), Surface = Bin("surface.bin");
	Map.Height.assign(reinterpret_cast<const float*>(H.data()), reinterpret_cast<const float*>(H.data() + H.size()));
	{ std::ifstream F(Dir + "/city-buildings.txt"); Building B; while (F >> B.Id >> B.Type >> B.Cx >> B.Cz >> B.W >> B.D >> B.Floors >> B.Face >> B.Seed >> B.BaseY >> B.NodeBase >> B.Site) Map.Buildings.push_back(B); }
	Map.NodeCount = static_cast<int32_t>(Nav.size() / 9);
	Ok(Map.LoadNav(Nav.data(), Nav.size()) && Surface.size() == static_cast<size_t>(MAP_N) * MAP_N, "map loads");

	const Area Block = FirstBlock(), City = WholeCity();
	std::vector<Plan> Plans;
	for (const Building& B : Map.Buildings) if (Draws(B.Type)) Plans.push_back(Survey(Map, B));
	Ok(Plans.size() == Map.Buildings.size(), "every building is surveyed");
	Ok(std::count_if(Plans.begin(), Plans.end(), [&](const Plan& P) { return City.Holds(P.X0 + MAP_HALF, P.Z0 + MAP_HALF); }) == 89, "all of downtown is among them");

	long BlockTris[3] = {}, BlockWalls = 0, MapTris[3] = {}, MapVerts = 0;
	for (const Plan& P : Plans)
	{
		const std::string Name = P.Type + " " + std::to_string(P.Id);
		const bool bBlock = Block.Holds(P.X0 + MAP_HALF, P.Z0 + MAP_HALF);
		int64_t Last = 1LL << 40;
		for (int32_t L = 0; L < 3; ++L)
		{
			const Mesh M = Shell(P, L);
			Sound(M, Name + " lod " + std::to_string(L));
			Ok(M.Triangles() < Last, Name + " gets simpler with distance");
			Last = M.Triangles();
			if (bBlock) BlockTris[L] += M.Triangles();
			MapTris[L] += M.Triangles();
			MapVerts += static_cast<long>(M.Verts.size());
			if (L > 0) continue;
			// the outside may not cover an opening, and must cover every wall
			for (int32_t Side = 0; Side < 4; ++Side)
			{
				const Frame F = P.Side(Side);
				const int32_t N = P.Len(Side);
				std::vector<uint8_t> Seen(static_cast<size_t>(N) * P.Floors);
				for (int32_t T = 0; T < M.Triangles(); ++T)
				{
					double S[3], Y[3], O[3];
					bool bOut = true;
					for (int32_t K = 0; K < 3; ++K)
					{
						const Vert& V = M.Verts[M.Tris[T * 3 + K]];
						const double X = V.X / 100 - F.X, Z = V.Y / 100 - F.Z;
						S[K] = X * F.Sx + Z * F.Sz; O[K] = X * F.Ox + Z * F.Oz; Y[K] = V.Z / 100;
						bOut &= V.Nx * F.Ox + V.Ny * F.Oz > 0.7;
					}
					if (!bOut || std::min({O[0], O[1], O[2]}) < -0.08 || std::max({O[0], O[1], O[2]}) > 0.5) continue;
					const double Area2 = (S[1] - S[0]) * (Y[2] - Y[0]) - (S[2] - S[0]) * (Y[1] - Y[0]);
					if (std::fabs(Area2) < 1e-9) continue;
					const int32_t C0 = std::max(0, static_cast<int32_t>(std::floor(std::min({S[0], S[1], S[2]}) - 0.5))), C1 = std::min(N - 1, static_cast<int32_t>(std::ceil(std::max({S[0], S[1], S[2]}) - 0.5)));
					for (int32_t Fl = 0; Fl < P.Floors; ++Fl) for (int32_t C = C0; C <= C1; ++C)
					{
						// a point in the pane, off the bars; for a door at waist height
						const double Ps = C + 0.31, Py = Fl * FLOOR_H + 1.37;
						const double A = ((S[1] - Ps) * (Y[2] - Py) - (S[2] - Ps) * (Y[1] - Py)) / Area2, B = ((S[2] - Ps) * (Y[0] - Py) - (S[0] - Ps) * (Y[2] - Py)) / Area2;
						if (A >= 0 && B >= 0 && A + B <= 1) Seen[Fl * N + C] = 1;
					}
				}
				for (int32_t Fl = 0; Fl < P.Floors; ++Fl) for (int32_t C = 0; C < N; ++C)
				{
					const uint8_t K = P.Kind(Side, Fl, C);
					if (IsWindow(K) || IsDoor(K)) Ok(!Seen[Fl * N + C] || (P.Type == "police" && Fl == 0), Name + " leaves its opening open: side " + std::to_string(Side) + " floor " + std::to_string(Fl) + " at " + std::to_string(C));
					else { Ok(Seen[Fl * N + C], Name + " has wall where the server has: side " + std::to_string(Side) + " floor " + std::to_string(Fl) + " at " + std::to_string(C)); ++BlockWalls; }
				}
			}
		}
	}

	for (int32_t K = 0; K < static_cast<int32_t>(Part::Count); ++K) for (int32_t V = 0; V < Info(static_cast<Part>(K)).Variants; ++V)
	{
		int32_t Last = 1 << 30;
		for (int32_t L = 0; L < 3; ++L)
		{
			const Mesh M = Piece(static_cast<Part>(K), V, L);
			Sound(M, std::string(Info(static_cast<Part>(K)).Slot) + " " + std::to_string(V) + " lod " + std::to_string(L));
			Ok(M.Triangles() <= Last, std::string(Info(static_cast<Part>(K)).Slot) + " gets simpler with distance");
			Last = M.Triangles();
		}
	}
	Sound(Shards(0), "shards");
	Ok(Pane().Triangles() == 2, "a pane is two triangles");

	// --- where things stand
	std::vector<Placed> All;
	std::vector<Prop> Props;
	{
		std::ifstream F(Dir + "/city-props.txt"); std::string M; Prop P{Part::Barrier, 0, 0, 0, 0};
		while (F >> M >> P.X >> P.Y >> P.Z >> P.Rot)
		{
			bool bKnown = false;
			for (int32_t K = 0; K < static_cast<int32_t>(Part::Count); ++K) if ("SM_" + M == Info(static_cast<Part>(K)).Slot) { P.What = static_cast<Part>(K); bKnown = true; }
			Ok(bKnown, "the map's " + M + " has a piece");
			Props.push_back(P);
		}
	}
	std::vector<Car> Cars;
	{ std::ifstream F(Dir + "/city-cars.txt"); std::string M; Car C{0, 0, 0, 0, 0}; while (F >> M >> C.X >> C.Y >> C.Z >> C.Rot) { Cars.push_back(C); ++C.Id; } }
	std::vector<Claim> Claims;
	TellStories(Map, City, Surface.data(), Plans, Cars, Props, All, Claims);
	{
		std::map<Part, int> Told;
		for (const Placed& P : All) ++Told[P.What];
		for (int32_t K = static_cast<int32_t>(Part::Skid); K <= static_cast<int32_t>(Part::Goods); ++K)
		{
			const Part What = static_cast<Part>(K);
			Ok(Told[What] > 3 || What == Part::GlassSpill, std::string(Info(What).Slot) + " is used on the map");
			std::printf("%s%s %d", K == static_cast<int32_t>(Part::Skid) ? "stories: " : ", ", Info(What).Slot + 3, Told[What]);
		}
		std::printf("; %d pieces in all\n", static_cast<int32_t>(All.size()));
		bool bApart = true;
		for (size_t I = 0; I < Claims.size(); ++I) for (size_t J = 0; J < I; ++J) bApart &= Claims[I].Building != Claims[J].Building || Claims[I].Side != Claims[J].Side || Claims[I].A >= Claims[J].C || Claims[J].A >= Claims[I].C;
		Ok(bApart && Claims.size() > 200, "no two scenes share a wall");
		// what lies on open ground can be stepped over
		for (const Placed& P : All) if (P.What == Part::Luggage || P.What == Part::Goods || P.What == Part::Covered || P.What == Part::Hearth || P.What == Part::Bedding)
		{
			float Top = 0;
			for (const Vert& V : Piece(P.What, P.Variant, 0).Verts) Top = std::max(Top, V.Z);
			Ok(Top < 34, std::string(Info(P.What).Slot) + " is low enough to step over");
		}
	}
	for (const Plan& P : Plans) DressBuilding(P, Claims, All);
	DressStreets(Map, City, Surface.data(), Plans, Props, All);
	{
		std::vector<Placed> Fences;
		DressFences(Map, Fences);
		long Edges = 0;
		for (int32_t N = 0; N < MAP_N * MAP_N; ++N) if (Map.BOf[N] < 0) for (const int32_t Way : {0, 3}) Edges += Map.EdgeKind(N, Way) == Edge::FENCE;
		Ok(static_cast<long>(Fences.size()) == Edges && Edges > 1000, "every metre of fence is drawn");
		std::map<Part, int> Kinds;
		for (const Placed& P : Fences) ++Kinds[P.What];
		Ok(Kinds.size() == 3, "there are three kinds of fence");
		for (const Part What : {Part::FenceLog, Part::FenceConcrete, Part::FenceScrap}) for (int32_t V = 0; V < Info(What).Variants; ++V)
		{
			bool bThin = true;
			for (const Vert& Q : Piece(What, V, 0).Verts) bThin &= Q.Z > 210 || (std::fabs(Q.X) < 25 && std::fabs(Q.Y) < 60);
			Ok(bThin, "a fence stays on its line");
		}
		std::printf("fences: %ld m: %d log, %d concrete, %d scrap\n", Edges, Kinds[Part::FenceLog], Kinds[Part::FenceConcrete], Kinds[Part::FenceScrap]);
	}
	for (const Placed& P : All)
	{
		// World/Rules/Z1Roads.cpp draws the asphalt 6 cm and the paint 7 cm over the ground
		if (P.What != Part::Papers && P.What != Part::Manhole && P.What != Part::Drain) continue;
		const int32_t Cell = Map.GroundCell(P.X, P.Z);
		const uint8_t On = Surface[Cell];
		if (P.What == Part::Drain || On == 1) Ok(P.Y - Map.HeightAt(P.X, P.Z) > 0.055, "what lies on the road is not under it");
	}
	{
		// the rooms and furniture are the server's own
		std::ifstream F(Dir + "/city-rooms.txt");
		int32_t Id, Rooms, Things;
		long Pieces = 0;
		while (F >> Id >> Rooms >> Things)
		{
			const Layout L = LayoutRooms(Map.Buildings[Id]);
			const std::string Name = Map.Buildings[Id].Type + " " + std::to_string(Id);
			Ok(static_cast<int32_t>(L.Rooms.size()) == Rooms && static_cast<int32_t>(L.Furniture.size()) == Things, Name + " has the server's number of rooms and furniture");
			for (int32_t K = 0; K < Rooms; ++K)
			{
				std::string Kind; Room R;
				F >> Kind >> R.F >> R.X >> R.Z >> R.W >> R.D;
				if (K >= static_cast<int32_t>(L.Rooms.size())) continue;
				const Room& O = L.Rooms[K];
				Ok(Kind == RoomName(O.Kind) && R.F == O.F && R.X == O.X && R.Z == O.Z && R.W == O.W && R.D == O.D, Name + " has the server's rooms");
			}
			for (int32_t K = 0; K < Things; ++K)
			{
				std::string Model; int32_t Fl, X, Z, Rot;
				F >> Model >> Fl >> X >> Z >> Rot;
				if (K >= static_cast<int32_t>(L.Furniture.size())) continue;
				const Furnishing& O = L.Furniture[K];
				Ok(Model == FurnName(O.What) && Fl == O.F && X == O.X && Z == O.Z && Rot == O.Rot, Name + " has the server's furniture");
				const bool bShut = (Map.Flags[Map.BNode(Map.Buildings[Id], Fl, X, Z)] & Nf::BLOCKED) != 0;
				if (O.bBlocks) Ok(bShut, Name + " furniture stands where the server blocks");
				++Pieces;
			}
		}
		std::printf("rooms: %ld pieces of furniture as the server has them\n", Pieces);
		Ok(Pieces > 1000, "there is furniture");
	}
	{
		// from inside: every wall, floor and ceiling is covered, and nothing solid sticks out of the metre blocked for it
		long Storeys = 0, Tris = 0, Most = 0, Pieces = 0, PieceTris1 = 0, PieceTris0 = 0, MostPieces = 0;
		std::map<int32_t, Mesh> Kit[2];
		std::map<std::string, int> Left;
		for (const Building& B : Map.Buildings)
		{
			const Layout L = LayoutRooms(B);
			const std::string Name = B.Type + " " + std::to_string(B.Id);
			for (int32_t Fl = 0; Fl < B.Floors; ++Fl)
			{
				const Mesh M = Inside(Map, B, L, Fl);
				Sound(M, Name + " inside, storey " + std::to_string(Fl));
				double Up = 0, Down = 0;
				for (int32_t T = 0; T < M.Triangles(); ++T)
				{
					const Vert &A = M.Verts[M.Tris[T * 3]], &C = M.Verts[M.Tris[T * 3 + 1]], &E = M.Verts[M.Tris[T * 3 + 2]];
					const double Area = std::fabs((C.X - A.X) * (E.Y - A.Y) - (C.Y - A.Y) * (E.X - A.X)) * 0.5e-4, Y = A.Z / 100.0 - Fl * FLOOR_H;
					if (A.Nz > 0.9f && std::fabs(Y - 0.008) < 0.002) Up += Area;
					if (A.Nz < -0.9f && std::fabs(Y - 2.985) < 0.002) Down += Area;
				}
				int32_t Holes = 0, Above = 0;
				for (int32_t Z = 0; Z < B.D; ++Z) for (int32_t X = 0; X < B.W; ++X)
				{
					Holes += (Map.Flags[Map.BNode(B, Fl, X, Z)] & Nf::HOLE) != 0;
					Above += Fl + 1 < B.Floors && (Map.Flags[Map.BNode(B, Fl + 1, X, Z)] & Nf::HOLE);
				}
				Ok(std::fabs(Up - (B.W * B.D - Holes)) < 0.1, Name + " has a floor wherever the server has one");
				Ok(std::fabs(Down - (B.W * B.D - Above)) < 0.1, Name + " has a ceiling but for the stairwell");
				std::vector<Placed> In;
				FurnishStorey(Map, B, L, Fl, In);
				long T0 = 0;
				for (const Placed& P : In)
				{
					const int32_t Key = static_cast<int32_t>(P.What) * 16 + P.Variant;
					for (int32_t Q = 0; Q < 2; ++Q) if (!Kit[Q].count(Key)) Kit[Q][Key] = Piece(P.What, P.Variant, Q);
					T0 += Kit[0][Key].Triangles(); PieceTris1 += Kit[1][Key].Triangles();
					const double Cs = std::cos(P.Yaw / 57.29577951308232), Sn = std::sin(P.Yaw / 57.29577951308232);
					bool bIn = true;
					for (const Vert& V : Kit[1][Key].Verts)
					{
						const double Lx = V.X * P.Sx / 100, Ly = V.Y * P.Sy / 100, X = P.X + Lx * Cs - Ly * Sn + MAP_HALF, Z = P.Z + Lx * Sn + Ly * Cs + MAP_HALF;
						bIn &= X > B.Cx + 0.05 && Z > B.Cz + 0.05 && X < B.Cx + B.W - 0.05 && Z < B.Cz + B.D - 0.05;
					}
					Ok(bIn, Name + " keeps its " + Info(P.What).Slot + " indoors");
					if (P.What < Part::BedHospital || P.What >= Part::OnWall)
					{
						// what the last people left is low, or flat against a wall, and in one room with its middle
						const int32_t Home = L.At(Fl, static_cast<int32_t>(P.X + MAP_HALF - B.Cx), static_cast<int32_t>(P.Z + MAP_HALF - B.Cz));
						bool bOne = true, bLow = true;
						for (const Vert& V : Kit[0][Key].Verts)
						{
							const double Lx = V.X * P.Sx / 100, Ly = V.Y * P.Sy / 100, X = P.X + Lx * Cs - Ly * Sn + MAP_HALF - B.Cx, Z = P.Z + Lx * Sn + Ly * Cs + MAP_HALF - B.Cz;
							bOne &= L.At(Fl, static_cast<int32_t>(X), static_cast<int32_t>(Z)) == Home;
							bLow &= V.Z * P.Sz < 36 || P.What == Part::OnWall || (P.What == Part::ByWall && V.X < 46);
						}
						const bool bScatter = P.What == Part::Papers || P.What == Part::Junk || P.What == Part::Rubble;
						Ok(bOne || bScatter, Name + " keeps its " + Info(P.What).Slot + " in one room");
						Ok(bLow || bScatter, Name + " leaves no " + Info(P.What).Slot + " in the way");
						++Left[P.What == Part::OnWall ? "walls" : P.What == Part::ByWall ? "heaps" : bScatter ? "litter" : "floors"];
					}
				}
				Pieces += static_cast<long>(In.size()); PieceTris0 += T0; MostPieces = std::max(MostPieces, T0);
				++Storeys; Tris += M.Triangles(); Most = std::max<long>(Most, M.Triangles());
			}
		}
		std::printf("inside: %ld storeys, %ld triangles each (most %ld), %ld pieces each with %ld near and %ld far triangles (most %ld)\n", Storeys, Tris / Storeys, Most, Pieces / Storeys, PieceTris0 / Storeys, PieceTris1 / Storeys, MostPieces);
		std::printf("signs of life: %d on walls, %d on floors, %d stacked against walls\n", Left["walls"], Left["floors"], Left["heaps"]);
		Ok(Left["walls"] > 800 && Left["floors"] > 800 && Left["heaps"] > 100, "rooms show who lived there");
	}
	std::map<int32_t, Mesh> Near;
	long BlockPieces = 0, PieceTris = 0;
	for (const Placed& P : All)
	{
		const int32_t Key = static_cast<int32_t>(P.What) * 16 + P.Variant;
		if (!Near.count(Key)) Near[Key] = Piece(P.What, P.Variant, 0);
		std::string Why;
		// plants give way; the map's own bags, bins, barriers and searchlights are where the server put them
		const bool bSoft = P.What == Part::Weeds || P.What == Part::Ivy || P.What == Part::Leaves;
		const bool bMaps = P.What == Part::Trashbag || P.What == Part::Searchlight || P.What == Part::Barrier || P.What == Part::TrashCan;
		const bool bClear = bSoft || bMaps || Clear(Map, P, Near[Key], Plans, Why);
		if (!bClear) Ok(false, std::string(Info(P.What).Slot) + " blocks nobody's way: " + Why);
		else Ok(true, "");
		if (Block.Holds(P.X + MAP_HALF, P.Z + MAP_HALF)) { ++BlockPieces; PieceTris += Piece(P.What, P.Variant, 1).Triangles(); }
	}
	std::vector<Placed> Leaves;
	long Doors = 0;
	for (const Plan& P : Plans) { DoorLeaves(P, Map, Leaves); for (int32_t S = 0; S < 4; ++S) for (const uint8_t K : P.Kinds[S]) Doors += K == Edge::DOOR || K == Edge::DOOR_OPEN; }
	Ok(static_cast<long>(Leaves.size()) == Doors && Doors > 100, "every outside door has a leaf");
	{
		// doors that open, shut, shake and break, on a copy of the map
		World Mine = Map;
		std::vector<Leaf> Hung = HangDoors(Mine, Plans);
		Ok(static_cast<long>(Hung.size()) == Doors, "every door hangs");
		int Flat = 0;
		for (Leaf& L : Hung)
		{
			const std::string Name = "door of " + Mine.Buildings[L.Building].Type + " " + std::to_string(L.Building);
			auto Rest = [&](double Dt) { int N = 0; while (Swing(L, Dt) && N < 2000) ++N; return N * Dt; };
			const Mesh M = Piece(L.What, L.Variant, 0);
			// the leaf's lowest and highest point, and how far it reaches indoors, in the pose it has now
			auto Reach = [&](double& Lo, double& Hi, double& In)
			{
				const Placed P = Pose(L);
				const double Sp = std::sin(P.Pitch / 57.29577951308232), Cp = std::cos(P.Pitch / 57.29577951308232), Sr = std::sin(P.Roll / 57.29577951308232), Cr = std::cos(P.Roll / 57.29577951308232);
				const double Sy = std::sin(P.Yaw / 57.29577951308232), Cy = std::cos(P.Yaw / 57.29577951308232);
				Lo = 1e9; Hi = In = -1e9;
				for (const Vert& V : M.Verts)
				{
					// FRotationMatrix: roll, then pitch, then yaw
					const double X = V.X * Cp * Cy + V.Y * (Sr * Sp * Cy - Cr * Sy) - V.Z * (Cr * Sp * Cy + Sr * Sy);
					const double Y = V.X * Cp * Sy + V.Y * (Sr * Sp * Sy + Cr * Cy) + V.Z * (Cy * Sr - Cr * Sp * Sy);
					const double Z = V.X * Sp - V.Y * Sr * Cp + V.Z * Cr * Cp;
					const double Up = P.Y - L.Y + Z / 100;
					Lo = std::min(Lo, Up); Hi = std::max(Hi, Up);
					In = std::max(In, -(X * DIR_X[L.Dir] + Y * DIR_Z[L.Dir]) / 100);
				}
			};
			double Lo, Hi, In;
			const uint8_t Was = Mine.EdgeKind(L.Node, L.Dir);
			Mine.SetEdge(L.Node, L.Dir, Edge::DOOR_OPEN);
			Ok(Notice(L, Mine) || Was == Edge::DOOR_OPEN, Name + " notices that it opened");
			const double Took = Rest(1.0 / 60);
			Ok(Took < 1.2 && L.Turned > 95, Name + " swings open in about a second");
			Reach(Lo, Hi, In);
			Ok(Lo > -0.01 && Hi > 2.0 && In > 0.7 && In < 1.0, Name + " opens inwards");
			Mine.SetEdge(L.Node, L.Dir, Edge::DOOR);
			Ok(Notice(L, Mine), Name + " notices that it shut");
			Rest(1.0 / 30);
			Reach(Lo, Hi, In);
			Ok(L.Turned == 0 && In < 0.12, Name + " shuts in its frame");
			L.Shake = 1;
			Ok(Rest(1.0 / 60) < 1.0 && L.Shake == 0, Name + " stops shaking");
			Mine.SetEdge(L.Node, L.Dir, Edge::DOOR_OPEN);
			L.bOpen = L.bBroken = true;
			Ok(Rest(1.0 / 60) < 3.0 && L.Fallen == 1, Name + " comes to rest when it breaks");
			Reach(Lo, Hi, In);
			Ok(Lo > -0.035, Name + " does not sink into the floor");
			Ok(L.bFlat ? Hi < 0.2 && In > 2.0 : Hi > 1.9, Name + " lies flat indoors or hangs");
			Flat += L.bFlat;
			Leaf Again = L;
			Settle(Again);
			Ok(std::fabs(Pose(Again).Pitch - Pose(L).Pitch) < 0.01 && std::fabs(Pose(Again).Yaw - Pose(L).Yaw) < 0.01, Name + " stays as it broke");
		}
		Ok(Flat > 20 && Flat < Doors - 20, "some fall and some hang");
		for (const bool bWood : {false, true}) Sound(ShardMesh(bWood), "a splinter");
		std::vector<Shard> Air;
		Burst(Air, {10, 5, 10}, 1, 0, 5, 1.8, 1, 9);
		Splinter(Air, Hung[0], 11);
		Ok(Air.size() == 50, "a pane and a door give fifty bits");
		double T = 0;
		int Outside = 0;
		for (const Shard& S : Air) Outside += !S.bWood && S.V.X > 0;
		Ok(Outside > 20, "glass goes the way of the blow");
		for (; !Air.empty() && T < 20; T += 1.0 / 60)
		{
			bool bAbove = true;
			std::vector<Shard> Next;
			for (Shard& S : Air) if (Fly(S, 1.0 / 60)) { bAbove &= S.P.Y > S.Floor - 0.2; Next.push_back(S); }
			Air.swap(Next);
			if (!bAbove) { Ok(false, "nothing falls through the floor"); break; }
		}
		Ok(T < 10, "the bits are cleared away");
		std::vector<Placed> Lie;
		for (const Plan& P : Plans) for (int32_t Side = 0; Side < 4; ++Side) for (int32_t S = 0; S < P.Len(Side); ++S) if (IsWindow(P.Kind(Side, 0, S))) Spilled(P, Map, Side, 0, S, Lie);
		bool bLow = true;
		for (const Placed& P : Lie)
		{
			const bool bIn = Map.BOf[Map.GroundCell(P.X, P.Z)] >= 0;
			bLow &= std::fabs(P.Y - (bIn ? Map.Buildings[P.Building].BaseY : Map.HeightAt(P.X, P.Z))) < 0.03;
		}
		Ok(bLow && Lie.size() > 1000, "broken glass lies on the floor and the ground");
		std::printf("doors: %ld, %d of them fall flat when broken\n", Doors, Flat);
	}
	std::vector<Placed> Only;
	DressStreets(Map, Block, Surface.data(), Plans, Props, Only);
	for (const Placed& P : Only) Ok(Block.Holds(P.X + MAP_HALF, P.Z + MAP_HALF), "the first block's pieces stay in it");

	std::printf("first block: walls %ld / %ld / %ld triangles near, middle, far; %ld pieces, %ld triangles at middle distance\n", BlockTris[0], BlockTris[1], BlockTris[2], BlockPieces, PieceTris);
	std::printf("whole map: %d buildings, walls %ld / %ld / %ld triangles, %ld vertices held, %d pieces outside\n", static_cast<int32_t>(Plans.size()), MapTris[0], MapTris[1], MapTris[2], MapVerts, static_cast<int32_t>(All.size()));
	Ok(MapTris[0] < 2500000 && MapTris[2] < 150000, "the whole map's walls stay within budget");
	std::printf("city: %ld checks, %ld failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
