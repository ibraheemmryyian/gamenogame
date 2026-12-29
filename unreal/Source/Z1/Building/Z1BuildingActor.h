// Blueprint building and the E prompt. Draws the structures, keeps them on the walking grid for prediction,
// places new ones, and picks what you are looking at among everything the building task owns
// (doors, structures, trees, timber, cars, loot, bodies). A port of client/src/build.js and findTarget.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Building/Z1BuildCommon.h"
#include "Building/Rules/Z1Blueprints.h"
#include <memory>
#include <optional>
#include <string>
#include "Z1BuildingActor.generated.h"

class UInstancedStaticMeshComponent;
class UPointLightComponent;
class USpotLightComponent;

UCLASS()
class AZ1BuildingActor : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	virtual int32 GetModuleOrder() const override { return 20; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool HandleInteract(bool bPressed) override;
	virtual bool HandleMelee(const FString& Item) override;
	virtual bool GetPrompt(FZ1Prompt& Out) const override;

	/** chosen in the pack screen: carry the ghost of this blueprint until placed or cancelled */
	void StartPlan(const FString& Def);
	bool IsPlanning() const { return PlanDef != nullptr; }
	const z1::build::Structs* GetStructs() const { return Layer ? &Layer->All() : nullptr; }

private:
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void Welcome(const TSharedPtr<FJsonObject>& Message);
	z1::build::Struct ReadStruct(const TSharedPtr<FJsonObject>& Message) const;
	bool Aim(FZ1Aim& Out) const;
	void Pick();
	void GatherOwn(const FZ1Aim& A, TArray<FZ1Target>& Out);
	void UpdatePlan();
	void Redraw();
	/** a lit campfire glows and a running floodlight throws its beam; lamps are made once and reused */
	void Lamp(bool bFlood, const FVector& GamePos, const FVector& GameDir);
	void BindKeys();
	void StopPlan();
	void Act();

	void OnFire();
	void OnCancel();
	void OnRotate();
	void OnSlotKey();
	void OnDemolish();

	std::unique_ptr<z1::build::StructLayer> Layer;
	const z1::build::Buildable* PlanDef = nullptr;
	std::optional<z1::build::Ghost> Ghost;
	int32 PlanTurn = 0;
	double PlanStarted = 0;

	std::optional<FZ1Target> Target;
	bool bDown = false;
	bool bDone = false;
	float Held = 0;
	float RepeatIn = 0;
	float PickIn = 0;
	int32 StructTarget = 0;
	int32 TreeTarget = -1;
	bool bDirty = true;
	bool bKeysBound = false;
	bool bTaughtBuild = false;
	int32 FiresLit = 0;
	int32 FloodsLit = 0;
	TArray<int32> ConsumeWhilePlanning;

	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Timberwork;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Metal;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Cloth;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Fire;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Spikes;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Unbuilt;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Gashes; // what blows leave on a wall
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> GhostGood;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> GhostBad;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Fires;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Floods;
};
