// Things on the ground and bodies, and the pack: inventory, making things, choosing blueprints, the road of ranks.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Building/Z1BuildCommon.h"
#include "Loot/Rules/Z1Inventory.h"
#include "Loot/Rules/Z1Progress.h"
#include <string>
#include <vector>
#include "Z1LootActor.generated.h"

class SZ1Pack;
class UInstancedStaticMeshComponent;

enum class EZ1Book : uint8 { Pack, Plans, Road };

/** what the pack screen draws */
struct FZ1PackState
{
	z1::loot::Inventory Inv = z1::loot::Empty();
	int32 Slot = -1;
	std::vector<std::string> Known;
	z1::loot::SkillXp Skills;
	z1::loot::Record Record;
	int32 BoxId = 0;  // an open crate or body, 0 = none
	FString BoxName;
	z1::loot::Inventory Box;
	bool bNearBench = false;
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
	virtual bool GetPrompt(FZ1Prompt& Out) const override;

	/** loot and bodies within reach, for the E prompt */
	void Gather(const FZ1Aim& Aim, TArray<FZ1Target>& Out);
	/** we asked for this crate or body: open the pack when its contents arrive */
	void WantBox(int32 Id) { Wanted = Id; }
	void OpenPack() { Open(EZ1Book::Pack); }

	// --- the pack screen
	const FZ1PackState& State() const { return Pack; }
	EZ1Book Page() const { return Book; }
	int32 Selected() const { return Sel; }
	bool SelectedInBox() const { return bSelBox; }
	void Select(int32 Index, bool bInBox);
	void ShowPage(EZ1Book Page);
	void Close();
	void Act(const FString& Verb);
	void Craft(const std::string& Recipe);
	void Plan(const FString& Def);
	void TakeAll();

private:
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void ReadYou();
	void ReadProg(const TSharedPtr<FJsonObject>& Prog);
	void SetLoot(const TSharedPtr<FJsonObject>& Message);
	void SetCorpse(const TSharedPtr<FJsonObject>& Message);
	void OpenBox(int32 Id, const FString& Name, const TArray<TSharedPtr<FJsonValue>>& Store);
	void Open(EZ1Book Page);
	void Redraw();
	void BindKeys();
	void SendStore(bool bOut, int32 Index, int32 Count);

	void OnPackKey();
	void OnBuildKey();
	void OnRoadKey();

	struct FItem { FString Item; int32 N = 1; FVector At = FVector::ZeroVector; bool bOwned = false; };
	struct FBody { FVector At = FVector::ZeroVector; FString Name; double Yaw = 0; };
	TMap<int32, FItem> Items;
	TMap<int32, FBody> Bodies;

	FZ1PackState Pack;
	EZ1Book Book = EZ1Book::Pack;
	TSharedPtr<SZ1Pack> Widget;
	int32 Wanted = 0;
	int32 Sel = -1;
	bool bSelBox = false;
	bool bDirtyWorld = true;
	bool bDirtyScreen = false;
	bool bKeysBound = false;
	FString BusyText;
	double BusyFrom = 0;
	double BusyFor = 0;

	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Finds;  // one per rarity
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Corpses;
};
