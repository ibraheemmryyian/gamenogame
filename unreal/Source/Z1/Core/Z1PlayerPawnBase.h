// What the rest of the game may ask of the local player. The player folder derives the real pawn from this;
// AZ1GameMode uses the first concrete subclass as the player, and a free-flying camera when there is none.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Z1PlayerPawnBase.generated.h"

UCLASS(Abstract)
class Z1_API AZ1PlayerPawnBase : public APawn
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;

	/** feet, in game space (metres, x / y up / z) */
	virtual FVector GetGamePos() const;
	/** put the player there (first spawn) */
	virtual void SetGamePos(const FVector& GamePos);
	virtual double GetGameYaw() const;
	virtual double GetGamePitch() const;
	virtual FString GetHeldItem() const { return FString(); }
	virtual bool IsAiming() const { return false; }
	/** logs or planks on the shoulder: share of walking speed lost, and whether the hands are full */
	virtual void SetCarried(double Slow, bool bHandsBusy, double Load) {}
	/** hauling something by a rope behind: the arms go back rather than up */
	virtual void SetDragging(bool bNow) {}
	/** something heavy came down close by */
	virtual void AddShake(double Amount) {}
	virtual int32 GetAmmo() const { return 0; }
	/** how far the next shot may stray, radians: the crosshair opens by this */
	virtual float GetSpread() const { return 0.f; }
	/** where the player is looking from and to, in game space; false before there is a camera */
	virtual bool GetViewRay(FVector& OutStart, FVector& OutDir) const;
	/** where a load on the right shoulder rides this frame: Unreal space, +X along the load. False when unknown */
	virtual bool GetCarryFrame(FTransform& Out) const { return false; }
};
