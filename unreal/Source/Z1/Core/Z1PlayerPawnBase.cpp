#include "Core/Z1PlayerPawnBase.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "GameFramework/PlayerController.h"

void AZ1PlayerPawnBase::BeginPlay()
{
	Super::BeginPlay();
	if (UZ1GameSubsystem* Game = UZ1GameSubsystem::Get(this)) Game->LocalPlayer = this;
}

FVector AZ1PlayerPawnBase::GetGamePos() const { return Z1Coords::ToGame(GetActorLocation()); }
void AZ1PlayerPawnBase::SetGamePos(const FVector& GamePos) { SetActorLocation(Z1Coords::ToUE(GamePos)); }
double AZ1PlayerPawnBase::GetGameYaw() const { return Z1Coords::YawToGame(GetControlRotation().Yaw); }
double AZ1PlayerPawnBase::GetGamePitch() const { return FMath::DegreesToRadians(FRotator::NormalizeAxis(GetControlRotation().Pitch)); }

bool AZ1PlayerPawnBase::GetViewRay(FVector& OutStart, FVector& OutDir) const
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return false;
	FVector Location;
	FRotator Rotation;
	PC->GetPlayerViewPoint(Location, Rotation);
	OutStart = Z1Coords::ToGame(Location);
	OutDir = Z1Coords::DirToGame(Rotation.Vector());
	return true;
}
