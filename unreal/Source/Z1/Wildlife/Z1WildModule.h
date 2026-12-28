// Animals, birds, what people left behind, and the small life of a place. The server decides what is where
// (server/game/wildlife.js, happenings.js); the rules for how it moves, looks and sounds are in Rules/.
#pragma once

#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Art/Z1CharacterArt.h"
#include "Rules/Z1Wild.h"
#include "Rules/Z1WildAir.h"
#include "Z1WildModule.generated.h"

class FJsonObject;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
namespace z1 { struct ActorSnapshot; struct ZombieSnapshot; }

/** a carcass, a stain or a scene on the ground */
struct FZ1WildTrace
{
	int32 Id = 0;
	FString Kind;                       // carcass, blood, scene
	FVector Pos = FVector::ZeroVector;  // game space
	double Yaw = 0;
	int32 Which = 0;                    // the animal, or the scene
	double Size = 1;
	int32 Left = 0;
	FString Name;
};

UCLASS()
class AZ1WildModule : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	// after loot: a dropped item in front of a carcass is picked up first
	virtual int32 GetModuleOrder() const override { return 45; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool HandleInteract(bool bPressed) override;
	virtual bool GetPrompt(FZ1Prompt& Out) const override;

private:
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void HandleLocalSound(const FString& Name, const FVector& GamePos);
	void HandleZombies(const z1::ZombieSnapshot& Snapshot);
	void HandleActors(const z1::ActorSnapshot& Snapshot);
	void Forget();
	void AddTrace(const FJsonObject& M);
	void DropTrace(int32 Id);
	const FZ1WildTrace* Looking() const;

	double Now() const;
	double Ground(double X, double Z) const;
	void Demo();

	// drawing: one instanced component for each shape, made the first time something needs it
	struct FBatch { TArray<FTransform> At; };
	UInstancedStaticMeshComponent* Shape(int32 Key);
	void Put(int32 Key, const z1::wild::Axes& At);
	void DrawBeasts(const FVector& Eye);
	void DrawBirds(const FVector& Eye);
	void DrawMotes(const FVector& Me);
	void Flush();
	bool Wear(int32 Id, z1::wild::Beast Kind, int32 Variant, const char* Clip, float Fraction, const FTransform& At);

	void LookAround(const FVector& Me);
	void Listen(const FVector& Me);

	z1::wild::Herd Herd, DemoHerd;
	z1::wild::Flocks Flocks;
	z1::wild::Air Air;
	z1::wild::Place Place;
	TMap<int32, FZ1WildTrace> Traces;
	TMap<int32, FVector2D> Dead, People;         // game x, z
	TSet<int32> Hunting;                         // zombies after somebody
	TMap<int32, FBatch> Batches;

	UPROPERTY() TMap<int32, TObjectPtr<UInstancedStaticMeshComponent>> Shapes;
	UPROPERTY() TMap<int32, TObjectPtr<UStaticMeshComponent>> Scenes;      // by trace
	UPROPERTY() TMap<int32, TObjectPtr<UStaticMesh>> SceneMeshes;          // by kind
	UPROPERTY() TObjectPtr<UMaterialInterface> Look;
	// better animals, when somebody has put them in the project: see OWNER.md
	UPROPERTY() TArray<FZ1CharacterArt> Real;
	UPROPERTY() TMap<int32, FZ1CharacterBody> Bodies;
	int32 RealAt[6][2];
	TSet<int32> Worn;

	int32 WorkId = 0;
	double WorkStart = 0, WorkSeconds = 0, LookTimer = 0, ListenTimer = 0, BuzzTimer = 0, DemoTimer = 0, DemoStart = 0;
	FVector WorkFrom = FVector::ZeroVector;
};
