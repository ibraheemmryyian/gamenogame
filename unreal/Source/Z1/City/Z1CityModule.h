// Downtown from the outside: walls, shopfronts, windows, doors, roofs, kerbs and street clutter.
// Rooms, floors and stairs stay with World/Z1Buildings.cpp, and nothing here collides: the rules grid does that.
// Shapes and placing are plain C++ in City/Rules, tested without Unreal; this actor only puts them on screen.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Rules/Z1CityBreak.h"
#include "Rules/Z1CityInside.h"
#include "Z1CityModule.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class FJsonObject;
struct FMeshDescription;

USTRUCT()
struct FZ1CityHouse
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Shell;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Whole;    // panes with a painted room behind them
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Broken;   // the same room with the glass gone
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Clear;    // see-through panes round the viewer
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Teeth;    // what is left in a broken frame
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Spill;  // its glass on the floor and the ground, by variant
	int32 ClearFloor = -1;  // the storey whose panes, and its neighbours', are see-through; -1 none
};

/** every copy of one piece */
USTRUCT()
struct FZ1CityPiece
{
	GENERATED_BODY()
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Meshes;     // by variant
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Copies;
	bool bOurs = true;                                      // false when a pack filled the slot
};

/** the finishes of one storey, made while the viewer is near enough to see in */
USTRUCT()
struct FZ1CityStorey
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Finish;
	int32 Building = -1;
	int32 Floor = 0;
	bool bClose = false;    // its furniture in full detail
	double Seen = 0.0;      // when it was last wanted
	std::vector<z1::city::Placed> Things;  // what stands in it
};

UCLASS()
class Z1_API AZ1CityModule : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	/** before World (10), so that it knows which outsides to leave to us */
	virtual int32 GetModuleOrder() const override { return 9; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void LoadLooks();
	void BuildShells();
	void BuildShell(int32 House, const TArray<FMeshDescription>& Levels);
	void BuildBulk(int32 House);
	void BuildPanes(int32 House);
	void BuildDoors();
	void BuildPieces(const std::vector<z1::city::Placed>& All);
	FZ1CityPiece& PieceFor(z1::city::Part What);
	UInstancedStaticMeshComponent* Copies(FZ1CityPiece& Kit, z1::city::Part What, int32 Variant);
	UInstancedStaticMeshComponent* NewCopies(UStaticMesh* Mesh, UMaterialInterface* Look, bool bShadow, double SeenMetres, bool bSettled = true);
	void BuildRooms();
	void UpdateRooms();
	void MakeStorey(int32 Building, int32 Floor);
	void PlaceFurniture();
	void HandleReset();
	void HandleEdge(int32 Node, int32 Dir);
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void ShowLeaf(int32 Index);
	void MoveBroken(double Dt);
	int32 LeafAt(int32 Node, int32 Dir) const;

	UPROPERTY() TArray<FZ1CityHouse> Houses;                // same order as Plans
	UPROPERTY() TMap<uint8, FZ1CityPiece> Pieces;
	UPROPERTY() TObjectPtr<UMaterialInterface> CityLook;
	UPROPERTY() TObjectPtr<UMaterialInterface> WholeLook;
	UPROPERTY() TObjectPtr<UMaterialInterface> BrokenLook;
	UPROPERTY() TObjectPtr<UMaterialInterface> ClearLook;
	UPROPERTY() TObjectPtr<UStaticMesh> PaneMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> TeethMesh;

	UPROPERTY() TArray<FZ1CityStorey> Storeys;              // what is built, seen or not
	UPROPERTY() TMap<int32, FZ1CityPiece> Indoors;          // by piece, 1000 more for the plain far version

	std::vector<z1::city::Plan> Plans;
	std::vector<z1::city::Layout> Layouts;                  // every building's rooms, by building index
	TArray<int32> HouseOf;    // building index -> index in Plans, or -1
	TSet<int32> Dirty;        // houses whose panes changed
	std::vector<z1::city::Leaf> Leaves;     // every outside door
	TMap<int64, int32> LeafOf;              // node * 4 + side, from indoors -> index in Leaves
	TArray<TPair<UInstancedStaticMeshComponent*, int32>> LeafCopy;  // the copy that draws each; the components live in Pieces
	TSet<int32> Swinging;
	std::vector<z1::city::Shard> Flying;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> GlassBits;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> WoodBits;
	bool bFurnitureDirty = false;
	bool bReady = false;
};
