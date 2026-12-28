// Moving water. The map's water is one flat plane; around the viewer a grid with real waves takes its place. The waves
// are moved by M_Z1_Water on the graphics card (its "Waves" value), so this file only lays the grid and keeps it near.
#include "Graphics/Z1DressingModule.h"
#include "Graphics/Z1Graphics.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
	constexpr int32 SeaQuads = 128;
	constexpr double SeaHalf = 12000.0;  // cm: the grid reaches 120 m each way
	constexpr double SeaStill = 8000.0;  // waves fade out from here to the edge
}

void AZ1DressingModule::BuildSea()
{
	UMaterialInterface* Master = Z1Graphics::Generated(TEXT("M_Z1_Water"));
	if (!Master || !Map || Z1Graphics::Quality() < 1) return;

	// fine under the viewer, coarse far out
	auto Spread = [](int32 I)
	{
		const double U = 2.0 * I / SeaQuads - 1.0;
		return SeaHalf * (0.35 * U + 0.65 * U * U * U);
	};
	TArray<FVector> Vertices, Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	TArray<int32> Triangles;
	for (int32 J = 0; J <= SeaQuads; ++J)
	{
		for (int32 I = 0; I <= SeaQuads; ++I)
		{
			const double X = Spread(I), Y = Spread(J);
			Vertices.Add(FVector(X, Y, 0.0));
			Normals.Add(FVector::UpVector);
			UVs.Add(FVector2D(X / 400.0, Y / 400.0));
			const float Fade = static_cast<float>(FMath::Clamp((SeaHalf - FMath::Sqrt(X * X + Y * Y)) / (SeaHalf - SeaStill), 0.0, 1.0));
			Colors.Add(FLinearColor(Fade, Fade, Fade, 1.0f));
		}
	}
	for (int32 J = 0; J < SeaQuads; ++J)
	{
		for (int32 I = 0; I < SeaQuads; ++I)
		{
			const int32 V00 = J * (SeaQuads + 1) + I, V10 = V00 + 1, V01 = V00 + SeaQuads + 1, V11 = V01 + 1;
			Triangles.Append({V00, V01, V10, V10, V01, V11});
		}
	}

	Sea = NewObject<UProceduralMeshComponent>(this);
	Sea->SetMobility(EComponentMobility::Movable);
	Sea->SetupAttachment(RootComponent);
	Sea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Sea->SetCastShadow(false);
	Sea->RegisterComponent();
	Sea->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colors, TArray<FProcMeshTangent>(), false);
	UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(Master, this);
	Look->SetScalarParameterValue(TEXT("Waves"), 1.0f);
	Sea->SetMaterial(0, Look);

	// the flat plane stays for the far water, sunk below the deepest trough
	TInlineComponentArray<UStaticMeshComponent*> Found(Map.Get());
	for (UStaticMeshComponent* Component : Found)
	{
		if (Component && Component->GetStaticMesh() == Z1Art::Plane()) Component->AddWorldOffset(FVector(0.0, 0.0, -25.0));
	}
}

void AZ1DressingModule::UpdateSea()
{
	UZ1GameSubsystem* Game = GameState();
	if (!Sea || !Game) return;
	// moved in whole metres, so the vertices don't crawl; the waves themselves are tied to the world
	const FVector Viewer = Game->ViewerGamePos();
	const FVector At(FMath::RoundToDouble(Viewer.X) * Z1Coords::CM, FMath::RoundToDouble(Viewer.Z) * Z1Coords::CM, z1::WATER_Y * Z1Coords::CM - 5.0);
	if (!At.Equals(Sea->GetComponentLocation(), 1.0)) Sea->SetWorldLocation(At);
}
