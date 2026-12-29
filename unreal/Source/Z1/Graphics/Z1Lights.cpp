// What makes night and indoors readable, and the air move: street lamps that still work, a little light in the storey
// you stand in, leaves and grit on the wind, and cloud shadows drifting over the ground. Looks only.
#include "Graphics/Z1SkyModule.h"
#include "Graphics/Z1Graphics.h"
#include "Rules/Z1Budget.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	constexpr double LampReach = 90.0;    // metres
	constexpr double LampHeight = 5.6;
	constexpr double LitterBox = 1500.0;  // cm either side of the eye

	uint32 Mix(uint32 Value)
	{
		Value ^= Value >> 16;
		Value *= 0x85EBCA6Bu;
		Value ^= Value >> 13;
		Value *= 0xC2B2AE35u;
		return Value ^ (Value >> 16);
	}

	UPointLightComponent* NewLamp(AActor* Owner, const FLinearColor& Colour, float Radius)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Owner);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetupAttachment(Owner->GetRootComponent());
		Light->IntensityUnits = ELightUnits::Candelas;
		Light->CastShadows = false;
		Light->AttenuationRadius = Radius;
		Light->RegisterComponent();
		Light->SetLightColor(Colour);
		return Light;
	}
}

void AZ1SkyModule::BuildLiving(UZ1GameSubsystem& Game)
{
	// the city is half dead: a little over half the lamps still work, and a few of those stutter
	const TArray<FZ1Prop>& Props = Game.Data().Props;
	for (int32 I = 0; I < Props.Num(); ++I)
	{
		if (Props[I].Model != TEXT("street_lamp")) continue;
		const uint32 Roll = Mix(static_cast<uint32>(I) + 17u) % 100u;
		if (Roll >= 55u) continue;
		LampSpots.Add(Z1Coords::ToUE(Props[I].Pos + FVector(0.0, LampHeight, 0.0)));
		LampStutters.Add(Roll < 6u ? 1 : 0);
	}

	Litter = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.11f, 0.075f, 0.025f), false, false);
	if (UMaterialInterface* Shadow = Z1Graphics::Generated(TEXT("M_Z1_CloudShadow")))
	{
		CloudShadow = UMaterialInstanceDynamic::Create(Shadow, this);
	}
}

void AZ1SkyModule::UpdateLiving(float DeltaSeconds, const z1::sky::Conditions& Sky, const z1::sky::Look& Now)
{
	UZ1GameSubsystem* Game = GameState();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!Game || !Game->IsWorldLoaded() || !PC || !PC->PlayerCameraManager) return;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const z1::budget::Extras Extras = z1::budget::For(Level);
	LiveSeconds += DeltaSeconds;

	// --- cloud shadows: most when the sky is half covered, none under a clear or a closed one
	if (CloudShadow && Sun)
	{
		const double Broken = FMath::Clamp(1.0 - FMath::Abs(Sky.Cloud - 0.5) / 0.4, 0.0, 1.0);
		const double Strength = Level >= 1 && !Now.Moon ? 0.65 * Broken : 0.0;
		CloudShadow->SetScalarParameterValue(TEXT("Strength"), static_cast<float>(Strength));
		const bool bWant = Strength > 0.02;
		if (bWant != bShadowed)
		{
			bShadowed = bWant;
			Sun->SetLightFunctionMaterial(bWant ? CloudShadow.Get() : nullptr);
		}
	}

	// --- leaves and grit, carried by the wind in dry weather
	const int32 Wanted = Sky.Rain < 0.1 ? Extras.Litter : 0;
	if (Litter && Bits.Num() != Wanted)
	{
		Bits.Reset();
		Litter->ClearInstances();
		FRandomStream Random(11);
		for (int32 I = 0; I < Wanted; ++I)
		{
			const FVector At = Eye + FVector(Random.FRandRange(-LitterBox, LitterBox), Random.FRandRange(-LitterBox, LitterBox), Random.FRandRange(-150.0, 500.0));
			// a few centimetres each: the engine cube is 100 cm
			const FVector Size(Random.FRandRange(0.02f, 0.07f), Random.FRandRange(0.02f, 0.05f), 0.004);
			Bits.Add(FTransform(FRotator::ZeroRotator, At, Size));
			Litter->AddInstance(Bits[I], true);
		}
	}
	if (Litter && Bits.Num() > 0)
	{
		const double Push = 60.0 + 420.0 * Sky.Wind;
		for (int32 I = 0; I < Bits.Num(); ++I)
		{
			const double Phase = I * 1.7 + LiveSeconds * (1.3 + (I % 5) * 0.3);
			FVector At = Bits[I].GetLocation();
			At += FVector(Push * 0.9 + 40.0 * FMath::Sin(Phase), Push * 0.45 + 40.0 * FMath::Cos(Phase * 0.8), 45.0 * FMath::Sin(Phase * 1.9) - 25.0) * DeltaSeconds;
			// wrapped round the eye, so the same pool always surrounds it
			At.X = Eye.X + FMath::Fmod(At.X - Eye.X + 3.0 * LitterBox, 2.0 * LitterBox) - LitterBox;
			At.Y = Eye.Y + FMath::Fmod(At.Y - Eye.Y + 3.0 * LitterBox, 2.0 * LitterBox) - LitterBox;
			if (At.Z < Eye.Z - 200.0) At.Z += 700.0;
			if (At.Z > Eye.Z + 500.0) At.Z -= 700.0;
			Bits[I].SetLocation(At);
			Bits[I].SetRotation(FRotator(Phase * 90.0, Phase * 130.0, Phase * 70.0).Quaternion());
		}
		Litter->BatchUpdateInstancesTransforms(0, Bits, true, true, true);
	}

	// --- lights. Which lamps and rooms are lit is looked at a few times a second; the stutter every frame.
	const float Dusk = static_cast<float>(FMath::Clamp((Now.Night - 0.3) * 2.0, 0.0, 1.0));
	SinceLights += DeltaSeconds;
	if (SinceLights >= 0.3f)
	{
		SinceLights = 0.0f;
		PlaceStreetLights(Eye, Dusk > 0.0f ? Extras.StreetLights : 0);
		PlaceRoomLights(Extras.RoomLights, Dusk);
	}
	for (int32 I = 0; I < LitLamps.Num() && I < StreetLights.Num(); ++I)
	{
		float Power = 100.0f * Dusk;
		if (LampStutters[LitLamps[I]] != 0)
		{
			const double T = LiveSeconds * 9.0 + LitLamps[I];
			if (FMath::Sin(T) * FMath::Sin(T * 2.7) > 0.55) Power *= 0.15f;
		}
		StreetLights[I]->SetIntensity(Power);
	}
}

void AZ1SkyModule::PlaceStreetLights(const FVector& Eye, int32 Count)
{
	TArray<TPair<double, int32>> Near;
	const double Reach = FMath::Square(LampReach * Z1Coords::CM);
	for (int32 I = 0; Count > 0 && I < LampSpots.Num(); ++I)
	{
		const double Away = FVector::DistSquared(LampSpots[I], Eye);
		if (Away < Reach) Near.Add(TPair<double, int32>(Away, I));
	}
	Near.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });

	LitLamps.Reset();
	for (int32 I = 0; I < Near.Num() && I < Count; ++I) LitLamps.Add(Near[I].Value);
	while (StreetLights.Num() < LitLamps.Num()) StreetLights.Add(NewLamp(this, FLinearColor(1.0f, 0.62f, 0.28f), 1800.0f));
	for (int32 I = 0; I < StreetLights.Num(); ++I)
	{
		const bool bOn = I < LitLamps.Num();
		StreetLights[I]->SetVisibility(bOn);
		if (bOn) StreetLights[I]->SetWorldLocation(LampSpots[LitLamps[I]]);
	}
}

void AZ1SkyModule::PlaceRoomLights(int32 Count, float Dusk)
{
	UZ1GameSubsystem* Game = GameState();
	const z1::World& Rules = Game->Rules();
	const FVector Viewer = Game->ViewerGamePos();
	const int32 Inside = Rules.BOf[Rules.GroundCell(Viewer.X, Viewer.Z)];

	TArray<FVector> Spots;
	if (Inside >= 0)
	{
		const z1::Building& B = Rules.Buildings[Inside];
		const double Height = Viewer.Y - B.BaseY;
		if (Height > -0.5 && Height < B.Floors * z1::FLOOR_H)
		{
			const int32 Floor = FMath::Clamp(FMath::FloorToInt32(Height / z1::FLOOR_H), 0, B.Floors - 1);
			const int32 Across = FMath::Max(1, FMath::RoundToInt32(B.W / 6.0)), Along = FMath::Max(1, FMath::RoundToInt32(B.D / 6.0));
			const double Y = B.BaseY + Floor * z1::FLOOR_H + 2.6;
			for (int32 I = 0; I < Across; ++I)
			{
				for (int32 J = 0; J < Along; ++J)
				{
					Spots.Add(FVector(B.Cx - z1::MAP_HALF + B.W * (I + 0.5) / Across, Y, B.Cz - z1::MAP_HALF + B.D * (J + 0.5) / Along));
				}
			}
			Spots.Sort([&Viewer](const FVector& P, const FVector& Q) { return FVector::DistSquared(P, Viewer) < FVector::DistSquared(Q, Viewer); });
		}
	}

	const int32 Lit = FMath::Min(Count, Spots.Num());
	while (RoomLights.Num() < Lit) RoomLights.Add(NewLamp(this, FLinearColor::White, 750.0f));
	for (int32 I = 0; I < RoomLights.Num(); ++I)
	{
		const bool bOn = I < Lit;
		RoomLights[I]->SetVisibility(bOn);
		if (!bOn) continue;
		RoomLights[I]->SetWorldLocation(Z1Coords::ToUE(Spots[I]));
		// daylight spilling in from the windows by day; a weak amber glow after dark
		RoomLights[I]->SetLightColor(FMath::Lerp(FLinearColor(0.85f, 0.9f, 1.0f), FLinearColor(1.0f, 0.55f, 0.22f), Dusk));
		RoomLights[I]->SetIntensity(FMath::Lerp(18.0f, 7.0f, Dusk));
	}
}

void AZ1SkyModule::Govern(float DeltaSeconds)
{
	// the first half minute is loading and shaders being compiled, which says nothing about what the picture costs
	if (!bGovern || LiveSeconds < 30.0) return;
	// the player's own choice, as the settings menu saved it
	float Asked = 0.67f;
	GConfig->GetFloat(TEXT("Z1.Settings"), TEXT("render_scale"), Asked, GGameUserSettingsIni);
	const double Scale = Governor.Step(FApp::GetDeltaTime(), Asked);
	if (FMath::Abs(Scale - GovernedScale) < 0.005) return;
	GovernedScale = Scale;
	if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
	{
		Variable->Set(static_cast<float>(Scale * 100.0), ECVF_SetByGameSetting);
	}
}
