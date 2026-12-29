// Draws every zombie the server sends, as instances: one draw per part for thousands of bodies.
// The bodies are placeholders built from engine shapes. Each instance also carries six custom data
// floats (Row0, Row1, RowT, PrevRow, PrevWeight, Seed) ready for a vertex-animation material.
#pragma once

#include "CoreMinimal.h"
#include "Art/Z1CharacterArt.h"
#include "Core/Z1ModuleActor.h"
#include "Rules/Z1Gore.h"
#include "Rules/Z1Horde.h"
#include "Rules/Z1Motion.h"
#include <vector>
#include "Z1HordeActor.generated.h"

class FJsonObject;
class UInstancedStaticMeshComponent;

UCLASS()
class AZ1HordeActor : public AZ1ModuleActor
{
	GENERATED_BODY()

public:
	AZ1HordeActor();
	virtual int32 GetModuleOrder() const override { return 50; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;

	// A pretend horde with no server: n bodies shambling, running and attacking in front of the camera.
	// Also the console command z1.HordeDemo <count>, and -hordedemo=<count> on the command line.
	void StartDemo(int32 Count);

	int32 ShownCount() const { return Shown; }

	UPROPERTY(EditAnywhere, Category = "Z1") float LodScale = 1.f;
	UPROPERTY(EditAnywhere, Category = "Z1") int32 CrowdBudget = 6000;
	UPROPERTY(EditAnywhere, Category = "Z1") int32 DemoCount = 0;

private:
	static constexpr int32 CustomFloats = 6;
	struct FBatch
	{
		TArray<FTransform> Transforms;
		TArray<float> Custom;
	};

	void HandleZombies(const z1::ZombieSnapshot& Snapshot);
	void HandleSwarm(const z1::SwarmFrame& Frame);
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	UInstancedStaticMeshComponent* MakeBatch(class UStaticMesh* Mesh, const FLinearColor& Color, bool bShadows);
	void Add(const z1::HordeInstance& I, const z1::Motion& M, FBatch& Body, FBatch& Head) const;
	static void Flush(UInstancedStaticMeshComponent* Component, FBatch& Batch);
	void TickDemo(double Now, const FVector& Camera, const FVector& Forward);
	// arms and legs that have just come off, and the marks on doors and barricades
	void DrawGore(float DeltaSeconds, const FVector& Eye, double Now);
	void HideLost(int32 Slot, const z1::HordeInstance& I);
	// the nearest bodies as real animated zombies, when art is imported; takes them out of Near
	void DressNearest(float DeltaSeconds, const FVector& Eye, TSet<int32>& Dressed);

	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> NearBodies;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> NearHeads;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> FarBodies;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> FarHeads;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> CrowdBodies;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Limbs;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Cracks;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Splinters;

	static constexpr int32 MaxDressed = 32;  // skinned bodies cost a small GPU the most
	static constexpr float DressedDistance = 50.f;  // metres

	struct FWorn { int32 Slot = INDEX_NONE; float Phase = 0.f; FVector2f Last = FVector2f::ZeroVector; };

	UPROPERTY() TArray<FZ1CharacterArt> ZombieArt;
	UPROPERTY() TArray<FZ1CharacterBody> Bodies;  // a pool, reused as zombies come and go
	TMap<int32, FWorn> Worn;                      // by zombie id
	z1::HordeSim Sim;
	std::vector<z1::HordeInstance> Instances, Crowd;
	z1::MotionSim BodyLanguage;                          // how each body carries itself on top of its clip
	std::vector<z1::Motion> Motions;              // one for each of Instances
	double ForgetAt = 0;
	double CrowdTimer = 0;
	double DemoTimer = 0;
	int32 Shown = 0;
	struct FDemoBody { float X, Z; int32 Kind; float Phase; };
	TArray<FDemoBody> Demo;
	float DemoYaw = 0;
	float DemoOriginX = 0, DemoOriginY = 0, DemoOriginZ = 0;

	struct FWear { int32 Node = 0; int32 Dir = 0; int32 Stage = 0; double Since = 0; };
	TMap<int64, FWear> DoorWear;                  // by node * 4 + direction, from the server's "wear"
	TMap<int32, uint8> Whole;                     // by zombie id: arms gone (z1::Zm) and 1 if it crawls
	std::vector<z1::Gib> Gibs;
	std::vector<z1::Splint> Splints;
	TArray<uint8> Stowed;                         // by body slot: which limbs that body has put away
	TArray<int32> StowedArt;                      // and on which look, since a new mesh shows them all again
	double WearTimer = 0;
	bool bWearDirty = false;
};
