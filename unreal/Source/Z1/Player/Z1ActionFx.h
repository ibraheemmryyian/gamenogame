// What a blow on a standing tree leaves behind, for anyone's blows: chips out of the trunk, a cut that opens, a tree
// that shudders, creaks and leans, and then comes down the way it was cut instead of vanishing. (Cut timber's chips are the timber actor's.) Placeholder shapes; the server has already decided everything shown here.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Z1ActionFx.generated.h"

class FJsonObject;
class UInstancedStaticMeshComponent;
class USceneComponent;
class UStaticMeshComponent;

USTRUCT()
struct FZ1FallingTree
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<USceneComponent> Pivot;
	FVector Base = FVector::ZeroVector;   // game
	FVector Toward = FVector::ForwardVector; // game, flat
	double Height = 10, Age = 0, From = 0; // degrees it leaned when the last blow landed
	bool bLanded = false;
};

/** a standing tree somebody is cutting: ours to draw until it falls or is left alone */
USTRUCT()
struct FZ1CutTree
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<USceneComponent> Pivot;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mouth;  // the dark of the cut
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Upper;  // its two pale faces
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Lower;
	int32 Id = -1;
	FVector Base = FVector::ZeroVector;      // game
	FVector Toward = FVector::ForwardVector; // game, flat: the way it will go
	double Height = 10, Trunk = 0.28;        // metres
	double Left = 1, Age = 10, Idle = 0;
};

/** a blow of ours the server already answered, held until the axe arrives */
struct FZ1LateBlow
{
	double At = 0;
	int32 Tree = -1;
	double Left = 1, Dir = 0;
};

UCLASS()
class AZ1ActionFx : public AZ1ModuleActor
{
	GENERATED_BODY()

public:
	virtual int32 GetModuleOrder() const override { return 61; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FChip { FVector At, Speed, Spin; double Age, Life, Size; }; // Unreal space

	TArray<FChip> Chips;
	TArray<FZ1LateBlow> Late;
	UPROPERTY() TArray<FZ1FallingTree> Falling;
	UPROPERTY() TArray<FZ1CutTree> Cut;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ChipMesh;

	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void Burst(const FVector& GamePos, int32 Count, double Force);
	void Fell(int32 TreeId, double Dir);
	void Remove(FZ1FallingTree& Tree);
	/** the same tree the map draws, hinged at its foot */
	USceneComponent* Stand(int32 TreeId, double& OutHeight);
	void Blow(int32 TreeId, double Left, double Dir);
	void DrawCut(FZ1CutTree& Tree);
	void Release(int32 Index);
	void ForgetTrees();
};
