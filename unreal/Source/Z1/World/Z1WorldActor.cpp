// Water, rocks, props and fences. Terrain and roads are in Z1Terrain.cpp, buildings in Z1Buildings.cpp, sky and trees in Graphics/.
#include "World/Z1WorldActor.h"
#include "Art/Z1ModelArt.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"

namespace
{
	const FLinearColor Stone(0.16f, 0.15f, 0.14f);
	const FLinearColor Metal(0.09f, 0.095f, 0.1f);
	const FLinearColor Red(0.25f, 0.02f, 0.01f);
	const FLinearColor Sack(0.012f, 0.012f, 0.014f);
	const FLinearColor Concrete(0.3f, 0.29f, 0.27f);
	const FLinearColor Water(0.01f, 0.05f, 0.09f);
}

void AZ1WorldActor::InitModule(UZ1GameSubsystem& Game)
{
	if (!Game.IsWorldLoaded()) return;
	const z1::World& Rules = Game.Rules();

	const int32 ChunkCount = FMath::Square(z1::MAP_N / 64);
	Chunks.SetNum(ChunkCount);
	ChunkNear.Init(0, ChunkCount);
	BuildRoads();
	for (int32 I = 0; I < ChunkCount; ++I) BuildChunk(I, false);

	BuildWater();
	BuildRocksAndProps();
	BuildFences();
	BuildingViews.SetNum(static_cast<int32>(Rules.Buildings.size()));
	for (int32 I = 0; I < BuildingViews.Num(); ++I) BuildBuilding(I, false);

	Game.OnWorldReset.AddUObject(this, &AZ1WorldActor::HandleReset);
	Game.OnEdgeChanged.AddUObject(this, &AZ1WorldActor::HandleEdge);
	bReady = true;
}

void AZ1WorldActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UZ1GameSubsystem* Game = GameState();
	if (!bReady || !Game) return;
	const FVector Viewer = Game->ViewerGamePos();

	// sharpen the ground around the viewer, a couple of chunks a frame
	const int32 PerSide = z1::MAP_N / 64;
	int32 Budget = 2;
	for (int32 I = 0; I < Chunks.Num() && Budget > 0; ++I)
	{
		const double Cx = (I % PerSide) * 64 + 32 - z1::MAP_HALF, Cz = (I / PerSide) * 64 + 32 - z1::MAP_HALF;
		const double Distance = FMath::Sqrt(FMath::Square(Cx - Viewer.X) + FMath::Square(Cz - Viewer.Z));
		const bool bWant = ChunkNear[I] ? Distance < 200.0 : Distance < 160.0;
		if (bWant != (ChunkNear[I] != 0)) { BuildChunk(I, bWant); --Budget; }
	}

	// interiors only for buildings close by; one rebuild a frame unless a door or window changed
	const z1::World& Rules = Game->Rules();
	for (const int32 Index : DirtyBuildings) BuildBuilding(Index, BuildingViews[Index].bDetail);
	DirtyBuildings.Reset();
	for (int32 I = 0; I < BuildingViews.Num(); ++I)
	{
		const z1::Building& B = Rules.Buildings[I];
		const double Cx = B.Cx + B.W * 0.5 - z1::MAP_HALF, Cz = B.Cz + B.D * 0.5 - z1::MAP_HALF;
		const double Distance = FMath::Sqrt(FMath::Square(Cx - Viewer.X) + FMath::Square(Cz - Viewer.Z)) - FMath::Max(B.W, B.D) * 0.5;
		// City/ paints a room behind each pane of its own buildings until the viewer is about 24 m away
		const bool bWant = Distance < (BuildingViews[I].bDetail ? (B.OwnShell ? 44.0 : 90.0) : (B.OwnShell ? 34.0 : 70.0));
		const int32 Here = FMath::Clamp(FMath::FloorToInt32((Viewer.Y - B.BaseY + 0.3) / z1::FLOOR_H), 0, B.Floors - 1);
		const bool bClimbed = bWant && FMath::Abs(Here - BuildingViews[I].Storey) > 1;
		if (bWant && (bClimbed || !BuildingViews[I].bDetail)) BuildingViews[I].Storey = Here;
		if (bWant != BuildingViews[I].bDetail || bClimbed) { BuildBuilding(I, bWant); break; }
	}
}

void AZ1WorldActor::HandleReset()
{
	for (int32 I = 0; I < BuildingViews.Num(); ++I) DirtyBuildings.Add(I);
}

void AZ1WorldActor::HandleEdge(int32 Node, int32 Dir)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game) return;
	const z1::World& Rules = Game->Rules();
	if (Node < 0 || Node >= Rules.NodeCount) return;
	// the edge may be a building's outer wall seen from the street: look at both sides
	const int32 Other = Rules.Neighbor(Node, Dir);
	if (Rules.BOf[Node] >= 0) DirtyBuildings.Add(Rules.BOf[Node]);
	if (Other >= 0 && Rules.BOf[Other] >= 0) DirtyBuildings.Add(Rules.BOf[Other]);
}

void AZ1WorldActor::BuildWater()
{
	UStaticMeshComponent* Surface = Z1Art::Part(this, Z1Art::Plane(), Water);
	Surface->SetCastShadow(false);
	Surface->SetWorldTransform(FTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, z1::WATER_Y * Z1Coords::CM - 5.0), FVector(z1::MAP_N, z1::MAP_N, 1.0)));
}

void AZ1WorldActor::BuildRocksAndProps()
{
	const FZ1WorldData& Data = GameState()->Data();
	UInstancedStaticMeshComponent* Rocks = Z1Art::Instances(this, Z1Art::Sphere(), Stone, true);
	for (const FZ1Rock& Rock : Data.Rocks)
	{
		Rocks->AddInstance(Z1Art::Box(Rock.Pos + FVector(0.0, 0.25 * Rock.Scale, 0.0), FVector(1.6, 1.0, 1.3) * Rock.Scale, Z1Coords::YawToUE(Rock.Rot)), true);
	}

	UInstancedStaticMeshComponent* Poles = Z1Art::Instances(this, Z1Art::Cylinder(), Metal, true);
	UInstancedStaticMeshComponent* Hydrants = Z1Art::Instances(this, Z1Art::Cylinder(), Red, true);
	UInstancedStaticMeshComponent* Bags = Z1Art::Instances(this, Z1Art::Sphere(), Sack, true);
	UInstancedStaticMeshComponent* Blocks = Z1Art::Instances(this, Z1Art::Cube(), Concrete, true);
	TMap<FString, UInstancedStaticMeshComponent*> Scanned;  // real models, by prop name, when imported
	for (const FZ1Prop& Prop : Data.Props)
	{
		if (GameState()->Rules().Dressed(Prop.Pos.X + z1::MAP_HALF, Prop.Pos.Z + z1::MAP_HALF)) continue;  // City/
		if (Prop.Model == TEXT("_")) continue;  // the rest of a big thing's footprint: it only blocks
		const double Yaw = Z1Coords::YawToUE(Prop.Rot);
		if (!Scanned.Contains(Prop.Model))
		{
			UStaticMesh* Mesh = Z1Models3D::Find(TEXT("Props"), Prop.Model);
			Scanned.Add(Prop.Model, Mesh ? Z1Models3D::Instances(this, Mesh, true) : nullptr);
		}
		if (UInstancedStaticMeshComponent* Real = Scanned[Prop.Model])
		{
			Real->AddInstance(FTransform(FRotator(0.0, Yaw, 0.0), Z1Coords::ToUE(Prop.Pos)), true);
			continue;
		}
		auto Put = [&Prop, Yaw](UInstancedStaticMeshComponent* Component, const FVector& Size)
		{
			Component->AddInstance(Z1Art::Box(Prop.Pos + FVector(0.0, Size.Y * 0.5, 0.0), Size, Yaw), true);
		};
		if (Prop.Model == TEXT("street_lamp")) Put(Poles, FVector(0.18, 6.0, 0.18));
		else if (Prop.Model == TEXT("hydrant")) Put(Hydrants, FVector(0.35, 0.75, 0.35));
		else if (Prop.Model == TEXT("trash_can")) Put(Poles, FVector(0.6, 1.0, 0.6));
		else if (Prop.Model == TEXT("trashbag")) Put(Bags, FVector(0.7, 0.5, 0.7));
		// Box sizes are (side to side, up, front to back) for a model facing +z; in Unreal that model faces +X
		else if (Prop.Model == TEXT("road_barrier")) Put(Blocks, FVector(0.5, 1.0, 2.4));
		else Put(Blocks, FVector(0.8, 1.2, 0.8));
	}
}

void AZ1WorldActor::BuildFences()
{
	const z1::World& Rules = GameState()->Rules();
	if (Rules.OwnFences) return;
	UInstancedStaticMeshComponent* Fence = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.14f, 0.09f, 0.05f), true);
	// every edge is stored on both sides, so sides 0 (-z) and 3 (-x) of each ground cell see each fence once
	for (int32 Node = 0; Node < z1::MAP_N * z1::MAP_N; ++Node)
	{
		if (Rules.BOf[Node] >= 0) continue;
		for (const int32 Dir : {0, 3})
		{
			if (Rules.EdgeKind(Node, Dir) != z1::Edge::FENCE) continue;
			const double X = Rules.WorldX(Node) + z1::DIR_X[Dir] * 0.5, Z = Rules.WorldZ(Node) + z1::DIR_Z[Dir] * 0.5;
			const FVector Size = Dir == 0 ? FVector(1.0, 2.6, 0.2) : FVector(0.2, 2.6, 1.0);
			Fence->AddInstance(Z1Art::Box(FVector(X, Rules.HeightAt(X, Z) + 1.3, Z), Size), true);
		}
	}
}
