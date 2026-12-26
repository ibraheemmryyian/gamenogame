// Puts the HUD (which owns the menus) on the screen.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Z1UIModule.generated.h"

UCLASS()
class AZ1UIModule : public AZ1ModuleActor
{
	GENERATED_BODY()

public:
	virtual int32 GetModuleOrder() const override { return 80; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
};
