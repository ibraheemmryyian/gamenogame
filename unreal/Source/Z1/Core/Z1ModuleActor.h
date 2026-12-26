// The root of one folder's part of the game. Every concrete subclass is spawned once by AZ1GameMode, with no
// registration and no shared file to edit: derive from this in your folder and it runs.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Z1ModuleActor.generated.h"

class UZ1GameSubsystem;

struct FZ1Prompt
{
	FString Text;           // "Open the door"
	float Progress = -1.0f; // 0..1 while a key is held, below 0 for none
};

UCLASS(Abstract)
class Z1_API AZ1ModuleActor : public AActor
{
	GENERATED_BODY()
public:
	AZ1ModuleActor();

	/** lower is spawned and asked first. World 10, Building 20, Vehicles 30, Loot 40, Zombies 50, Player 60, UI 80, Audio 90. */
	virtual int32 GetModuleOrder() const { return 50; }
	/** called once, after every folder has been spawned. Bind to Game.OnMessage, Game.Net()->OnZombies and so on here. */
	virtual void InitModule(UZ1GameSubsystem& Game) {}
	virtual bool HandleInteract(bool bPressed) { return false; }
	virtual bool HandleMelee(const FString& Item) { return false; }
	virtual bool GetPrompt(FZ1Prompt& Out) const { return false; }

protected:
	UZ1GameSubsystem* GameState() const;
};
