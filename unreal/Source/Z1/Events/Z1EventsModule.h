// World events in the level: what the radio says, the compass marks, the helicopter, the crate and its flare,
// the lockbox, and prying them open. The rules are Rules/Z1Events.h.
#pragma once

#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Rules/Z1Events.h"
#include "Z1EventsModule.generated.h"

class FJsonObject;
class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;

// what is drawn for one event
USTRUCT()
struct FZ1EventView
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<USceneComponent> Box;          // the crate or lockbox
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Lid;
	UPROPERTY() TObjectPtr<UPointLightComponent> Flare;
	UPROPERTY() TObjectPtr<USceneComponent> Heli;
	UPROPERTY() TObjectPtr<USceneComponent> Rotor;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> WreckSmoke;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> FlareSmoke;
	z1::events::Flight Flight;
	bool bOpened = false;
};

UCLASS()
class AZ1EventsModule : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	// after building (timber wins), before cars and loot (a crate wins over them)
	virtual int32 GetModuleOrder() const override { return 25; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool HandleInteract(bool bPressed) override;
	virtual bool GetPrompt(FZ1Prompt& Out) const override;
	/** what is going on, for the map (times are world seconds) */
	const z1::events::Store& GetStore() const { return Store; }

private:
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void Apply(const z1::events::Event& E);
	void Remove(int32 Id);
	void Draw(int32 Id, const z1::events::Event& E);
	USceneComponent* Group(USceneComponent* Parent);
	UStaticMeshComponent* Piece(USceneComponent* Parent, class UStaticMesh* Mesh, const FColor& Colour, const FVector& GameAt, const FVector& GameSize, const FRotator& Turn = FRotator::ZeroRotator);
	void MarkCompass();
	void DrawSmoke(USceneComponent* Box, TArray<TObjectPtr<UStaticMeshComponent>>& Puffs, const FColor& Colour, const FVector& GameFrom, double Life, double Rise, double FromSize, double ToSize, bool bOn);
	z1::events::Target Looking() const;
	double Now() const;

	z1::events::Store Store;
	z1::events::Pry Pry;
	UPROPERTY() TMap<int32, FZ1EventView> Views;
	int32 HoldId = 0;
	double HoldTime = 0, MarkTime = 0, HeliSoundTime = 0;
	FVector LastPos = FVector::ZeroVector;
};
