// Moving water. The map's water is one flat plane; around the viewer a grid with real waves takes its place. The waves
// are moved by M_Z1_Water on the graphics card (its "Waves" value), so this file only lays the grid and keeps it near.
#include "Graphics/Z1DressingModule.h"
#include "Graphics/Z1Graphics.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
	constexpr int32 SeaQuads = 128;
	constexpr double SeaHalf = 12000.0;  // cm: the grid reaches 120 m each way
	constexpr double SeaStill = 8000.0;  // waves fade out from here to the edge

	/** how deep the water is over each point of the terrain: 128 level with it, up for deeper, 32 steps a metre */
	UTexture2D* ShorePicture(const z1::World& Rules)
	{
		UTexture2D* Picture = UTexture2D::CreateTransient(z1::TN, z1::TN, PF_B8G8R8A8);
		if (!Picture) return nullptr;
		Picture->SRGB = false;
		Picture->AddressX = TA_Clamp;
		Picture->AddressY = TA_Clamp;
		FTexture2DMipMap& Mip = Picture->GetPlatformData()->Mips[0];
		FColor* Pixels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
		for (int32 J = 0; J < z1::TN; ++J)
		{
			for (int32 I = 0; I < z1::TN; ++I)
			{
				const double Height = Rules.HeightAt(I * z1::TGRID - z1::MAP_HALF, J * z1::TGRID - z1::MAP_HALF);
				const uint8 Depth = static_cast<uint8>(FMath::Clamp(0.5 - (Height - z1::WATER_Y) / 8.0, 0.0, 1.0) * 255.0);
				Pixels[J * z1::TN + I] = FColor(Depth, Depth, Depth, 255);
			}
		}
		Mip.BulkData.Unlock();
		Picture->UpdateResource();
		return Picture;
	}

	void GiveShore(UMaterialInstanceDynamic* Look, UTexture2D* Picture)
	{
		if (!Look || !Picture) return;
		Look->SetTextureParameterValue(TEXT("Shore"), Picture);
		// UE centimetres to the picture's own 0..1
		Look->SetScalarParameterValue(TEXT("ShoreScale"), static_cast<float>(0.01 / (z1::TGRID * z1::TN)));
		Look->SetScalarParameterValue(TEXT("ShoreShift"), static_cast<float>((static_cast<double>(z1::MAP_HALF) / z1::TGRID + 0.5) / z1::TN));
	}
}

void AZ1DressingModule::BuildSea()
{
	UMaterialInterface* Master = Z1Graphics::Generated(TEXT("M_Z1_Water"));
	UZ1GameSubsystem* Game = GameState();
	if (!Master || !Map || !Game) return;

	// shallows and surf at the water's edge: one texture look-up, so every picture level gets it
	UTexture2D* Shore = ShorePicture(Game->Rules());
	TInlineComponentArray<UStaticMeshComponent*> Found(Map.Get());
	for (UStaticMeshComponent* Component : Found)
	{
		if (Component && Component->GetStaticMesh() == Z1Art::Plane()) GiveShore(Component->CreateDynamicMaterialInstance(0), Shore);
	}
	// Low keeps the flat water
	if (Z1Graphics::Quality() < 1) return;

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
	GiveShore(Look, Shore);
	Sea->SetMaterial(0, Look);

	// the flat plane stays for the far water, sunk below the deepest trough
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
