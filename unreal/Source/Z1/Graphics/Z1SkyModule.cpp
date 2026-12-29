#include "Graphics/Z1SkyModule.h"
#include "Graphics/Z1Graphics.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/World.h"
#include "Math/RandomStream.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"

namespace
{
	TAutoConsoleVariable<FString> CVarZ1Weather(TEXT("z1.Weather"), TEXT("auto"),
		TEXT("auto, clear, cloudy, overcast, fog, rain or storm"));
	TAutoConsoleVariable<float> CVarZ1Hour(TEXT("z1.Hour"), -1.0f,
		TEXT("Time of day to show, 0..24; below 0 follows the server. Looks only."));
	TAutoConsoleVariable<float> CVarZ1Exposure(TEXT("z1.Exposure"), 0.0f,
		TEXT("Added to the exposure, in stops: 1 is twice as bright, -1 half."));
	TAutoConsoleVariable<int32> CVarZ1AutoResolution(TEXT("z1.AutoResolution"), 1,
		TEXT("1: draw at less than the chosen render scale when frames run long. 0: never."));

	constexpr double RainBox = 1400.0;   // cm either side of the eye
	constexpr double RainTop = 900.0;
	constexpr double RainSpeed = 1100.0; // cm a second

	// By is the priority: a game setting loses to anything DefaultEngine.ini sets, without a word on screen
	void SetScalability(const TCHAR* Name, int32 Value, EConsoleVariableFlags By = ECVF_SetByGameSetting)
	{
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name)) Variable->Set(Value, By);
	}
}

AZ1SkyModule::AZ1SkyModule()
{
	// after the camera has moved
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetAtmosphereSunLight(true);
	Sun->Intensity = 8.0f;

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(RootComponent);
	// distance reads by the blue the air adds to it. The map is only 2 km, so lay it on thicker than on Earth.
	// (The engine spells the property this way; set by name, so a corrected spelling does not stop the build.)
	if (FFloatProperty* Depth = FindFProperty<FFloatProperty>(USkyAtmosphereComponent::StaticClass(), TEXT("AerialPespectiveViewDistanceScale")))
	{
		Depth->SetPropertyValue_InContainer(Atmosphere.Get(), 2.5f);
	}

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(RootComponent);
	Fog->FogDensity = 0.006f;
	Fog->FogHeightFalloff = 0.1f;
	// nothing within reach is hazed, and the far hills keep their outline
	Fog->StartDistance = 3000.0f;  // cm
	Fog->FogMaxOpacity = 0.92f;

	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> CloudMaterial(
		TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
	EngineCloud = CloudMaterial.Get();
}

void AZ1SkyModule::InitModule(UZ1GameSubsystem& Game)
{
	Post = NewObject<UPostProcessComponent>(this);
	Post->bUnbound = true;
	Post->Priority = 1.0f;
	Post->SetupAttachment(RootComponent);
	Post->RegisterComponent();

	if (FPackageName::DoesPackageExist(TEXT("/Z1Graphics/Materials/V5/MPC_Z1_Weather")))
	{
		WeatherValues = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Z1Graphics/Materials/V5/MPC_Z1_Weather.MPC_Z1_Weather"));
	}

	// the engine's cloud material: our own blacked out the view
	if (EngineCloud)
	{
		Clouds = NewObject<UVolumetricCloudComponent>(this);
		Clouds->SetupAttachment(RootComponent);
		Clouds->RegisterComponent();
		Clouds->SetMaterial(EngineCloud);
		// height and depth follow the weather: see Apply
	}

	RainDrops = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.35f, 0.4f, 0.45f), false, false);
	if (UMaterialInterface* RainLook = Z1Graphics::Generated(TEXT("M_Z1_Rain"))) RainDrops->SetMaterial(0, RainLook);
	RainDrops->SetVisibility(false);
	BuildLiving(Game);
	// a measurement or a set of pictures is taken at the chosen resolution
	bGovern = !FParse::Param(FCommandLine::Get(), TEXT("z1bench")) && !FParse::Param(FCommandLine::Get(), TEXT("z1shots"));
}

void AZ1SkyModule::ApplyQuality(int32 NewLevel)
{
	Level = NewLevel;
	// shadows, resolution, anti-aliasing and view distance stay with the menu's own settings
	static const int32 Lighting[] = {1, 2, 2, 3};   // below 2 Unreal turns Lumen off
	static const int32 Reflections[] = {1, 1, 1, 3}; // Lumen reflections only on epic: they cost a lot
	static const int32 Effects[] = {1, 2, 2, 3};    // below 2 there is no volumetric fog
	static const int32 Detail[] = {1, 2, 2, 3};
	const int32 L = FMath::Clamp(Level, 0, 3);
	SetScalability(TEXT("sg.GlobalIlluminationQuality"), Lighting[L]);
	SetScalability(TEXT("sg.ReflectionQuality"), Reflections[L]);
	SetScalability(TEXT("sg.EffectsQuality"), Effects[L]);
	SetScalability(TEXT("sg.PostProcessQuality"), Detail[L]);
	SetScalability(TEXT("sg.ShadingQuality"), Detail[L]);
	SetScalability(TEXT("sg.TextureQuality"), Detail[L]);
	SetScalability(TEXT("sg.FoliageQuality"), Detail[L]);
	SetScalability(TEXT("r.VolumetricCloud"), L >= 1 ? 1 : 0);

	if (Fog) Fog->SetVolumetricFog(L >= 1);
	// a coarser grid for the fog in the air costs less and looks the same in haze this thin
	SetScalability(TEXT("r.VolumetricFog.GridPixelSize"), L >= 3 ? 8 : 16);

	// Virtual shadow maps redraw every one of the forest's trees into their pages: too dear below Epic. The older
	// cascades only reach as far as these distances, beyond which the haze covers for missing shadows.
	SetScalability(TEXT("r.Shadow.Virtual.Enable"), L >= 3 ? 1 : 0, ECVF_SetByCode);  // the ini turns it on
	if (Sun)
	{
		static const float ShadowReach[] = {4000.0f, 7000.0f, 11000.0f, 20000.0f};  // cm
		static const int32 Cascades[] = {2, 2, 3, 4};
		Sun->SetDynamicShadowDistanceMovableLight(ShadowReach[L]);
		Sun->SetDynamicShadowCascades(Cascades[L]);
	}
	// samples along each ray through the clouds, the main thing they cost
	if (Clouds) Clouds->SetViewSampleCountScale(L >= 3 ? 1.0f : (L == 2 ? 0.45f : 0.3f));

	// rain: fixed pool, sized by quality
	static const int32 Count[] = {400, 900, 1600, 2400};
	Drops.Reset();
	DropFloor.Reset();
	RainDrops->ClearInstances();
	FRandomStream Random(7);
	for (int32 I = 0; I < Count[L]; ++I)
	{
		const float Box = static_cast<float>(RainBox), Height = static_cast<float>(RainTop);
		const FVector At(Random.FRandRange(-Box, Box), Random.FRandRange(-Box, Box), Random.FRandRange(-Height, Height));
		// a thin streak: the engine cube is 100 cm
		Drops.Add(FTransform(FRotator::ZeroRotator, At, FVector(0.006, 0.006, 0.5)));
		DropFloor.Add(-1.0e9);
		RainDrops->AddInstance(Drops[I], true);
	}
}

void AZ1SkyModule::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Post) return;

	SinceQuality += DeltaSeconds;
	if (SinceQuality >= 1.0f)
	{
		SinceQuality = 0.0f;
		const int32 Wanted = Z1Graphics::Quality();
		if (Wanted != Level) ApplyQuality(Wanted);
	}

	if (Game->Hour != SeenHour)
	{
		SeenHour = Game->Hour;
		Clock.Observe(SeenHour);
	}
	Clock.Advance(DeltaSeconds);

	const float Override = CVarZ1Hour.GetValueOnGameThread();
	const double Hour = Override >= 0.0f ? FMath::Fmod(static_cast<double>(Override), 24.0) : Clock.Hour();
	// the clock may pass midnight a moment before the server says it is a new day
	int32 Day = Game->Day;
	if (Hour < 1.0 && Game->Hour > 23.0) ++Day;
	if (Hour > 23.0 && Game->Hour < 1.0) --Day;

	z1::sky::Conditions Sky = z1::sky::At(Game->Rules().Seed, Day, Hour);
	z1::sky::Weather Forced;
	if (z1::sky::Parse(TCHAR_TO_UTF8(*CVarZ1Weather.GetValueOnGameThread().ToLower()), Forced)) Sky = z1::sky::Preset(Forced);
	const z1::sky::Look Now = z1::sky::Compose(Hour, Sky);

	// lightning now and then in a storm
	if (Sky.Rain > 0.9 && Sky.Wind > 0.9)
	{
		FlashIn -= DeltaSeconds;
		if (FlashIn <= 0.0f)
		{
			FlashIn = FMath::FRandRange(8.0f, 25.0f);
			FlashLeft = 0.15f;
			SinceApply = 1.0f;
		}
	}
	if (FlashLeft > 0.0f)
	{
		FlashLeft -= DeltaSeconds;
		if (FlashLeft <= 0.0f) SinceApply = 1.0f;
	}

	// ten times a second is smooth enough, and leaves shadows cached in between
	SinceApply += DeltaSeconds;
	if (SinceApply >= 0.1f)
	{
		SinceApply = 0.0f;
		Apply(Now, Sky);
	}
	UpdateRain(DeltaSeconds, Sky, Now.Night);
	UpdateLiving(DeltaSeconds, Sky, Now);
	// the resolution must stay put while the picture is being timed
	if (CVarZ1AutoResolution.GetValueOnGameThread() != 0 && !Profile.Running()) Govern(DeltaSeconds);
	UpdateProfile();
}

void AZ1SkyModule::Apply(const z1::sky::Look& Now, const z1::sky::Conditions& Sky)
{
	if (Sun)
	{
		const float Pitch = static_cast<float>(Now.LightPitch), Yaw = static_cast<float>(Now.LightYaw);
		// turning a light redraws every shadow, so only in visible steps
		if (FMath::Abs(Pitch - SetPitch) > 0.7f || FMath::Abs(FMath::FindDeltaAngleDegrees(SetYaw, Yaw)) > 0.7f)
		{
			SetPitch = Pitch;
			SetYaw = Yaw;
			Sun->SetWorldRotation(FRotator(Pitch, Yaw, 0.0f));
		}
		Sun->SetIntensity(static_cast<float>(Now.LightIntensity));
		Sun->SetLightColor(FLinearColor(static_cast<float>(Now.LightColor[0]), static_cast<float>(Now.LightColor[1]), static_cast<float>(Now.LightColor[2])));
		Sun->SetVolumetricScatteringIntensity(static_cast<float>(Now.Volumetric));
		Sun->SetEnableLightShaftBloom(Now.LightShafts > 0.02);
		Sun->SetBloomScale(static_cast<float>(Now.LightShafts));
	}
	if (Atmosphere)
	{
		const float Glow = static_cast<float>(Now.SkyGlow);
		Atmosphere->SetSkyLuminanceFactor(FLinearColor(Glow, Glow, Glow));
		Atmosphere->SetMieScatteringScale(static_cast<float>(Now.MieScale));
	}
	if (SkyLight) SkyLight->SetIntensity(static_cast<float>(Now.SkyLight) + (FlashLeft > 0.0f ? 6.0f : 0.0f));
	if (Fog)
	{
		Fog->SetFogDensity(static_cast<float>(Now.FogDensity));
		Fog->SetFogHeightFalloff(static_cast<float>(Now.FogFalloff));
		Fog->SetFogInscatteringColor(FLinearColor(static_cast<float>(Now.FogColor[0]), static_cast<float>(Now.FogColor[1]), static_cast<float>(Now.FogColor[2])));
		Fog->SetDirectionalInscatteringColor(FLinearColor::Black);
		Fog->SetVolumetricFogScatteringDistribution(0.6f);
	}

	FPostProcessSettings& S = Post->Settings;
	S.bOverride_AutoExposureMinBrightness = true;
	S.AutoExposureMinBrightness = static_cast<float>(Now.ExposureMin);
	S.bOverride_AutoExposureMaxBrightness = true;
	S.AutoExposureMaxBrightness = static_cast<float>(Now.ExposureMax);
	S.bOverride_AutoExposureBias = true;
	S.AutoExposureBias = static_cast<float>(Now.ExposureBias) + CVarZ1Exposure.GetValueOnGameThread();
	S.bOverride_FilmToe = true;
	S.FilmToe = static_cast<float>(Now.FilmToe);
	S.bOverride_WhiteTemp = true;
	S.WhiteTemp = static_cast<float>(Now.WhiteTemp);
	S.bOverride_ColorSaturation = true;
	S.ColorSaturation = FVector4(1.0, 1.0, 1.0, Now.Saturation);
	S.bOverride_ColorContrast = true;
	S.ColorContrast = FVector4(1.0, 1.0, 1.0, Now.Contrast);
	S.bOverride_ColorGainHighlights = true;
	S.ColorGainHighlights = FVector4(Now.HighlightTint[0], Now.HighlightTint[1], Now.HighlightTint[2], 1.0);
	S.bOverride_ColorGainShadows = true;
	S.ColorGainShadows = FVector4(Now.ShadowTint[0], Now.ShadowTint[1], Now.ShadowTint[2], 1.0);
	S.bOverride_VignetteIntensity = true;
	S.VignetteIntensity = 0.25f;
	S.bOverride_FilmGrainIntensity = true;
	S.FilmGrainIntensity = 0.08f * static_cast<float>(Now.Night);
	S.bOverride_BloomIntensity = true;
	S.BloomIntensity = 0.55f;
	// a little, and never long smears; the menu's "Motion blur" turns it off altogether (r.MotionBlurQuality)
	S.bOverride_MotionBlurAmount = true;
	S.MotionBlurAmount = 0.3f;
	S.bOverride_MotionBlurMax = true;
	S.MotionBlurMax = 2.0f;  // of the screen's width, in percent
	S.bOverride_AmbientOcclusionIntensity = true;
	S.AmbientOcclusionIntensity = 0.7f;
	S.bOverride_LumenSceneLightingQuality = true;
	S.LumenSceneLightingQuality = Level >= 3 ? 2.0f : 1.0f;
	S.bOverride_LumenFinalGatherQuality = true;
	S.LumenFinalGatherQuality = Level >= 3 ? 2.0f : 1.0f;

	// The engine's cloud material can't thin out, so the weather changes the layer's height and depth instead.
	// Volumetric clouds are the dearest thing in the sky: none on Low, and on Medium only when it is clouding over.
	if (Clouds)
	{
		Clouds->SetVisibility(Level >= 2 || (Level == 1 && Sky.Cloud > 0.35));
		// in steps: a new height makes the engine redraw the clouds from nothing
		const float Bottom = 0.25f * FMath::RoundToFloat(static_cast<float>(Now.CloudBottomKm) * 4.0f);
		const float Height = 0.25f * FMath::RoundToFloat(static_cast<float>(Now.CloudHeightKm) * 4.0f);
		if (Bottom != CloudBottom || Height != CloudHeight)
		{
			CloudBottom = Bottom;
			CloudHeight = Height;
			Clouds->SetLayerBottomAltitude(Bottom);
			Clouds->SetLayerHeight(FMath::Max(0.5f, Height));
		}
	}

	if (WeatherValues)
	{
		UKismetMaterialLibrary::SetScalarParameterValue(this, WeatherValues, TEXT("Wetness"), static_cast<float>(Sky.Wet));
		UKismetMaterialLibrary::SetScalarParameterValue(this, WeatherValues, TEXT("Wind"), static_cast<float>(Sky.Wind));
		UKismetMaterialLibrary::SetScalarParameterValue(this, WeatherValues, TEXT("CloudCover"), static_cast<float>(Sky.Cloud));
		UKismetMaterialLibrary::SetScalarParameterValue(this, WeatherValues, TEXT("Night"), static_cast<float>(Now.Night));
	}
}

double AZ1SkyModule::FloorUnder(double X, double Y) const
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->IsWorldLoaded()) return 0.0;
	const z1::World& Rules = Game->Rules();
	const double Gx = X / Z1Coords::CM, Gz = Y / Z1Coords::CM;
	const int32 Cell = Rules.GroundCell(Gx, Gz);
	// rain stops at roofs, so indoors stays dry
	const int32 Inside = Rules.BOf[Cell];
	if (Inside >= 0)
	{
		const z1::Building& B = Rules.Buildings[Inside];
		return (B.BaseY + B.Floors * z1::FLOOR_H) * Z1Coords::CM;
	}
	return FMath::Max(Rules.HeightAt(Gx, Gz), z1::WATER_Y) * Z1Coords::CM;
}

void AZ1SkyModule::UpdateRain(float DeltaSeconds, const z1::sky::Conditions& Sky, double Night)
{
	const bool bRaining = Sky.Rain > 0.03 && Drops.Num() > 0;
	RainDrops->SetVisibility(bRaining);
	if (!bRaining) return;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) return;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();

	const double Fall = RainSpeed * DeltaSeconds;
	const FVector Drift(180.0 * Sky.Wind * DeltaSeconds, 90.0 * Sky.Wind * DeltaSeconds, -Fall);
	const FRotator Tilt(static_cast<float>(-9.0 * Sky.Wind), 0.0f, static_cast<float>(5.0 * Sky.Wind));
	const int32 Active = FMath::Clamp(static_cast<int32>(Drops.Num() * Sky.Rain), 0, Drops.Num());
	TArray<FTransform> Shown;
	Shown.Reserve(Drops.Num());
	for (int32 I = 0; I < Drops.Num(); ++I)
	{
		FVector At = Drops[I].GetLocation() + Drift;
		// keep the pool around the eye
		bool bMoved = DropFloor[I] < -1.0e8;
		if (At.X < Eye.X - RainBox || At.X > Eye.X + RainBox) { At.X = Eye.X + FMath::FRandRange(-RainBox, RainBox); bMoved = true; }
		if (At.Y < Eye.Y - RainBox || At.Y > Eye.Y + RainBox) { At.Y = Eye.Y + FMath::FRandRange(-RainBox, RainBox); bMoved = true; }
		if (At.Z < Eye.Z - RainTop || At.Z > Eye.Z + RainTop || (!bMoved && At.Z < DropFloor[I]))
		{
			At.Z = Eye.Z + FMath::FRandRange(RainTop * 0.3, RainTop);
			At.X = Eye.X + FMath::FRandRange(-RainBox, RainBox);
			At.Y = Eye.Y + FMath::FRandRange(-RainBox, RainBox);
			bMoved = true;
		}
		if (bMoved) DropFloor[I] = FloorUnder(At.X, At.Y);
		Drops[I].SetLocation(At);
		FTransform Draw = Drops[I];
		Draw.SetRotation(Tilt.Quaternion());
		if (I >= Active || At.Z < DropFloor[I]) Draw.SetScale3D(FVector::ZeroVector);
		Shown.Add(Draw);
	}
	RainDrops->BatchUpdateInstancesTransforms(0, Shown, true, true, true);
}
