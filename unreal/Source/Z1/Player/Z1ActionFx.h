// What a blow on a standing tree leaves behind, for anyone's blows: chips out of the trunk, and a felled tree
// that comes down instead of vanishing. (Cut timber's chips are the timber actor's.) Placeholder shapes; the server has already decided everything shown here.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Z1ActionFx.generated.h"

class FJsonObject;
class UInstancedStaticMeshComponent;
class USceneComponent;

USTRUCT()
struct FZ1FallingTree
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<USceneComponent> Pivot;
	FVector Base = FVector::ZeroVector;   // game
	FVector Toward = FVector::ForwardVector; // game, flat
	double Height = 10, Age = 0;
	bool bLanded = false;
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
	UPROPERTY() TArray<FZ1FallingTree> Falling;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ChipMesh;

	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void Burst(const FVector& GamePos, int32 Count, double Force);
	void Fell(int32 TreeId, double Dir);
	void Remove(FZ1FallingTree& Tree);
};
