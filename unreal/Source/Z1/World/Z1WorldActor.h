// The map: terrain, water, rocks, street props, fences, buildings with their doors and windows.
// Sky, light and trees are in Graphics/.
// Placeholder shapes only. Collision is not here: it is the rules grid (z1::World), the same as the server's.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "World/Rules/Z1Roads.h"
#include "Z1WorldActor.generated.h"

class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;

USTRUCT()
struct FZ1BuildingView
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Walls;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Floors;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Glass;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Doors;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Frames;  // around the windows
	bool bDetail = false;  // interiors built
	int32 Storey = 0;      // round this one: a tower has far more rooms than anyone can see into
};

UCLASS()
class Z1_API AZ1WorldActor : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	virtual int32 GetModuleOrder() const override { return 10; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void HandleReset();
	void HandleEdge(int32 Node, int32 Dir);

	void BuildRoads();
	std::vector<z1::roads::Line> RoadLines() const;
	void BuildWater();
	void BuildRocksAndProps();
	void BuildFences();
	/** finger posts at the junctions, and the tall things at the new places (Z1Wayfinding.cpp) */
	void BuildSigns();
	void BuildLandmarks();
	void InitGround();
	UProceduralMeshComponent* NewGround();
	/** keep the ground round the viewer made and sharp, and far tiles standing in for the rest */
	void StreamGround(const FVector& Viewer);
	void BuildChunk(int32 Index, bool bNear);
	void BuildGround(UProceduralMeshComponent* Mesh, int32 X0, int32 Z0, int32 Cells, int32 Step, const TArray<int32>& Pieces);
	void BuildBuilding(int32 Index, bool bDetail);

	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Chunks;  // null until the viewer first comes near
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Tiles;
	UPROPERTY() TArray<FZ1BuildingView> BuildingViews;

	std::vector<z1::roads::Quad> Roads;
	TArray<TArray<int32>> ChunkRoads;  // which of Roads lie in each ground chunk
	TArray<uint8> ChunkNear;
	TArray<uint8> TileShown;
	FVector2D LastViewer = FVector2D::ZeroVector;
	bool bStreamed = false;
	TSet<int32> DirtyBuildings;
	bool bReady = false;
};
