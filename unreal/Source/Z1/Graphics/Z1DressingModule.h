// What the world looks like up close: real materials in place of the flat colours, the trees (from asset packs or
// placeholders), pack rocks, and grass, ferns, bushes, pebbles and dead wood around the viewer.
// Every art slot is optional; an empty one falls back to a placeholder. Looks only: the rules still collide.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Rules/Z1Scatter.h"
#include "Rules/Z1Surface.h"
#include "Z1DressingModule.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UProceduralMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** the mesh variants one slot holds. The materials are set only for our own shapes: a pack keeps its own */
USTRUCT()
struct FZ1Variants
{
	GENERATED_BODY()
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY() TObjectPtr<UMaterialInterface> First;
	UPROPERTY() TObjectPtr<UMaterialInterface> Second;
};

UCLASS()
class Z1_API AZ1DressingModule : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	AZ1DressingModule();
	virtual int32 GetModuleOrder() const override { return 16; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	// materials
	void Repaint();
	void Paint(UMeshComponent* Component, int32 Slot, UMaterialInstanceDynamic* Flat);
	UMaterialInterface* MaterialFor(z1::look::Surface What, const FLinearColor& Flat, const FString& Building);
	z1::look::Surface SurfaceOf(const UMeshComponent* Component, const FLinearColor& Flat) const;
	FString BuildingAt(const UMeshComponent* Component) const;

	// trees and rocks
	void BuildTrees();
	void TakeOverRocks();
	void BuildStreets();  // Z1Street.cpp
	void BuildSea();   // Z1Water.cpp
	void UpdateSea();
	void FillOwnShapes();
	UMaterialInterface* LeafLook(const FLinearColor& Tint);
	UInstancedStaticMeshComponent* NewInstances(const FZ1Variants& Art, int32 Variant, bool bShadows);
	void HandleTree(int32 TreeId);
	void HandleHeld(int32 TreeId, bool bHeld);
	void HandleReset();
	UInstancedStaticMeshComponent* NewInstances(UStaticMesh* Mesh, bool bShadows);

	// ground cover
	void UpdateGround();
	void BuildTile(const FIntPoint& Where);
	void DropTile(const FIntPoint& Where);

	struct FTile
	{
		TObjectPtr<UProceduralMeshComponent> Grass;
		TArray<TObjectPtr<UInstancedStaticMeshComponent>> Packs;
	};
	struct FTreePart { TObjectPtr<UInstancedStaticMeshComponent> Component; int32 Index; FTransform Transform; };

	UPROPERTY() TObjectPtr<AActor> Map;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Sea;
	UPROPERTY() TObjectPtr<UMaterialInterface> FlatMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> GrassMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GrassLook;  // the grass, told where to sink away
	UPROPERTY() TObjectPtr<UMaterialInterface> LeafMaterial;
	UPROPERTY() TMap<FString, TObjectPtr<UMaterialInterface>> Looks;
	UPROPERTY() TArray<TObjectPtr<UMeshComponent>> MapMeshes;
	UPROPERTY() FZ1Variants TreeArt[4];   // pine, fir, broadleaf, dead
	UPROPERTY() FZ1Variants CoverArt[5];  // z1::scatter::Kind
	UPROPERTY() FZ1Variants RockArt;

	TSet<TWeakObjectPtr<UMaterialInterface>> LeftAlone;
	TMap<FIntPoint, FTile> Tiles;
	TMap<int32, TArray<FTreePart>> TreeParts;
	int32 ComponentsSeen = 0;
	int32 GroundLevel = -1;
	bool bCanPaint = false;
};
