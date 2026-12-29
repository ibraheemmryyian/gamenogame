// The speakers: plays what z1::audio::Mixer decides. Spawns once per level.
//
// Sounds are the web game's own, rendered to Content/Data/audio by tools/unreal-export-audio.mjs and read
// at run time: nothing to import. Without them the game is silent and the log says which command to run.
#pragma once

#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Core/Rules/Z1Protocol.h"
#include "Rules/Z1Mixer.h"
#include "Rules/Z1Soundscape.h"
#include <string>
#include <utility>
#include <vector>
#include "Z1AudioModule.generated.h"

class FJsonObject;
class UAudioComponent;
class USoundAttenuation;

// one variant of a sound: 16-bit mono samples
struct FZ1Sample
{
	TArray<uint8> Pcm;
	int32 Rate = 32000;
	float Seconds() const { return Pcm.Num() / (2.f * Rate); }
};
struct FZ1SampleSet
{
	TArray<TSharedPtr<const FZ1Sample, ESPMode::ThreadSafe>> Samples;
	int32 Last = -1;
};

USTRUCT()
struct FZ1Voice
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UAudioComponent> Component;
	float Weight = 0;
	double StartsAt = 0;    // 0 once playing
	double EndsAt = 0;
};

UCLASS()
class AZ1AudioModule : public AZ1ModuleActor
{
	GENERATED_BODY()

public:
	AZ1AudioModule();
	virtual int32 GetModuleOrder() const override { return 90; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;

	// Call shot/step/impact/use and friends on this; positions are server metres.
	z1::audio::Mixer Mixer;
	// Hour, rain, health and so on, refreshed every frame from the session.
	z1::audio::Environment Environment;

private:
	TSharedPtr<const FZ1Sample, ESPMode::ThreadSafe> Pick(const std::string& Name);
	FZ1SampleSet* Load(const std::string& Name);
	UAudioComponent* Make(const TSharedPtr<const FZ1Sample, ESPMode::ThreadSafe>& Sample, bool bLoop);
	void Place(UAudioComponent* Component, const FVector& At);
	void ReadVolumes();
	void HandleZombies(const z1::ZombieSnapshot& Snapshot);
	void HandleActors(const z1::ActorSnapshot& Snapshot);
	void HandleSwarm(const z1::SwarmFrame& Frame);
	void HandleStruct(const FJsonObject& Struct, bool bHeard);
	void HearShot(const FJsonObject& Message);
	void DrawHeard(const FJsonObject& Message);                  // the hearing view (console: z1.Hearing 1)
	void OwnShot(const std::string& Noise);
	void Impact(const z1::audio::Vec3& Hit, const z1::audio::Vec3& Dir);
	// footsteps, tension, weather: what the web client's slow() works out five times a second
	void Slow();
	std::string SurfaceAt(const z1::audio::Vec3& At) const;
	std::string BuildingAt(const z1::audio::Vec3& At) const;    // "" outdoors
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void HandleLocalSound(const FString& Name, const FVector& GamePos);
	float BusGain(z1::audio::EBus Bus) const;
	void Start(const z1::audio::Cue& Cue);
	void UpdateLoop(const std::string& Key, const std::string& Name, float Volume, bool bPositional, const FVector& At, float LowPassHz);

	TMap<FString, FZ1SampleSet> Bank;
	UPROPERTY() TMap<FString, TObjectPtr<UAudioComponent>> Running;
	UPROPERTY() TObjectPtr<USoundAttenuation> Spatial;
	UPROPERTY() TArray<FZ1Voice> Voices;
	TMap<int32, uint8> Lunging;
	// your own blows, held until the tool gets there: (world seconds, sound)
	std::vector<std::pair<double, z1::audio::ServerSound>> Later;
	z1::audio::Footsteps Dead, People;
	TSet<int32> Unbuilt;                                        // structures still going up
	struct FStirring { double Level = 0; double At = 0; };
	TMap<int32, FStirring> Agitated;                            // by building
	double SlowTimer = 0;
	int32 HearingAsked = 0;                                     // what the server was last told
	double TraceSeconds = 0;                                    // time spent tracing sound this frame
	double ShotAt = -100;
	FVector LastFeet = FVector::ZeroVector;                     // game space
	float OwnSpeed = 0;
	double VolumeTimer = 0;
	float Master = 0.8f, Music = 0.8f, Effects = 1.f, Ambience = 1.f, Interface = 0.5f;
	bool bMuteUnfocused = true;
};
