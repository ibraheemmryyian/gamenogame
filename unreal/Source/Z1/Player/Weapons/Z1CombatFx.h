// The parts of a fight that World/Z1Effects does not show: grenades, bottles and clocks in flight, the muzzle
// flash and tracer of your own shots, and the knock in your camera from blasts and near misses (the sounds are
// the audio folder's). The numbers are in Rules/Z1CombatRules (flight, whizz and jolt checked against the web).
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Player/Rules/Z1CombatRules.h"
#include "Z1CombatFx.generated.h"

class FJsonObject;
class UPointLightComponent;
class UStaticMeshComponent;

UCLASS()
class AZ1CombatFx : public AZ1ModuleActor
{
	GENERATED_BODY()

public:
	AZ1CombatFx();
	virtual int32 GetModuleOrder() const override { return 61; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;

	/** your own shot: flash, tracer and, on a wall, dust. From and To are in game space */
	void OwnShot(const FVector& From, const FVector& To, bool bSuppressed, bool bBow, bool bWall);

private:
	struct FBit
	{
		UStaticMeshComponent* Mesh = nullptr; // owned by this actor
		FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
		float Age = 0.f, Life = 0.1f;
		bool bTracer = false;
	};
	struct FThrown
	{
		z1::player::Flying State;
		UStaticMeshComponent* Mesh = nullptr;
	};

	/** the flash at the muzzle, one light reused for every shot */
	UPROPERTY() TObjectPtr<UPointLightComponent> Flash;
	float FlashLeft = 0.f;
	TArray<FBit> Bits;
	TArray<FThrown> Thrown;
	TUniquePtr<z1::player::IWorld> World;

	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void Jolt(double Amount);
};
