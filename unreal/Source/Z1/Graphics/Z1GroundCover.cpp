// Grass and undergrowth in square tiles around the viewer: grown when they come into range, dropped behind.
#include "Graphics/Z1DressingModule.h"
#include "Graphics/Z1Graphics.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
	const double GroundReach[] = {16.0, 24.0, 34.0, 55.0};   // metres, by quality
	const double GroundDensity[] = {0.35, 0.55, 0.75, 1.0};
	const FLinearColor GrassTint(0.075f, 0.135f, 0.03f);
}

void AZ1DressingModule::UpdateGround()
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->IsWorldLoaded()) return;

	const int32 Level = FMath::Clamp(Z1Graphics::Quality(), 0, 3);
	if (Level != GroundLevel)
	{
		TArray<FIntPoint> All;
		Tiles.GetKeys(All);
		for (const FIntPoint& Where : All) DropTile(Where);
		GroundLevel = Level;
		if (GrassMaterial)
		{
			if (!GrassLook) GrassLook = UMaterialInstanceDynamic::Create(GrassMaterial, this);
			const double Reach = GroundReach[Level] * Z1Coords::CM;
			GrassLook->SetScalarParameterValue(TEXT("FadeStart"), static_cast<float>(Reach * 0.6));
			GrassLook->SetScalarParameterValue(TEXT("FadeSpan"), static_cast<float>(Reach * 0.35));
		}
	}

	const FVector Viewer = Game->ViewerGamePos();
	const double Range = GroundReach[Level], Tile = z1::scatter::TILE;
	auto DistanceTo = [&Viewer, Tile](const FIntPoint& Where)
	{
		const double Cx = (Where.X + 0.5) * Tile, Cz = (Where.Y + 0.5) * Tile;
		return FMath::Sqrt(FMath::Square(Cx - Viewer.X) + FMath::Square(Cz - Viewer.Z));
	};

	TArray<FIntPoint> Old;
	for (const TPair<FIntPoint, FTile>& Pair : Tiles)
	{
		if (DistanceTo(Pair.Key) > Range + Tile) Old.Add(Pair.Key);
	}
	for (const FIntPoint& Where : Old) DropTile(Where);

	// the nearest missing tiles, two a frame
	const int32 Across = FMath::CeilToInt(static_cast<float>(Range / Tile));
	const FIntPoint Middle(FMath::FloorToInt(static_cast<float>(Viewer.X / Tile)), FMath::FloorToInt(static_cast<float>(Viewer.Z / Tile)));
	for (int32 Built = 0; Built < 2; ++Built)
	{
		FIntPoint Best(0, 0);
		double BestDistance = Range;
		bool bFound = false;
		for (int32 J = -Across; J <= Across; ++J)
		{
			for (int32 I = -Across; I <= Across; ++I)
			{
				const FIntPoint Where(Middle.X + I, Middle.Y + J);
				const double Distance = DistanceTo(Where);
				if (Distance < BestDistance && !Tiles.Contains(Where))
				{
					Best = Where;
					BestDistance = Distance;
					bFound = true;
				}
			}
		}
		if (!bFound) break;
		BuildTile(Best);
	}
}

void AZ1DressingModule::BuildTile(const FIntPoint& Where)
{
	UZ1GameSubsystem* Game = GameState();
	const FZ1WorldData& Data = Game->Data();
	const uint8* Ground = Data.Surface.Num() == z1::MAP_N * z1::MAP_N ? Data.Surface.GetData() : nullptr;
	const std::vector<z1::scatter::Item> Items = z1::scatter::Grow(Game->Rules(), Ground, Where.X, Where.Y, GroundDensity[GroundLevel]);
	FTile& Tile = Tiles.Add(Where);

	z1::scatter::Mesh Blades;
	TMap<int32, TArray<FTransform>> Placed;  // by kind * 16 + variant
	for (const z1::scatter::Item& Item : Items)
	{
		const int32 Kind = static_cast<int32>(Item.What);
		const TArray<TObjectPtr<UStaticMesh>>& Meshes = CoverArt[Kind].Meshes;
		if (Meshes.Num() > 0)
		{
			const int32 Variant = static_cast<int32>(Item.Variant % static_cast<uint32>(Meshes.Num()));
			Placed.FindOrAdd(Kind * 16 + Variant).Add(FTransform(FRotator(0.0, Z1Coords::YawToUE(Item.Yaw), 0.0),
				Z1Coords::ToUE(Item.X, Item.Y, Item.Z), FVector(Item.Scale)));
		}
		else if (Item.What == z1::scatter::Kind::Grass) z1::scatter::Blades(Item, Blades);
		// without art the other kinds are left out: a bare sphere looks worse than nothing
	}

	for (const TPair<int32, TArray<FTransform>>& Pair : Placed)
	{
		const z1::scatter::Kind What = static_cast<z1::scatter::Kind>(Pair.Key / 16);
		// bushes and dead wood cast shadows
		const bool bShadows = What == z1::scatter::Kind::Bush || What == z1::scatter::Kind::Deadfall;
		UInstancedStaticMeshComponent* Component = NewInstances(CoverArt[Pair.Key / 16], Pair.Key % 16, bShadows);
		Component->SetCullDistances(static_cast<int32>(GroundReach[GroundLevel] * 80.0), static_cast<int32>(GroundReach[GroundLevel] * 100.0));
		Component->AddInstances(Pair.Value, false, true, false);
		Tile.Packs.Add(Component);
	}

	if (Blades.Index.empty()) return;
	const int32 Count = Blades.Vertices();
	TArray<FVector> Vertices, Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colours;
	TArray<int32> Triangles;
	Vertices.Reserve(Count);
	Normals.Reserve(Count);
	UVs.Reserve(Count);
	Colours.Reserve(Count);
	for (int32 I = 0; I < Count; ++I)
	{
		Vertices.Add(Z1Coords::ToUE(Blades.Pos[I * 3], Blades.Pos[I * 3 + 1], Blades.Pos[I * 3 + 2]));
		Normals.Add(FVector::UpVector);  // lit like the ground it grows from
		UVs.Add(FVector2D(Blades.UV[I * 2], Blades.UV[I * 2 + 1]));
		const float Shade = Blades.Tint[I];
		Colours.Add(FLinearColor(Shade, Shade, Shade, 1.0f));
	}
	const bool bTwoSided = GrassMaterial != nullptr;
	Triangles.Reserve(static_cast<int32>(Blades.Index.size()) * (bTwoSided ? 1 : 2));
	for (size_t I = 0; I + 2 < Blades.Index.size(); I += 3)
	{
		const int32 A = Blades.Index[I], B = Blades.Index[I + 1], C = Blades.Index[I + 2];
		Triangles.Append({A, B, C});
		// the flat fallback shows one side only, so draw both
		if (!bTwoSided) Triangles.Append({A, C, B});
	}

	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(GroundLevel >= 3);
	Mesh->RegisterComponent();
	const TArray<FProcMeshTangent> NoTangents;
	Mesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colours, NoTangents, false);
	Mesh->SetMaterial(0, GrassLook ? static_cast<UMaterialInterface*>(GrassLook.Get()) : static_cast<UMaterialInterface*>(Z1Art::Color(Mesh, GrassTint)));
	Tile.Grass = Mesh;
}

void AZ1DressingModule::DropTile(const FIntPoint& Where)
{
	if (FTile* Tile = Tiles.Find(Where))
	{
		if (Tile->Grass) Tile->Grass->DestroyComponent();
		for (UInstancedStaticMeshComponent* Component : Tile->Packs)
		{
			if (Component) Component->DestroyComponent();
		}
		Tiles.Remove(Where);
	}
}
