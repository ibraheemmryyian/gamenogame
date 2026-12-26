#include "Core/Z1Platform.h"
#include "Z1.h"
#include "Core/Z1GameSubsystem.h"
#include "Net/Z1NetSubsystem.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	FString SavedFile() { return FPaths::ProjectSavedDir() / TEXT("connection.cfg"); }

	/** key=value lines; section headers and comments are skipped */
	TMap<FString, FString> ReadConfig(const FString& File)
	{
		TMap<FString, FString> Out;
		TArray<FString> Lines;
		if (!FFileHelper::LoadFileToStringArray(Lines, *File)) return Out;
		for (const FString& Line : Lines)
		{
			FString Key, Value;
			if (Line.TrimStartAndEnd().StartsWith(TEXT(";")) || !Line.Split(TEXT("="), &Key, &Value)) continue;
			Out.Add(Key.TrimStartAndEnd().ToLower(), Value.TrimStartAndEnd().TrimQuotes());
		}
		return Out;
	}
}

void AZ1Platform::InitModule(UZ1GameSubsystem& Game)
{
	UZ1NetSubsystem* Net = Game.Net();
	FString Ignored;
	bool bHasServer = FParse::Value(FCommandLine::Get(), TEXT("server="), Ignored);
	bool bHasName = FParse::Value(FCommandLine::Get(), TEXT("name="), Ignored);
	for (const FString& File : {FPaths::ProjectDir() / TEXT("z1.cfg"), SavedFile()})
	{
		const TMap<FString, FString> Config = ReadConfig(File);
		const FString* Server = Config.Find(TEXT("server"));
		const FString* Name = Config.Find(TEXT("name"));
		const FString* Password = Config.Find(TEXT("password"));
		if (!bHasServer && Server)
		{
			if (Server->StartsWith(TEXT("ws://")) || Server->StartsWith(TEXT("wss://")))
			{
				Net->Url = *Server;
				bHasServer = true;
				if (Password && Net->Password.IsEmpty()) Net->Password = *Password;
			}
			else UE_LOG(LogZ1, Warning, TEXT("server in %s must start with ws:// or wss://"), *File);
		}
		if (!bHasName && Name && !Name->IsEmpty())
		{
			Net->PlayerName = *Name;
			bHasName = true;
		}
	}

	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		EnableInput(PC);
		if (InputComponent)
		{
			InputComponent->BindAction(TEXT("Debug"), IE_Pressed, this, &AZ1Platform::ToggleStats);
			InputComponent->BindAxis(TEXT("TurnRate"), this, &AZ1Platform::Turn);
			InputComponent->BindAxis(TEXT("LookUpRate"), this, &AZ1Platform::LookUp);
		}
	}
}

void AZ1Platform::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// the right stick turns the camera at a rate; mouse look is the player's own
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) return;
	if (FMath::Abs(TurnRate) > 0.18f) PC->AddYawInput(TurnRate * FMath::Abs(TurnRate) * 70.0f * DeltaSeconds);
	if (FMath::Abs(LookRate) > 0.18f) PC->AddPitchInput(LookRate * FMath::Abs(LookRate) * 50.0f * DeltaSeconds);
}

void AZ1Platform::ToggleStats()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) return;
	bStats = !bStats;
	// these commands toggle, so the same pair turns them off again
	PC->ConsoleCommand(TEXT("stat fps"));
	PC->ConsoleCommand(TEXT("stat unit"));
}

bool AZ1Platform::SaveConnection(const FString& Server, const FString& Name)
{
	const FString Text = FString::Printf(TEXT("[connection]\nserver=%s\nname=%s\n"), *Server, *Name);
	return FFileHelper::SaveStringToFile(Text, *SavedFile());
}
