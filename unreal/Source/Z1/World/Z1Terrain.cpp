// The ground, streamed around the viewer. Within about 450 m it is 64 m chunks: 1 m triangles close by (the server's
// height is bilinear on a 4 m grid, so coarse triangles would not be where bodies stand), 4 m beyond. Further off, one
// 256 m tile with 8 m triangles stands in for sixteen chunks, which is most of the map's draw calls saved. A chunk is
// only made when the viewer first comes near it. Coarse pieces hang a skirt round their edges to cover the seams.
// Roads are ribbons from Rules/Z1Roads laid on those same triangles, a chunk's worth rebuilt along with it.
#include "World/Z1WorldActor.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
	enum EGround { Grass, DryGrass, Scree, Rock, Sand, Asphalt, Dirt, Pavement, GroundCount };

	const FLinearColor GroundColor[GroundCount] = {
		FLinearColor(0.055f, 0.095f, 0.025f), FLinearColor(0.075f, 0.115f, 0.030f), FLinearColor(0.095f, 0.065f, 0.036f),
		FLinearColor(0.13f, 0.12f, 0.105f), FLinearColor(0.24f, 0.19f, 0.11f),
		FLinearColor(0.025f, 0.025f, 0.028f), FLinearColor(0.11f, 0.07f, 0.035f), FLinearColor(0.16f, 0.16f, 0.155f)
	};

	// in the order of z1::roads::Paint
	const FLinearColor PaintColor[static_cast<int32>(z1::roads::Paint::Count)] = {
		FLinearColor(0.025f, 0.025f, 0.028f), FLinearColor(0.12f, 0.105f, 0.085f), FLinearColor(0.09f, 0.065f, 0.032f),
		FLinearColor(0.11f, 0.07f, 0.035f), FLinearColor(0.065f, 0.042f, 0.022f),
		FLinearColor(0.055f, 0.095f, 0.025f), FLinearColor(0.55f, 0.55f, 0.52f), FLinearColor(0.50f, 0.33f, 0.02f)
	};

	// lit as if the hill were round: the slope over 6 m, so the 4 m height grid does not show as facets
	FVector GroundNormal(const z1::World& Rules, double Cx, double Cz)
	{
		const double Dx = (Rules.CellHeight(Cx + 3, Cz) - Rules.CellHeight(Cx - 3, Cz)) / 6.0;
		const double Dz = (Rules.CellHeight(Cx, Cz + 3) - Rules.CellHeight(Cx, Cz - 3)) / 6.0;
		return FVector(-Dx, -Dz, 1.0).GetSafeNormal();
	}

	constexpr int32 ChunkCells = 64, TileCells = 256, ChunksPerTile = TileCells / ChunkCells;
	constexpr double SharpIn = 160.0, SharpOut = 200.0;  // 1 m triangles from, and until
	constexpr double TileIn = 420.0, TileOut = 460.0;    // chunks come back from a tile under, go to it over
	constexpr double SkirtDrop = 8.0;

	struct FSection
	{
		TArray<FVector> Vertices, Normals;
		TArray<int32> Triangles;
		TArray<FVector2D> UVs;
	};
}

std::vector<z1::roads::Line> AZ1WorldActor::RoadLines() const
{
	std::vector<z1::roads::Line> Lines;
	for (const FZ1Road& Road : GameState()->Data().Roads)
	{
		z1::roads::Line Line;
		Line.Type = Road.Kind == TEXT("street") ? z1::roads::Kind::Street : Road.Kind == TEXT("dirt") ? z1::roads::Kind::Dirt : z1::roads::Kind::Highway;
		Line.Half = Road.Half;
		for (const FVector2D& Point : Road.Points) { Line.Xz.push_back(Point.X); Line.Xz.push_back(Point.Y); }
		Lines.push_back(Line);
	}
	return Lines;
}

void AZ1WorldActor::BuildRoads()
{
	Roads = z1::roads::Build(RoadLines(), GameState()->Rules());

	const int32 PerSide = z1::MAP_N / 64;
	ChunkRoads.SetNum(PerSide * PerSide);
	for (int32 I = 0; I < static_cast<int32>(Roads.size()); ++I)
	{
		const z1::roads::Quad& Q = Roads[I];
		const int32 X = FMath::Clamp(FMath::FloorToInt(((Q.X[0] + Q.X[3]) * 0.5 + z1::MAP_HALF) / 64.0), 0, PerSide - 1);
		const int32 Z = FMath::Clamp(FMath::FloorToInt(((Q.Z[0] + Q.Z[3]) * 0.5 + z1::MAP_HALF) / 64.0), 0, PerSide - 1);
		ChunkRoads[Z * PerSide + X].Add(I);
	}
}

void AZ1WorldActor::InitGround()
{
	const int32 PerSide = z1::MAP_N / ChunkCells, TilesPerSide = z1::MAP_N / TileCells;
	Chunks.SetNum(PerSide * PerSide);
	ChunkNear.Init(0, PerSide * PerSide);
	Tiles.SetNum(TilesPerSide * TilesPerSide);
	TileShown.Init(1, TilesPerSide * TilesPerSide);
	for (int32 T = 0; T < Tiles.Num(); ++T)
	{
		TArray<int32> Pieces;
		for (int32 J = 0; J < ChunksPerTile; ++J)
		{
			for (int32 I = 0; I < ChunksPerTile; ++I)
			{
				Pieces.Append(ChunkRoads[((T / TilesPerSide) * ChunksPerTile + J) * PerSide + (T % TilesPerSide) * ChunksPerTile + I]);
			}
		}
		Tiles[T] = NewGround();
		BuildGround(Tiles[T], (T % TilesPerSide) * TileCells, (T / TilesPerSide) * TileCells, TileCells, 8, Pieces);
	}
}

UProceduralMeshComponent* AZ1WorldActor::NewGround()
{
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->RegisterComponent();
	return Mesh;
}

void AZ1WorldActor::StreamGround(const FVector& Viewer)
{
	// after a jump (the start, a spawn, a camera cut) build everything wanted at once, or the ground would be coarse underfoot
	const FVector2D Here(Viewer.X, Viewer.Z);
	const bool bJump = !bStreamed || FVector2D::Distance(Here, LastViewer) > 100.0;
	bStreamed = true;
	LastViewer = Here;
	int32 NewBudget = bJump ? MAX_int32 : 3;
	int32 SharpBudget = bJump ? MAX_int32 : 2;

	const int32 PerSide = z1::MAP_N / ChunkCells, TilesPerSide = z1::MAP_N / TileCells;
	auto Away = [&Here](double X, double Z, double Size)
	{
		const double Dx = FMath::Max3(X - Here.X, Here.X - (X + Size), 0.0), Dz = FMath::Max3(Z - Here.Y, Here.Y - (Z + Size), 0.0);
		return FMath::Sqrt(Dx * Dx + Dz * Dz);
	};

	for (int32 T = 0; T < Tiles.Num(); ++T)
	{
		const double Tx = (T % TilesPerSide) * TileCells - z1::MAP_HALF, Tz = (T / TilesPerSide) * TileCells - z1::MAP_HALF;
		const bool bFar = Away(Tx, Tz, TileCells) > (TileShown[T] ? TileIn : TileOut);
		bool bReadyToShow = true;
		for (int32 J = 0; J < ChunksPerTile && !bFar; ++J)
		{
			for (int32 I = 0; I < ChunksPerTile; ++I)
			{
				const int32 Index = ((T / TilesPerSide) * ChunksPerTile + J) * PerSide + (T % TilesPerSide) * ChunksPerTile + I;
				const double Cx = (Index % PerSide) * ChunkCells + ChunkCells / 2 - z1::MAP_HALF, Cz = (Index / PerSide) * ChunkCells + ChunkCells / 2 - z1::MAP_HALF;
				const bool bNear = FVector2D::Distance(FVector2D(Cx, Cz), Here) < (ChunkNear[Index] ? SharpOut : SharpIn);
				if (!Chunks[Index])
				{
					if (NewBudget <= 0) { bReadyToShow = false; continue; }
					--NewBudget;
					BuildChunk(Index, bNear);
					Chunks[Index]->SetVisibility(!TileShown[T]);
				}
				else if (bNear != (ChunkNear[Index] != 0) && SharpBudget > 0)
				{
					--SharpBudget;
					BuildChunk(Index, bNear);
				}
			}
		}
		const bool bShow = bFar || (TileShown[T] && !bReadyToShow);
		if (bShow == (TileShown[T] != 0)) continue;
		TileShown[T] = bShow ? 1 : 0;
		Tiles[T]->SetVisibility(bShow);
		for (int32 J = 0; J < ChunksPerTile; ++J)
		{
			for (int32 I = 0; I < ChunksPerTile; ++I)
			{
				const int32 Index = ((T / TilesPerSide) * ChunksPerTile + J) * PerSide + (T % TilesPerSide) * ChunksPerTile + I;
				if (Chunks[Index]) Chunks[Index]->SetVisibility(!bShow);
			}
		}
	}
}

void AZ1WorldActor::BuildChunk(int32 Index, bool bNear)
{
	const int32 PerSide = z1::MAP_N / ChunkCells;
	if (!Chunks[Index]) Chunks[Index] = NewGround();
	ChunkNear[Index] = bNear ? 1 : 0;
	Chunks[Index]->SetCastShadow(bNear);  // far hills' shadows are not worth a second pass over them
	BuildGround(Chunks[Index], (Index % PerSide) * ChunkCells, (Index / PerSide) * ChunkCells, ChunkCells, bNear ? 1 : 4, ChunkRoads[Index]);
}

void AZ1WorldActor::BuildGround(UProceduralMeshComponent* Mesh, int32 X0, int32 Z0, int32 Cells, int32 Step, const TArray<int32>& Pieces)
{
	const UZ1GameSubsystem* Game = GameState();
	const z1::World& Rules = GameState()->Rules();
	const FZ1WorldData& Data = Game->Data();
	const int32 Quads = Cells / Step;
	const bool bNear = Step == 1;
	Mesh->ClearAllMeshSections();

	FSection Sections[GroundCount];

	// neighbouring squares of one kind share their corners, which is about a third of the vertices
	const int32 Side = Quads + 1;
	TArray<int32> Shared;
	Shared.Init(INDEX_NONE, Side * Side * GroundCount);
	auto Vertex = [&](FSection& Section, int32 Kind, int32 Cx, int32 Cz)
	{
		int32& Known = Shared[Kind * Side * Side + (Cz - Z0) / Step * Side + (Cx - X0) / Step];
		if (Known != INDEX_NONE) return Known;
		const double H = Rules.CellHeight(Cx, Cz);
		Section.Normals.Add(GroundNormal(Rules, Cx, Cz));
		Section.UVs.Add(FVector2D(Cx / 4.0, Cz / 4.0));
		Known = Section.Vertices.Add(Z1Coords::ToUE(Cx - z1::MAP_HALF, H, Cz - z1::MAP_HALF));
		return Known;
	};

	for (int32 J = 0; J < Quads; ++J)
	{
		for (int32 I = 0; I < Quads; ++I)
		{
			const int32 Cx = X0 + I * Step, Cz = Z0 + J * Step;
			const int32 Mx = Cx + Step / 2, Mz = Cz + Step / 2;
			const double H = Rules.CellHeight(Cx + Step * 0.5, Cz + Step * 0.5);
			const uint8 Surface = Data.Surface[Mz * z1::MAP_N + Mx];
			// the ribbons draw the roads; the cells under them would show as a sawtooth round their edges
			const bool bRibbons = Data.Roads.Num() > 0;
			EGround Kind = Grass;
			if (Surface == 4 || (Surface == 1 && bRibbons)) Kind = Pavement;
			else if (!bRibbons && (Surface == 1 || Surface == 2)) Kind = Asphalt;
			else if (!bRibbons && Surface == 3) Kind = Dirt;
			else if (H < z1::WATER_Y + 0.6) Kind = Sand;
			else
			{
				const double Gx = Rules.CellHeight(Mx + 2, Mz) - Rules.CellHeight(Mx - 2, Mz);
				const double Gz = Rules.CellHeight(Mx, Mz + 2) - Rules.CellHeight(Mx, Mz - 2);
				// steepness, with the bands' edges roughened so they are not contour lines
				const double Steep = FMath::Sqrt(Gx * Gx + Gz * Gz) / 4.0 + (z1::roads::Noise(Mx / 6.0, Mz / 6.0) - 0.5) * 0.25;
				if (Steep > 0.75) Kind = Rock;
				else if (Steep > 0.55) Kind = Scree;
				else if (Steep > 0.3 || z1::roads::Noise(Mx / 23.0, Mz / 23.0) > 0.68) Kind = DryGrass;
			}
			FSection& Section = Sections[Kind];
			const int32 V00 = Vertex(Section, Kind, Cx, Cz);
			const int32 V10 = Vertex(Section, Kind, Cx + Step, Cz);
			const int32 V01 = Vertex(Section, Kind, Cx, Cz + Step);
			const int32 V11 = Vertex(Section, Kind, Cx + Step, Cz + Step);
			Section.Triangles.Append({V00, V01, V10, V10, V01, V11});

			if (bNear) continue;
			// the skirt: a strip hanging from each outer edge, seen from both sides
			auto Skirt = [&Section](int32 A, int32 B)
			{
				const FVector Down(0.0, 0.0, -SkirtDrop * Z1Coords::CM);
				const FVector Pa = Section.Vertices[A] + Down, Pb = Section.Vertices[B] + Down, Na = Section.Normals[A], Nb = Section.Normals[B];
				const FVector2D Ua = Section.UVs[A], Ub = Section.UVs[B];
				const int32 La = Section.Vertices.Add(Pa), Lb = Section.Vertices.Add(Pb);
				Section.Normals.Add(Na); Section.Normals.Add(Nb);
				Section.UVs.Add(Ua); Section.UVs.Add(Ub);
				Section.Triangles.Append({A, B, La, La, B, Lb, A, La, B, B, La, Lb});
			};
			if (J == 0) Skirt(V00, V10);
			if (J == Quads - 1) Skirt(V01, V11);
			if (I == 0) Skirt(V00, V01);
			if (I == Quads - 1) Skirt(V10, V11);
		}
	}

	const TArray<FLinearColor> NoColors;
	const TArray<FProcMeshTangent> NoTangents;
	int32 Out = 0;
	for (int32 Kind = 0; Kind < GroundCount; ++Kind)
	{
		const FSection& Section = Sections[Kind];
		if (Section.Triangles.Num() == 0) continue;
		Mesh->CreateMeshSection_LinearColor(Out, Section.Vertices, Section.Triangles, Section.Normals, Section.UVs, NoColors, NoTangents, false);
		Mesh->SetMaterial(Out, Z1Art::Color(Mesh, GroundColor[Kind]));
		++Out;
	}

	FSection Painted[static_cast<int32>(z1::roads::Paint::Count)];
	for (const int32 RoadIndex : Pieces)
	{
		const z1::roads::Quad& Q = Roads[RoadIndex];
		if (!bNear && !Q.bFar) continue;
		FSection& Section = Painted[static_cast<int32>(Q.Colour)];
		int32 Corner[4];
		for (int32 I = 0; I < 4; ++I)
		{
			const double Cx = Q.X[I] + z1::MAP_HALF, Cz = Q.Z[I] + z1::MAP_HALF;
			// distant ground is coarser and seen at a shallow angle: lift the ribbons clear of it
			const double Y = z1::roads::GroundY(Rules, Q.X[I], Q.Z[I], Step) + Q.Lift + (bNear ? 0.0 : Step >= 8 ? 0.35 : 0.12);
			Section.Normals.Add(GroundNormal(Rules, Cx, Cz));
			Section.UVs.Add(FVector2D(Cx / 4.0, Cz / 4.0));
			Corner[I] = Section.Vertices.Add(Z1Coords::ToUE(Q.X[I], Y, Q.Z[I]));
		}
		Section.Triangles.Append({Corner[0], Corner[1], Corner[2], Corner[2], Corner[1], Corner[3]});
	}
	for (int32 Colour = 0; Colour < static_cast<int32>(z1::roads::Paint::Count); ++Colour)
	{
		const FSection& Section = Painted[Colour];
		if (Section.Triangles.Num() == 0) continue;
		Mesh->CreateMeshSection_LinearColor(Out, Section.Vertices, Section.Triangles, Section.Normals, Section.UVs, NoColors, NoTangents, false);
		Mesh->SetMaterial(Out, Z1Art::Color(Mesh, PaintColor[Colour]));
		++Out;
	}
}
