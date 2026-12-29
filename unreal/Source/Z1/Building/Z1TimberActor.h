// Building with real logs, the player's side: draws every piece, loose log and load, shows the ghost of what you
// carry, sends the server what you do, and runs the same rules so the ghost tells the truth early.
// A port of client/src/timber.js; shapes are placeholders.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Building/Z1BuildCommon.h"
#include "Building/Rules/Z1Timber.h"
#include "Building/Rules/Z1TimberFx.h"
#include <memory>
#include <optional>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include "Z1TimberActor.generated.h"

class UInputComponent;
class UInstancedStaticMeshComponent;
namespace z1 { struct ZombieSnapshot; struct ActorSnapshot; }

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
	/** pulling a sled: both hands are on the rope */
	bool IsDragging() const { return MySled() != nullptr; }
	/** "Lay a log", or why not; empty when your hands are free */
	FString GhostText() const;
	/** blueprint mode takes the keys over */
	void SetSuspended(bool bValue) { bSuspended = bValue; if (bValue) CutDashes.clear(); }

private:
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void HandleReset();
	void HandleZombies(const z1::ZombieSnapshot& Snapshot);
	void Apply(const TSharedPtr<FJsonObject>& M);
	/** the log two people have between their shoulders */
	void DrawShared(int32 Carrier, int32 Helper);
	/** whose far end this player has, or 0 */
	int32 HelpingWith(int32 Id) const;
	void HandleActors(const z1::ActorSnapshot& Snapshot);
	void Chop(const TSharedPtr<FJsonObject>& M);
	/** our own blows, waiting for the axe to get there: (world seconds, message) */
	TArray<TPair<double, TSharedPtr<FJsonObject>>> LaterChops;
	/** our own load, drawn where the player's shoulder is this frame */
	void DrawCarried();
	/** a piece has swung into place / wood has hit the ground: the noise, the dust, the jolt */
	void Landed(int32 Id);
	void Thud(int32 Id, double Weight);
	void Sound(const TCHAR* Name, const z1::Vec3& At);
	void OwnSound(const TCHAR* Name);
	void Jolt(const z1::Vec3& At, double Range, double Amount);
	void StepEffects(float DeltaSeconds);
	void DrawMoving();
	void DrawWood(int32 Id, const z1::Vec3& Offset, bool bLoose);
	/** where wood rides on the shoulder of someone standing at Feet: its middle */
	static z1::Vec3 Shoulder(const FVector& Feet, double Yaw, int32 Index, z1::Wood Kind);
	static void AddLoad(UInstancedStaticMeshComponent* Into, UInstancedStaticMeshComponent* Ends, const FVector& Feet, double Yaw, const std::vector<z1::Carried>& Load);
	/** bark, cut wood and pale end grain over the flat placeholder colours, where graphics has made its materials */
	void Dress();
	/** where thrown or laid wood sets out from: that person's shoulder */
	std::optional<z1::Vec3> HandOf(int32 Id) const;
	void BindKeys();
	void UpdateKeyConsume();
	void UpdateGhost();
	void Redraw();
	void DrawGhost();
	/** the twelve edges of the room a piece will take, as thin lines */
	static void Outline(UInstancedStaticMeshComponent* Into, const z1::Piece& Piece, double Line);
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
	/** Z: with wood on your shoulder, mark the ghost out for later; with empty hands, rub a mark out */
	void OnMark();
	/** the marked-out piece under the crosshair, within arm's reach, or null */
	const z1::Piece* MarkUnder(const FZ1Aim& A) const;
	void Put();
	/** a log sled as the server has it, and where it is drawn this frame */
	struct FSled
	{
		double X = 0, Y = 0, Z = 0, Yaw = 0;
		std::vector<z1::Carried> Load;
		int32 By = 0;
		FVector At = FVector::ZeroVector; // drawn, game space
		double Face = 0;
	};
	TMap<int32, FSled> Sleds;
	/** the id of the sled on our rope, or null */
	const int32* MySled() const;
	bool SledTarget(const FZ1Aim& A, FZ1Target& Out) const;
	void SendSled(const TCHAR* Do, int32 Id) const;
	void LetGo() const;
	void DrawSleds(float DeltaSeconds);
	/** V with two full logs on your shoulder: lash them into a sled */
	void OnLash();
	int32 OwnSledId = 0;
	void Drop(bool bAll, const FVector* Throw = nullptr);

	std::unique_ptr<z1::Timber> Timber;
	std::unordered_map<int, z1::Loose> Loose;
	std::vector<z1::Carried> Mine;
	std::unordered_map<int, std::vector<z1::Carried>> Others;
	/** carrier to whoever has the other end of their top log (the server's "help") */
	std::unordered_map<int, int> Helpers;
	/** wood marked out but not built (the server's "plans") */
	std::vector<z1::Piece> Marks;
	/** logs and boards strapped with iron: twice the health */
	std::unordered_set<int> Braced;
	/** pieces holding close to, or more than, they can: id -> percent of their limit */
	std::unordered_map<int, int> Strained;
	double FullOf(const z1::Piece& Piece) const;
	/** iron straps, and splinters where a piece has been beaten on: what a glance should tell you */
	void DrawWear(const z1::Piece& Piece);

	struct FPerson { FVector At, To; double Yaw = 0, ToYaw = 0; };
	TMap<int32, FPerson> People;
	/** wood on the move: Then 1 = it lands in a wall, 2 = it hits the ground */
	struct FMove { z1::timberfx::Motion Motion; uint8 Then = 0; float Weight = 1; bool bHidden = false; };
	std::unordered_map<int, FMove> Moving;
	std::unordered_map<int, double> Shaking;   // id -> since when
	z1::timberfx::Bits Bits;
	std::vector<z1::timberfx::Dash> CutDashes;
	double ShoulderLoad = 0;
	bool bTaughtCarry = false;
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

	struct FDead { FVector At; uint8 State; };
	TMap<int32, FDead> Dead;

	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Logs;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Planks;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Doors;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Spikes;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Carried;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> GhostGood;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> GhostBad;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> WornLogs;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> WornPlanks;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> MovingLogs;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> MovingPlanks;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> TheirLoads;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ChipBits;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> DustBits;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> CutLines;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> MarkLines;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Straps;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Splinters;
	/** the pale sawn ends of every log: placed or lying, moving, on your shoulder and on theirs */
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> EndGrain;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> MovingEnds;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> CarriedEnds;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> TheirEnds;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SledWood;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SledLogs;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SledEnds;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SledRope;
};
