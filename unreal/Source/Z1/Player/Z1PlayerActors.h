// Other players and NPCs from the server's snapshots, drawn 120 ms behind and smoothed, as placeholders.
// Also hands the pawn every body its shots and blows can land on, people and zombies alike.
#pragma once
#include "CoreMinimal.h"
#include "Art/Z1CharacterArt.h"
#include "Core/Z1ModuleActor.h"
#include "Z1Protocol.h"
#include "Rules/Z1Aim.h"
#include "Z1PlayerActors.generated.h"

class USceneComponent;
class USpotLightComponent;
class UZ1HeldItemComponent;

USTRUCT()
struct FZ1PersonView
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<UZ1HeldItemComponent> Held;
	UPROPERTY() FZ1CharacterBody Body;  // the imported survivor, in place of the placeholder shapes
	float Phase = 0.f;
	/** their flashlight, made the first time they switch it on */
	UPROPERTY() TObjectPtr<USpotLightComponent> Torch;
};

UCLASS()
class AZ1PlayerActors : public AZ1ModuleActor
{
	GENERATED_BODY()

public:
	virtual int32 GetModuleOrder() const override { return 60; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FSample { double Time; z1::ActorRec Rec; };

	UPROPERTY() TMap<int32, FZ1PersonView> People;
	UPROPERTY() TArray<FZ1CharacterArt> SurvivorArt;
	TMap<int32, TArray<FSample>> Samples;           // by actor id, oldest first
	TMap<int32, z1::ZombieRec> Zombies;
	double Offset = 0;                              // server time minus ours
	bool bHaveOffset = false;
	bool bProviderSet = false;

	void HandleActors(const z1::ActorSnapshot& Snapshot);
	void HandleZombies(const z1::ZombieSnapshot& Snapshot);
	void HandleMessage(const FString& Type, const TSharedPtr<class FJsonObject>& Message);
	void CollectBodies(std::vector<z1::player::Target>& Out) const;
	FZ1PersonView MakePerson(const z1::ActorRec& Rec);
	void RemovePerson(int32 Id);
	void DrawExtras(FZ1PersonView& View, const FVector& At, double Yaw, double Pitch, uint8 Flags);
};
