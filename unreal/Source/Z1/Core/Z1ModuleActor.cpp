#include "Core/Z1ModuleActor.h"
#include "Core/Z1GameSubsystem.h"
#include "Components/SceneComponent.h"

AZ1ModuleActor::AZ1ModuleActor()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UZ1GameSubsystem* AZ1ModuleActor::GameState() const
{
	return UZ1GameSubsystem::Get(this);
}
