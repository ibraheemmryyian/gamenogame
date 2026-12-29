// The session: the loaded map and its rules, what the server has told us, and the hand-offs between folders.
// Folders don't include each other: they meet here.
#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Core/Z1WorldData.h"
#include "Z1World.h"
#include "Z1GameSubsystem.generated.h"

class AZ1ModuleActor;
class AZ1PlayerPawnBase;
class FJsonObject;
class UZ1NetSubsystem;
struct FZ1Prompt;

DECLARE_MULTICAST_DELEGATE(FZ1OnSession);
DECLARE_MULTICAST_DELEGATE_TwoParams(FZ1OnMessage, const FString& /*Type*/, const TSharedPtr<FJsonObject>& /*Message*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FZ1OnEdge, int32 /*Node*/, int32 /*Dir*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FZ1OnTree, int32 /*TreeId*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FZ1OnTreeHeld, int32 /*TreeId*/, bool /*held*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FZ1OnToast, const FString& /*Text*/, const FString& /*Tone: empty or warn*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FZ1OnLocalSound, const FString& /*Name, as in client/src/audio/synth.js*/, const FVector& /*game position*/);

UCLASS()
class Z1_API UZ1GameSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	static UZ1GameSubsystem* Get(const UObject* Context);
	UZ1NetSubsystem* Net() const;

	// --- the map
	bool IsWorldLoaded() const { return bWorldLoaded; }
	z1::World& Rules() { return RulesWorld; }
	const FZ1WorldData& Data() const { return WorldData; }

	// --- session state, filled from server messages before OnMessage is broadcast
	int32 MyId = -1;
	TSharedPtr<FJsonObject> Welcome;
	TSharedPtr<FJsonObject> You;                     // hp, stamina, food, water, inv, slot, ammo, ...; never null
	double Hour = 9.0;
	int32 Day = 1;
	double ServerTime = 0.0;
	TMap<int32, TSharedPtr<FJsonObject>> Cards;      // actor id -> {id, name, npc, faction, look, role}

	// --- shared tables (Content/Data/shared.json: items, buildables, noise, events, loot, progress)
	TSharedPtr<FJsonObject> Tables;
	/** the ITEMS entry, or null */
	TSharedPtr<FJsonObject> Item(const FString& Id) const;
	/** the item an actor frame's Held byte names, empty for none */
	FString HeldItem(uint8 Held) const;

	// --- events
	FZ1OnSession OnWorldReset;       // a welcome arrived: the map was reset and doors and felled trees applied
	FZ1OnSession OnJoined;
	FZ1OnSession OnYouChanged;
	FZ1OnSession OnTimeChanged;
	FZ1OnMessage OnMessage;          // every JSON message, after the state above was updated
	FZ1OnEdge OnEdgeChanged;         // a door, window or structure edge changed (the other side changed too)
	FZ1OnTree OnTreeFelled;
	FZ1OnTreeHeld OnTreeHeld;        // somebody else draws this standing tree for now (it is being cut): leave it out, or put it back
	FZ1OnToast OnToast;
	FZ1OnLocalSound OnLocalSound;    // sounds this client makes itself (own shots, steps); server sounds arrive as "sound" messages
	FZ1OnMessage OnSent;             // every message this client sends but "state", so the body can act it out

	/** world seconds when the local player's next blow lands: what the server says it sounded like waits until then */
	double LocalImpactAt = 0.0;

	/** send to the server (Type is the message's "t"); false when offline */
	bool Send(const FString& Type, const TSharedPtr<FJsonObject>& Body = nullptr);
	/** change an edge locally (the server's "edge" message does this by itself) */
	void SetEdge(int32 Node, int32 Dir, uint8 Kind);

	// --- the local player and the folders
	TWeakObjectPtr<AZ1PlayerPawnBase> LocalPlayer;
	/** set while something else flies the camera (the benchmark) */
	TOptional<FVector> ViewerOverride;
	/** game position of the player, or of the camera when there is no player pawn */
	FVector ViewerGamePos() const;

	void RegisterModule(AZ1ModuleActor* Module);
	/** E pressed or released: the first folder that takes it wins */
	bool Interact(bool bPressed);
	/** a melee blow with Item: true when a folder used it (building: axe on timber, hammer), so don't also send "melee" */
	bool Melee(const FString& Item);
	/** what the HUD should offer right now */
	bool Prompt(FZ1Prompt& Out) const;

private:
	void HandleJson(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void Merge(const TSharedPtr<FJsonObject>& Into, const TSharedPtr<FJsonObject>& From);

	z1::World RulesWorld;
	FZ1WorldData WorldData;
	bool bWorldLoaded = false;
	TArray<TWeakObjectPtr<AZ1ModuleActor>> Modules;
};
