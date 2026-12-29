// Things on the ground and bodies, and choosing blueprints (B). The pack itself is Book's.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Art/Z1CharacterArt.h"
#include "Building/Z1BuildCommon.h"
#include "Loot/Rules/Z1Inventory.h"
#include <string>
#include <vector>
#include "Z1LootActor.generated.h"

class SZ1Pack;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UStaticMesh;

/** what the blueprint list draws */
struct FZ1PackState
{
	z1::loot::Inventory Inv = z1::loot::Empty();
};

UCLASS()
class AZ1LootActor : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	virtual int32 GetModuleOrder() const override { return 40; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** loot and bodies within reach, for the E prompt */
	void Gather(const FZ1Aim& Aim, TArray<FZ1Target>& Out);

	// --- the blueprint list
	const FZ1PackState& State() const { return Pack; }
	void Close();
	void Plan(const FString& Def);

private:
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void ReadYou();
	void SetLoot(const TSharedPtr<FJsonObject>& Message);
	void SetCorpse(const TSharedPtr<FJsonObject>& Message);
	void Open();
	void Redraw();
	void BindKeys();
	void OnBuildKey();
	/** a little light over the find under the crosshair, so it can be made out in a dim room */
	void Shine(float DeltaSeconds);

	struct FItem { FString Item; int32 N = 1; FVector At = FVector::ZeroVector; bool bOwned = false; };
	struct FBody { FVector At = FVector::ZeroVector; FString Name; double Yaw = 0; };
	TMap<int32, FItem> Items;
	TMap<int32, FBody> Bodies;

	FZ1PackState Pack;
	TSharedPtr<SZ1Pack> Widget;
	bool bDirtyWorld = true;
	bool bDirtyScreen = false;
	bool bKeysBound = false;
	FVector GlintAt = FVector::ZeroVector; // game space
	double GlintSeen = -1.0;
	float GlintStrength = 0.f;

	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Finds;  // one per rarity
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Corpses;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glint;
	// real models and bodies, when imported: one set of copies per model, one posed survivor per corpse
	UPROPERTY() TMap<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>> Models;
	UPROPERTY() TArray<FZ1CharacterArt> CorpseArt;
	UPROPERTY() TArray<FZ1CharacterBody> CorpseViews;
};
