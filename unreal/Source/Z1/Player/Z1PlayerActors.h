// Other players and NPCs from the server's snapshots, drawn 120 ms behind and smoothed, as placeholders.
// Also hands the pawn every body its shots and blows can land on, people and zombies alike.
// What they are doing (their animation byte, their swings, the timber messages) plays as the same gestures as yours.
#pragma once
#include "CoreMinimal.h"
#include "Art/Z1CharacterArt.h"
#include "Core/Z1ModuleActor.h"
#include "Z1Protocol.h"
#include "Rules/Z1Aim.h"
#include "Rules/Z1Gesture.h"
#include "Z1SurvivorPose.h"
#include "Z1PlayerActors.generated.h"

class UZ1BodyComponent;
class USceneComponent;
class USpotLightComponent;
class UZ1HeldItemComponent;

USTRUCT()
struct FZ1PersonView
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UZ1BodyComponent> Root;
	UPROPERTY() TObjectPtr<UZ1HeldItemComponent> Held;
	UPROPERTY() FZ1CharacterBody Body;  // the imported survivor, in place of the placeholder shapes
	UPROPERTY() FZ1PosedBody Posed;     // and the copy of it that a gesture moves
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
	/** what a figure is in the middle of */
	struct FMotion
	{
		z1::player::GesturePlayer Gesture;
		FVector LastPos = FVector::ZeroVector;      // game
		bool bHasPos = false;
		double Speed = 0, Phase = 0, Crouch = 0;
		uint8 LastAnim = 0;
		double ToldAt = -9;                          // when a timber message last said what they did
		double ReloadFor = 0;                        // seconds into the reload they are doing
		double UseFor = 0;                           // seconds they have been busy with their hands
		// somebody on a watchtower ladder: the server moves them in one jump, this is the way there
		double ClimbAt = 0, ClimbFor = 0;
		FVector ClimbFrom = FVector::ZeroVector, ClimbTo = FVector::ZeroVector;
	};

	UPROPERTY() TMap<int32, FZ1PersonView> People;
	UPROPERTY() TArray<FZ1CharacterArt> SurvivorArt;
	TMap<int32, TArray<FSample>> Samples;           // by actor id, oldest first
	TMap<int32, z1::ZombieRec> Zombies;
	TMap<int32, FMotion> Motions;
	TSet<int32> Loaded;                             // who has timber on their shoulder, by actor id
	TMap<int32, int32> Haulers;                  // sled to whoever is pulling it
	TMap<int32, int32> Helpers;                  // carrier to whoever has the other end of their log
	double Offset = 0;                              // server time minus ours
	bool bHaveOffset = false;
	bool bProviderSet = false;

	void HandleActors(const z1::ActorSnapshot& Snapshot);
	void HandleZombies(const z1::ZombieSnapshot& Snapshot);
	void HandleMessage(const FString& Type, const TSharedPtr<class FJsonObject>& Message);
	void CollectBodies(std::vector<z1::player::Target>& Out) const;
	FZ1PersonView MakePerson(const z1::ActorRec& Rec);
	void RemovePerson(int32 Id);
	void HandleTimber(const TSharedPtr<class FJsonObject>& Message);
	/** the figure's gesture for this frame, then its body and hands */
	void Animate(int32 Id, FZ1PersonView& View, const z1::ActorRec& Rec, const FVector& GamePos, double DeltaSeconds);
	void DrawExtras(FZ1PersonView& View, const FVector& At, double Yaw, double Pitch, uint8 Flags);
};
