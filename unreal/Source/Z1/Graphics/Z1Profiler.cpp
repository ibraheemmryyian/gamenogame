// The z1.Profile console command: stand somewhere, type it, wait a minute. It writes what each part of the picture
// cost to Saved/z1-frame-times.txt, adding to what is there.
#include "Graphics/Z1SkyModule.h"
#include "Graphics/Z1Graphics.h"
#include "Core/Z1GameSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	float ConsoleValue(const TCHAR* Name, float Otherwise)
	{
		const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
		return Variable ? Variable->GetFloat() : Otherwise;
	}

	FAutoConsoleCommandWithWorld Z1ProfileCommand(TEXT("z1.Profile"),
		TEXT("Time each part of the picture and write the costs to Saved/z1-frame-times.txt. Stand still for a minute."),
		FConsoleCommandWithWorldDelegate::CreateStatic([](UWorld* Map)
		{
			for (TActorIterator<AZ1SkyModule> It(Map); It; ++It) It->StartProfile();
		}));
}

void AZ1SkyModule::RunCommands(const std::vector<std::string>& Commands)
{
	for (const std::string& Command : Commands)
	{
		const FString Whole(UTF8_TO_TCHAR(Command.c_str()));
		// show flags are only ever set from the console
		if (Whole.StartsWith(TEXT("ShowFlag.")))
		{
			if (GEngine) GEngine->Exec(GetWorld(), *Whole);
			continue;
		}
		// anything else at the priority it already has: a console command would outrank the settings menu for good
		FString Name, Value;
		if (!Whole.Split(TEXT(" "), &Name, &Value)) continue;
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Name))
		{
			Variable->Set(*Value, static_cast<EConsoleVariableFlags>(Variable->GetFlags() & ECVF_SetByMask));
		}
	}
}

void AZ1SkyModule::StartProfile(const FString& File)
{
	ProfileFile = File.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("z1-frame-times.txt") : File;
	std::vector<std::string> Commands;
	// a capped or synced frame rate would hide every cost under it
	SyncBefore = static_cast<int32>(ConsoleValue(TEXT("r.VSync"), 0.0f));
	CapBefore = ConsoleValue(TEXT("t.MaxFPS"), 0.0f);
	Commands.push_back("r.VSync 0");
	Commands.push_back("t.MaxFPS 0");
	float Percent = ConsoleValue(TEXT("r.ScreenPercentage"), 67.0f);
	if (Percent <= 0.0f) Percent = 100.0f;
	Profile.Start(Percent, Commands);
	RunCommands(Commands);
}

void AZ1SkyModule::UpdateProfile()
{
	if (!Profile.Running()) return;
	std::vector<std::string> Commands;
	const bool bDone = Profile.Tick(FApp::GetDeltaTime(), Commands);
	RunCommands(Commands);
	if (GEngine && Profile.Running())
	{
		GEngine->AddOnScreenDebugMessage(0x5A31, 1.0f, FColor::White, FString::Printf(TEXT("Timing the picture, stand still: %s"), UTF8_TO_TCHAR(Profile.Now().c_str())));
	}
	if (!bDone) return;

	RunCommands({"r.VSync " + std::to_string(SyncBefore), "t.MaxFPS " + std::to_string(static_cast<int>(CapBefore))});
	const UZ1GameSubsystem* Game = GameState();
	const FVector At = Game ? Game->ViewerGamePos() : FVector::ZeroVector;
	const FString Text = FString::Printf(TEXT("== %s  at %.0f, %.0f  hour %.1f  weather '%s'  quality %d\n%s\n"),
		*FDateTime::Now().ToString(), At.X, At.Z, Clock.Hour(),
		*IConsoleManager::Get().FindConsoleVariable(TEXT("z1.Weather"))->GetString(), Z1Graphics::Quality(), UTF8_TO_TCHAR(Profile.Report().c_str()));
	FFileHelper::SaveStringToFile(Text, *ProfileFile, FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);
	UE_LOG(LogTemp, Display, TEXT("%s"), *Text);
	if (GEngine) GEngine->AddOnScreenDebugMessage(0x5A31, 12.0f, FColor::White, FString::Printf(TEXT("Timing done: %s"), *ProfileFile));
}
