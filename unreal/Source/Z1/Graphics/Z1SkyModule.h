// Sun and moon, sky, fog, clouds, rain, colour grade and quality presets, turned by the server's clock and a weather
// every client works out the same way.
// Console: z1.Weather <auto|clear|cloudy|overcast|fog|rain|storm>, z1.Hour <0..24, -1 = server>, z1.Quality.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Rules/Z1Budget.h"
#include "Rules/Z1Profile.h"
#include "Rules/Z1Sky.h"
#include "Z1SkyModule.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UPointLightComponent;
class UPostProcessComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UVolumetricCloudComponent;

UCLASS()
class Z1_API AZ1SkyModule : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	AZ1SkyModule();
	virtual int32 GetModuleOrder() const override { return 15; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;
	/** z1.Profile (Z1Profiler.cpp): time each part of the picture from where the player stands */
	void StartProfile(const FString& File = FString());
	bool IsProfiling() const { return Profile.Running(); }

private:
	void Apply(const z1::sky::Look& Now, const z1::sky::Conditions& Sky);
	void ApplyQuality(int32 Level);
	void UpdateRain(float DeltaSeconds, const z1::sky::Conditions& Sky, double Night);
	double FloorUnder(double X, double Y) const;
	// Z1Lights.cpp
	void BuildLiving(UZ1GameSubsystem& Game);
	void UpdateLiving(float DeltaSeconds, const z1::sky::Conditions& Sky, const z1::sky::Look& Now);
	void PlaceStreetLights(const FVector& Eye, int32 Count);
	void PlaceRoomLights(int32 Count, int32 Shadows, float Dusk);
	void PlaceLandmarks(const FVector& Eye, int32 Count);
	void Govern(float DeltaSeconds);
	// Z1Profiler.cpp
	void UpdateProfile();
	void RunCommands(const std::vector<std::string>& Commands);
	z1::profile::Run Profile;
	FString ProfileFile;
	int32 SyncBefore = 0;
	float CapBefore = 0.0f;

	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<USkyAtmosphereComponent> Atmosphere;
	UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY() TObjectPtr<UPostProcessComponent> Post;
	UPROPERTY() TObjectPtr<UVolumetricCloudComponent> Clouds;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> RainDrops;
	UPROPERTY() TObjectPtr<UMaterialParameterCollection> WeatherValues;
	UPROPERTY() TObjectPtr<UMaterialInterface> EngineCloud;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> StreetLights;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> RoomLights;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> LandmarkLights;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Stars;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Litter;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CloudShadow;

	TArray<FVector> LampSpots;  // the lamps that still work, UE cm
	TArray<uint8> LampStutters;
	TArray<int32> LitLamps;     // which spot each street light stands at
	TArray<FVector> LandmarkSpots;  // where each marked place's light hangs, UE cm
	TArray<FString> LandmarkKinds;
	TArray<int32> LitLandmarks;     // which spot each landmark light stands at
	TArray<FTransform> Bits;    // the litter
	z1::budget::Governor Governor;
	double LiveSeconds = 0.0, GovernedScale = 0.0;
	float SinceLights = 1.0f;
	bool bShadowed = false, bGovern = true;

	z1::sky::Clock Clock;
	TArray<FTransform> Drops;
	TArray<double> DropFloor;
	double SeenHour = -1.0;
	float SinceApply = 1.0f, SinceQuality = 1.0f;
	float FlashIn = 9.0f, FlashLeft = 0.0f;
	float SetPitch = 0.0f, SetYaw = 0.0f;
	float CloudBottom = 0.0f, CloudHeight = 0.0f;  // km, as last set
	int32 Level = -1;
};
