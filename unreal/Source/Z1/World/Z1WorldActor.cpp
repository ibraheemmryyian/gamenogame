// Sky, sun, water, trees, rocks, props and fences. Terrain is in Z1Terrain.cpp, buildings in Z1Buildings.cpp.
#include "World/Z1WorldActor.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"

namespace
{
	const FLinearColor Bark(0.07f, 0.04f, 0.02f);
	const FLinearColor Needle(0.015f, 0.055f, 0.025f);
	const FLinearColor Fir(0.012f, 0.04f, 0.022f);
	const FLinearColor Leaf(0.05f, 0.11f, 0.02f);
	const FLinearColor Stone(0.16f, 0.15f, 0.14f);
	const FLinearColor Metal(0.09f, 0.095f, 0.1f);
	const FLinearColor Red(0.25f, 0.02f, 0.01f);
	const FLinearColor Sack(0.012f, 0.012f, 0.014f);
	const FLinearColor Concrete(0.3f, 0.29f, 0.27f);
	const FLinearColor Water(0.01f, 0.05f, 0.09f);
}

AZ1WorldActor::AZ1WorldActor()
{
	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetAtmosphereSunLight(true);
	Sun->Intensity = 8.0f;

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(RootComponent);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(RootComponent);
	Fog->FogDensity = 0.004f;
	Fog->FogHeightFalloff = 0.05f;
}

void AZ1WorldActor::InitModule(UZ1GameSubsystem& Game)
{
	UpdateSun();
	Game.OnTimeChanged.AddUObject(this, &AZ1WorldActor::UpdateSun);
	if (!Game.IsWorldLoaded()) return;
	const z1::World& Rules = Game.Rules();

	const int32 ChunkCount = FMath::Square(z1::MAP_N / 64);
	Chunks.SetNum(ChunkCount);
	ChunkNear.Init(0, ChunkCount);
	for (int32 I = 0; I < ChunkCount; ++I) BuildChunk(I, false);

	BuildWater();
	BuildTrees();
	BuildRocksAndProps();
	BuildFences();
	BuildingViews.SetNum(static_cast<int32>(Rules.Buildings.size()));
	for (int32 I = 0; I < BuildingViews.Num(); ++I) BuildBuilding(I, false);

	Game.OnWorldReset.AddUObject(this, &AZ1WorldActor::HandleReset);
	Game.OnEdgeChanged.AddUObject(this, &AZ1WorldActor::HandleEdge);
	Game.OnTreeFelled.AddUObject(this, &AZ1WorldActor::HandleTree);
	bReady = true;
}

void AZ1WorldActor::UpdateSun()
{
	const UZ1GameSubsystem* Game = GameState();
	const double Hour = Game ? Game->Hour : 9.0;
	// up at 6, highest at noon, down at 18; a faint moon-like light from above at night
	const double Elevation = FMath::Sin((Hour - 6.0) / 12.0 * UE_DOUBLE_PI) * 62.0;
	const bool bDay = Elevation > 1.0;
	Sun->SetWorldRotation(FRotator(bDay ? -Elevation : -35.0, (Hour - 12.0) * 15.0, 0.0));
	Sun->SetIntensity(bDay ? FMath::Lerp(1.5f, 8.0f, static_cast<float>(FMath::Clamp(Elevation / 30.0, 0.0, 1.0))) : 0.15f);
	Sun->SetLightColor(bDay ? FLinearColor(1.0f, 0.93f, 0.82f) : FLinearColor(0.45f, 0.55f, 0.85f));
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
		const bool bWant = BuildingViews[I].bDetail ? Distance < 90.0 : Distance < 70.0;
		if (bWant != BuildingViews[I].bDetail) { BuildBuilding(I, bWant); break; }
	}
}

void AZ1WorldActor::HandleReset()
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game) return;
	for (int32 I = 0; I < BuildingViews.Num(); ++I) DirtyBuildings.Add(I);
	const z1::World& Rules = Game->Rules();
	for (const TPair<int32, TArray<FTreeInstance>>& Pair : TreeViews)
	{
		const bool bFelled = Rules.Trees[Pair.Key].Felled;
		for (const FTreeInstance& Tree : Pair.Value)
		{
			FTransform Transform = Tree.Transform;
			if (bFelled) Transform.SetScale3D(FVector::ZeroVector);
			Tree.Component->UpdateInstanceTransform(Tree.Index, Transform, true, true, true);
		}
	}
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

void AZ1WorldActor::HandleTree(int32 TreeId)
{
	if (const TArray<FTreeInstance>* Parts = TreeViews.Find(TreeId))
	{
		for (const FTreeInstance& Tree : *Parts)
		{
			FTransform Transform = Tree.Transform;
			Transform.SetScale3D(FVector::ZeroVector);
			Tree.Component->UpdateInstanceTransform(Tree.Index, Transform, true, true, true);
		}
	}
}

void AZ1WorldActor::BuildWater()
{
	UStaticMeshComponent* Surface = Z1Art::Part(this, Z1Art::Plane(), Water);
	Surface->SetCastShadow(false);
	Surface->SetWorldTransform(FTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, z1::WATER_Y * Z1Coords::CM - 5.0), FVector(z1::MAP_N, z1::MAP_N, 1.0)));
}

void AZ1WorldActor::BuildTrees()
{
	const z1::World& Rules = GameState()->Rules();
	UInstancedStaticMeshComponent* Trunks = Z1Art::Instances(this, Z1Art::Cylinder(), Bark, true);
	UInstancedStaticMeshComponent* Pines = Z1Art::Instances(this, Z1Art::Cone(), Needle, true);
	UInstancedStaticMeshComponent* Firs = Z1Art::Instances(this, Z1Art::Cone(), Fir, true);
	UInstancedStaticMeshComponent* Broad = Z1Art::Instances(this, Z1Art::Sphere(), Leaf, true);
	auto Add = [this](int32 Id, UInstancedStaticMeshComponent* Component, const FVector& Centre, const FVector& Size)
	{
		const FTransform Transform = Z1Art::Box(Centre, Size);
		TreeViews.FindOrAdd(Id).Add({Component, Component->AddInstance(Transform, true), Transform});
	};
	for (const z1::Tree& T : Rules.Trees)
	{
		const double S = T.S;
		const bool bDead = T.Kind == 3;
		const double Trunk = (bDead ? 6.0 : 3.6) * S;
		Add(T.Id, Trunks, FVector(T.X, T.Y + Trunk * 0.5 - 0.3, T.Z), FVector(0.42 * S, Trunk, 0.42 * S));
		if (T.Kind == 0) Add(T.Id, Pines, FVector(T.X, T.Y + 6.2 * S, T.Z), FVector(3.6 * S, 7.0 * S, 3.6 * S));
		else if (T.Kind == 1) Add(T.Id, Firs, FVector(T.X, T.Y + 5.4 * S, T.Z), FVector(3.0 * S, 8.4 * S, 3.0 * S));
		else if (T.Kind == 2) Add(T.Id, Broad, FVector(T.X, T.Y + 5.2 * S, T.Z), FVector(5.0 * S, 4.2 * S, 5.0 * S));
	}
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
	for (const FZ1Prop& Prop : Data.Props)
	{
		const double Yaw = Z1Coords::YawToUE(Prop.Rot);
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
