// Starts the game in the empty map: picks the player pawn, spawns every folder's module actor and connects.
// Command line: -server=ws://host:3000/ws -name=Ana -password=... -offline
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Z1GameMode.generated.h"

UCLASS()
class Z1_API AZ1GameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AZ1GameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
private:
	void HandleJoined();
};
