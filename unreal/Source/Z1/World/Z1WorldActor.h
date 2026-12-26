// The map: sky and sun, terrain, water, trees, rocks, street props, fences, buildings with their doors and windows.
// Placeholder shapes only. Collision is not here: it is the rules grid (z1::World), the same as the server's.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Z1WorldActor.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;

USTRUCT()
struct FZ1BuildingView
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Walls;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Floors;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Glass;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Doors;
	bool bDetail = false;  // interiors built
};

UCLASS()
class Z1_API AZ1WorldActor : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	AZ1WorldActor();
	virtual int32 GetModuleOrder() const override { return 10; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void UpdateSun();
	void HandleReset();
	void HandleEdge(int32 Node, int32 Dir);
	void HandleTree(int32 TreeId);

	void BuildWater();
	void BuildTrees();
	void BuildRocksAndProps();
	void BuildFences();
	void BuildChunk(int32 Index, bool bNear);
	void BuildBuilding(int32 Index, bool bDetail);

	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<USkyAtmosphereComponent> Atmosphere;
	UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Chunks;
	UPROPERTY() TArray<FZ1BuildingView> BuildingViews;

	struct FTreeInstance { UInstancedStaticMeshComponent* Component; int32 Index; FTransform Transform; };
	TMap<int32, TArray<FTreeInstance>> TreeViews;  // components are owned by the actor
	TArray<uint8> ChunkNear;
	TSet<int32> DirtyBuildings;
	bool bReady = false;
};
