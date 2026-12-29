// Animals, birds, what people left behind, and the small life of a place. The server decides what is where
// (server/game/wildlife.js, happenings.js); the rules for how it moves, looks and sounds are in Rules/.
#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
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
	FString Kind;                       // carcass, blood, track, scene
	FVector Pos = FVector::ZeroVector;  // game space
	double Yaw = 0;
	int32 Which = 0;                    // the animal, or the scene
	double Size = 1;
	int32 Left = 0;
	FString Name;
};

/** an animal as it is drawn: eleven parts that turn about their joints */
USTRUCT()
struct FZ1WildFigure
{
	GENERATED_BODY()
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	int32 Wears = INDEX_NONE;      // which animal and coat the parts show
	int32 Settled = INDEX_NONE;    // a carcass that lies as it should is left alone
	bool bShadow = true;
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
	/** the ground as it is drawn there: coarser far off, and a road lies on top of it */
	double Drawn(double X, double Z) const;
	void Demo();

	// the shapes are worked out on another thread while the map loads, and turned into meshes one a frame
	struct FBaked { int32 Key = 0; TArray<z1::wild::Mesh> Levels; };
	using FBakery = TSharedPtr<TArray<FBaked>, ESPMode::ThreadSafe>;
	static FBakery Bake();
	void Unpack();

	// birds, insects and stains: one instanced component for each shape. Animals: a component for each part
	struct FBatch { TArray<FTransform> At; };
	UInstancedStaticMeshComponent* Shape(int32 Key);
	void Put(int32 Key, const z1::wild::Axes& At);
	void DrawBeasts(const FVector& Eye);
	/** blood and footprints */
	void DrawBlood();
	void DrawBirds(const FVector& Eye);
	void DrawMotes(const FVector& Me);
	void Flush(int32 Family);
	FZ1WildFigure* Figure(int32 Id, z1::wild::Beast Kind, int32 Variant, bool bShadow);
	void Retire(bool bAll);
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
	UPROPERTY() TMap<int32, TObjectPtr<UStaticMesh>> Made;                 // by key
	UPROPERTY() TMap<int32, FZ1WildFigure> Figures;                        // by animal, or carcass
	UPROPERTY() TArray<FZ1WildFigure> Spare;
	UPROPERTY() TObjectPtr<UMaterialInterface> Look;
	// better animals, when somebody has put them in the project: see OWNER.md
	UPROPERTY() TArray<FZ1CharacterArt> Real;
	UPROPERTY() TMap<int32, FZ1CharacterBody> Bodies;
	int32 RealAt[6][2];
	TSet<int32> Worn;
	TFuture<FBakery> Baking;
	FBakery Baked;
	int32 Unpacked = 0;
	uint32 Frames = 0;
	bool bBloodDirty = true, bDrawn = true;

	int32 WorkId = 0;
	double WorkStart = 0, WorkSeconds = 0, LookTimer = 0, ListenTimer = 0, BuzzTimer = 0, BirdTimer = 0, DemoTimer = 0, DemoStart = 0;
	FVector WorkFrom = FVector::ZeroVector;
};
