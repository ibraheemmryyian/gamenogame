#include "Core/Z1GameMode.h"
#include "Z1.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1ModuleActor.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Net/Z1NetSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/UObjectHash.h"

namespace
{
	TArray<UClass*> Concrete(UClass* Base)
	{
		TArray<UClass*> Found;
		GetDerivedClasses(Base, Found, true);
		Found.RemoveAll([](const UClass* C) { return C->HasAnyClassFlags(CLASS_Abstract | CLASS_NewerVersionExists); });
		return Found;
	}
}

AZ1GameMode::AZ1GameMode()
{
	DefaultPawnClass = ADefaultPawn::StaticClass();
	PlayerControllerClass = APlayerController::StaticClass();
}

void AZ1GameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	const TArray<UClass*> Pawns = Concrete(AZ1PlayerPawnBase::StaticClass());
	if (Pawns.Num() > 0) DefaultPawnClass = Pawns[0];
}

void AZ1GameMode::StartPlay()
{
	Super::StartPlay();
	UZ1GameSubsystem* Game = UZ1GameSubsystem::Get(this);
	if (!Game) return;

	TArray<AZ1ModuleActor*> Modules;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (UClass* Class : Concrete(AZ1ModuleActor::StaticClass()))
	{
		if (AZ1ModuleActor* Module = GetWorld()->SpawnActor<AZ1ModuleActor>(Class, FTransform::Identity, Params)) Modules.Add(Module);
	}
	Modules.Sort([](const AZ1ModuleActor& A, const AZ1ModuleActor& B) { return A.GetModuleOrder() < B.GetModuleOrder(); });
	for (AZ1ModuleActor* Module : Modules) Game->RegisterModule(Module);
	for (AZ1ModuleActor* Module : Modules) Module->InitModule(*Game);
	UE_LOG(LogZ1, Log, TEXT("z1: %d modules running"), Modules.Num());

	// stand at the gate of Haven until the server says where we really are
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (APawn* Pawn = PC->GetPawn())
		{
			const double X = -516.0 + 50.0, Z = 192.0;
			const double Y = Game->IsWorldLoaded() ? Game->Rules().HeightAt(X, Z) : 20.0;
			if (AZ1PlayerPawnBase* Player = Cast<AZ1PlayerPawnBase>(Pawn)) Player->SetGamePos(FVector(X, Y, Z));
			else Pawn->SetActorLocation(Z1Coords::ToUE(X, Y + 12.0, Z));
			PC->SetControlRotation(Z1Coords::Rot(-UE_DOUBLE_HALF_PI, -0.15));
		}
	}

	Game->OnJoined.AddUObject(this, &AZ1GameMode::HandleJoined);
	if (!FParse::Param(FCommandLine::Get(), TEXT("offline"))) Game->Net()->Connect();
}

void AZ1GameMode::HandleJoined()
{
	UZ1GameSubsystem* Game = UZ1GameSubsystem::Get(this);
	double X = 0, Y = 0, Z = 0;
	if (!Game || !Game->You->TryGetNumberField(TEXT("x"), X) || !Game->You->TryGetNumberField(TEXT("y"), Y) || !Game->You->TryGetNumberField(TEXT("z"), Z)) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (AZ1PlayerPawnBase* Player = Cast<AZ1PlayerPawnBase>(Pawn)) Player->SetGamePos(FVector(X, Y, Z));
	else if (Pawn) Pawn->SetActorLocation(Z1Coords::ToUE(X, Y + 3.0, Z));
}
