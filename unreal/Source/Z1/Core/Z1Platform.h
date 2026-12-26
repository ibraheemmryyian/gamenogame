// What the PC build needs around the game itself (godot/platform/): which server to join, the F3 numbers and the
// gamepad's right stick. Which server: the command line wins, then z1.cfg beside the project (or the packaged game),
// then the last one saved, then ws://localhost:3000/ws.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Z1Platform.generated.h"

UCLASS()
class Z1_API AZ1Platform : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	virtual int32 GetModuleOrder() const override { return 5; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;

	/** remember the server and name for next time (for a menu to call) */
	static bool SaveConnection(const FString& Server, const FString& Name);

private:
	void ToggleStats();
	void Turn(float Value) { TurnRate = Value; }
	void LookUp(float Value) { LookRate = Value; }

	float TurnRate = 0.0f;
	float LookRate = 0.0f;
	bool bStats = false;
};
