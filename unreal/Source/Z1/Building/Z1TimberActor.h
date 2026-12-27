// Building with real logs, the player's side: draws every piece, loose log and load, shows the ghost of what you
// carry, sends the server what you do, and runs the same rules so the ghost tells the truth early.
// A port of client/src/timber.js; shapes are placeholders.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Building/Z1BuildCommon.h"
#include "Building/Rules/Z1Timber.h"
#include <memory>
#include <optional>
#include <vector>
#include <unordered_map>
#include "Z1TimberActor.generated.h"

class UInputComponent;
class UInstancedStaticMeshComponent;
namespace z1 { struct ZombieSnapshot; }

UCLASS()
class AZ1TimberActor : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	virtual int32 GetModuleOrder() const override { return 19; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual bool HandleMelee(const FString& Item) override;

	/** the timber under the crosshair as an E candidate (AZ1BuildingActor weighs it against everything else) */
	bool GetTarget(const FZ1Aim& Aim, FZ1Target& Out, bool& bCutting);
	bool IsCarrying() const { return !Mine.empty(); }
	/** "Lay a log", or why not; empty when your hands are free */
	FString GhostText() const;
	/** blueprint mode takes the keys over */
	void SetSuspended(bool bValue) { bSuspended = bValue; }

private:
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void HandleReset();
	void HandleZombies(const z1::ZombieSnapshot& Snapshot);
	void Apply(const TSharedPtr<FJsonObject>& M);
	void BindKeys();
	void UpdateKeyConsume();
	void UpdateGhost();
	void Redraw();
	void DrawGhost();
	void DrawCarried();
	/** the wood that is on its way somewhere: drawn each frame until it arrives */
	void DrawMoving();
	void Animate(const TSharedPtr<FJsonObject>& Message);
	bool Aim(FZ1Aim& Out) const;
	bool EnemyNear(const FZ1Aim& A) const;
	int32 HeldSlot() const;
	bool HoldingChop() const;

	void OnFire();
	void OnAim();
	void OnFlip();
	void OnWheelUp();
	void OnWheelDown();
	void OnDropDown();
	void OnDropUp();
	void OnHands();
	void OnSlotKey();
	void OnDemolish();
	void Put();
	void Drop(bool bAll, const FVector* Throw = nullptr);

	std::unique_ptr<z1::Timber> Timber;
	std::unordered_map<int, z1::Loose> Loose;
	std::vector<z1::Carried> Mine;
	std::optional<z1::Plan> Plan;
	std::optional<z1::Cut> Cut;
	int32 CutId = 0;
	int32 TargetPiece = 0;
	bool bCutHasChoices = false;
	int32 CutMode = 0;           // 0 cut, 1 doorway, 2 window
	bool bStand = false;
	double Turn = 0;
	float Tick_ = 0;
	double LastPut = 0;
	double DropHeldSince = -1;
	bool bSuspended = false;
	bool bDirty = true;
	bool bKeysBound = false;
	TArray<int32> ConsumeWhileCarrying;
	TArray<int32> ConsumeForAim;

	/** one piece or loose log moving from where it came from to where the server says it is (game space) */
	struct FMoving
	{
		double Start = 0, Seconds = 0.3;
		FVector FromA = FVector::ZeroVector, FromB = FVector::ZeroVector;
		double Arc = 0;              // metres of lift half way
		bool bHidden = false;        // not there yet: its tree is still falling
		bool bThrown = false;        // on the server's arc: Origin and Velocity
		FVector Origin = FVector::ZeroVector, Velocity = FVector::ZeroVector;
	};
	TMap<int32, FMoving> MovingPieces, MovingLoose;

	struct FDead { FVector At; uint8 State; };
	TMap<int32, FDead> Dead;

	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Logs;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Planks;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Doors;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Spikes;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Carried;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> MovingLogs;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> MovingPlanks;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> GhostGood;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> GhostBad;
};
