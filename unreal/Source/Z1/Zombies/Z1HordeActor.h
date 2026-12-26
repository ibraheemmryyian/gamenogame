// Draws every zombie the server sends, as instances: one draw per part for thousands of bodies.
// The bodies are placeholders built from engine shapes. Each instance also carries six custom data
// floats (Row0, Row1, RowT, PrevRow, PrevWeight, Seed) ready for a vertex-animation material.
#pragma once

#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Rules/Z1Horde.h"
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
	void Add(const z1::HordeInstance& I, FBatch& Body, FBatch& Head) const;
	static void Flush(UInstancedStaticMeshComponent* Component, FBatch& Batch);
	void TickDemo(double Now, const FVector& Camera, const FVector& Forward);

	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> NearBodies;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> NearHeads;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> FarBodies;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> FarHeads;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> CrowdBodies;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> CrowdHeads;

	z1::HordeSim Sim;
	std::vector<z1::HordeInstance> Instances, Crowd;
	double CrowdTimer = 0;
	double DemoTimer = 0;
	int32 Shown = 0;
	struct FDemoBody { float X, Z; int32 Kind; float Phase; };
	TArray<FDemoBody> Demo;
	float DemoYaw = 0;
	float DemoOriginX = 0, DemoOriginY = 0, DemoOriginZ = 0;
};
