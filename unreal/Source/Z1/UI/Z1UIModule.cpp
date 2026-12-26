#include "UI/Z1UIModule.h"
#include "UI/Z1HUD.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void AZ1UIModule::InitModule(UZ1GameSubsystem& Game)
{
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->ClientSetHUD(AZ1HUD::StaticClass());
}
