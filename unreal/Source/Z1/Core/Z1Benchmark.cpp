#include "Core/Z1Benchmark.h"
#include "Z1.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Graphics/Z1SkyModule.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
	constexpr double Warmup = 4.0;    // at each view: shaders compile and the ground sharpens
	constexpr double Measured = 8.0;  // then one full turn, timed
	constexpr double BeforeTiming = 6.0;  // settling before each part-by-part timing

	/** where the parts are timed, as entries of the benchmark's own views, and under what sky */
	struct FTimed { const TCHAR* View; const TCHAR* Hour; const TCHAR* Weather; };
	const FTimed TimedPlaces[] = {
		{TEXT("downtown street"), TEXT("14"), TEXT("clear")},
		{TEXT("forest"), TEXT("14"), TEXT("clear")},
		{TEXT("downtown street"), TEXT("22"), TEXT("rain")},
	};
	const TCHAR* const ResultsName = TEXT("z1-results.txt");

	void SetNow(const TCHAR* Name, const TCHAR* Value)
	{
		// at the priority it has: the test run may have set it from the command line
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Variable->Set(Value, static_cast<EConsoleVariableFlags>(Variable->GetFlags() & ECVF_SetByMask));
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GZ1Bench(
		TEXT("z1.Bench"),
		TEXT("z1.Bench: fly the benchmark views and write the frame times to Saved/."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World) return;
			for (TActorIterator<AZ1Benchmark> It(World); It; ++It) { It->Start(); break; }
		}));
}

void AZ1Benchmark::InitModule(UZ1GameSubsystem& Game)
{
	if (FParse::Param(FCommandLine::Get(), TEXT("z1bench")))
	{
		bQuitAfter = true;
		bPending = true;  // from the first tick: there is no player to take the view from yet
	}
}

void AZ1Benchmark::Start()
{
	UZ1GameSubsystem* Game = GameState();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (bRunning || !Game || !PC || !Game->IsWorldLoaded()) return;
	const z1::World& Rules = Game->Rules();

	auto At = [&Rules](double X, double Z, double Above) { return FVector(X, Rules.HeightAt(X, Z) + Above, Z); };

	// the highest hill, sampled every 8 m
	FVector Hill(0.0, -1e9, 0.0);
	for (int32 X = -z1::MAP_HALF + 16; X < z1::MAP_HALF - 16; X += 8)
	{
		for (int32 Z = -z1::MAP_HALF + 16; Z < z1::MAP_HALF - 16; Z += 8)
		{
			const double H = Rules.HeightAt(X, Z);
			if (H > Hill.Y) Hill = FVector(X, H, Z);
		}
	}
	// the 64 m square with the most trees
	TMap<FIntPoint, int32> Count;
	FIntPoint Densest(0, 0);
	int32 Most = 0;
	for (const z1::Tree& Tree : Rules.Trees)
	{
		const FIntPoint Cell(FMath::FloorToInt(Tree.X / 64.0), FMath::FloorToInt(Tree.Z / 64.0));
		const int32 N = ++Count.FindOrAdd(Cell);
		if (N > Most) { Most = N; Densest = Cell; }
	}

	Views.Reset();
	Views.Add({TEXT("haven"), At(-466.0, 192.0, 8.0), -8.0});
	Views.Add({TEXT("hilltop"), Hill + FVector(0.0, 2.5, 0.0), -3.0});
	// the streets either side of the hospital block, between the towers
	Views.Add({TEXT("downtown street"), At(-4.0, -46.0, 2.0), 8.0});
	Views.Add({TEXT("forest"), At(Densest.X * 64.0 + 32.0, Densest.Y * 64.0 + 32.0, 2.5), 0.0});
	Views.Add({TEXT("lake"), At(Game->Data().LakeCentre.X, Game->Data().LakeCentre.Y, 14.0), -8.0});
	Views.Add({TEXT("whole map"), FVector(0.0, 480.0, -690.0), -35.0});
	// with -z1shots, also still pictures of the downtown block of buildings 4 to 7 (x -147..-89, z -151..-93)
	if (FParse::Param(FCommandLine::Get(), TEXT("z1shots")))
	{
		Views.Add({TEXT("block nw corner"), At(-156.0, -160.0, 1.7), 10.0, 45.0, false});
		Views.Add({TEXT("block ne corner"), At(-80.0, -160.0, 1.7), 10.0, 135.0, false});
		Views.Add({TEXT("block se corner"), At(-80.0, -84.0, 1.7), 10.0, -135.0, false});
		Views.Add({TEXT("block sw corner"), At(-156.0, -84.0, 1.7), 10.0, -45.0, false});
		Views.Add({TEXT("block shop"), At(-80.0, -142.0, 1.7), 4.0, 180.0, false});
		Views.Add({TEXT("block hardware"), At(-80.0, -101.0, 1.7), 4.0, 180.0, false});
		Views.Add({TEXT("block wall close"), At(-153.0, -143.0, 1.7), 15.0, 0.0, false});
		Views.Add({TEXT("block above"), At(-60.0, -60.0, 45.0), -28.0, -133.0, false});
	}
	Frames.Reset();
	Frames.SetNum(Views.Num());

	if (!Camera) Camera = GetWorld()->SpawnActor<ACameraActor>();
	if (!Camera) return;
	Camera->GetCameraComponent()->SetFieldOfView(100.0f);
	PC->SetViewTarget(Camera);

	IConsoleVariable* VSync = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync"));
	IConsoleVariable* MaxFps = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"));
	SavedVSync = VSync ? VSync->GetInt() : 0;
	SavedMaxFps = MaxFps ? MaxFps->GetFloat() : 0.0f;
	PC->ConsoleCommand(TEXT("r.VSync 0"));
	PC->ConsoleCommand(TEXT("t.MaxFPS 0"));

	Current = 0;
	Time = 0.0;
	bRunning = true;
}

void AZ1Benchmark::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bPending)
	{
		Start();
		bPending = !bRunning;
	}
	UZ1GameSubsystem* Game = GameState();
	if (!bRunning || !Game || !Camera) return;
	if (Timing >= 0)
	{
		TickTiming(DeltaSeconds);
		return;
	}
	const FView& View = Views[Current];
	Time += DeltaSeconds;
	const double Turn = View.bTurn ? FMath::Max(0.0, Time - Warmup) / Measured * 360.0 : 0.0;
	Camera->SetActorLocationAndRotation(Z1Coords::ToUE(View.Eye), FRotator(View.Pitch, View.Yaw + Turn, 0.0));
	Game->ViewerOverride = View.Eye;  // ground, interiors and grass follow the camera, not the player
	// with -z1shots, one picture of each view once it has settled (Saved/Screenshots/z1-<view>.png)
	if (Time > Warmup && Time - DeltaSeconds <= Warmup && FParse::Param(FCommandLine::Get(), TEXT("z1shots")))
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots") / FString::Printf(TEXT("z1-%s.png"), View.Name), false, false);
	}
	else if (Time > Warmup) Frames[Current].Add(DeltaSeconds * 1000.0f);
	if (Time < Warmup + Measured) return;
	Time = 0.0;
	if (++Current >= Views.Num()) Finish();
}

void AZ1Benchmark::Finish()
{
	UZ1GameSubsystem* Game = GameState();
	FVector2D Size(0.0, 0.0);
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
	FString Report = FString::Printf(TEXT("z1 benchmark, %s\n%s, %d x %d%s\n\n"), *FDateTime::Now().ToString(),
		*FPlatformMisc::GetPrimaryGPUBrand(), static_cast<int32>(Size.X), static_cast<int32>(Size.Y),
		GIsEditor ? TEXT(", inside the editor (a packaged or standalone game is faster)") : TEXT(""));
	for (int32 I = 0; I < Views.Num(); ++I)
	{
		TArray<float>& Ms = Frames[I];
		if (Ms.Num() == 0) continue;
		Ms.Sort();
		double Sum = 0.0;
		for (const float Value : Ms) Sum += Value;
		const float Slow = Ms[FMath::Min(Ms.Num() - 1, Ms.Num() * 99 / 100)];
		Report += FString::Printf(TEXT("%-16s %6.1f fps average, %6.1f fps in the slowest 1%%, worst frame %.1f ms\n"), Views[I].Name,
			1000.0 * Ms.Num() / Sum, 1000.0 / Slow, Ms.Last());
	}
	const FString File = FPaths::ProjectSavedDir() / FString::Printf(TEXT("z1-benchmark-%s.txt"), *FDateTime::Now().ToString());
	FFileHelper::SaveStringToFile(Report, *File);
	// a fresh copy under one name, which the part-by-part timings are added to
	FFileHelper::SaveStringToFile(Report + TEXT("\n"), *(FPaths::ProjectSavedDir() / ResultsName));
	UE_LOG(LogZ1, Display, TEXT("%s"), *Report);
	if (Game) Game->OnToast.Broadcast(FString::Printf(TEXT("Benchmark written to %s"), *File), FString());

	// a test run goes on by itself to time the parts; from the console it stops here
	if (bQuitAfter)
	{
		Timing = 0;
		Time = 0.0;
		bAsked = false;
		return;
	}
	Leave();
}

void AZ1Benchmark::TickTiming(float DeltaSeconds)
{
	UZ1GameSubsystem* Game = GameState();
	AZ1SkyModule* Sky = nullptr;
	for (TActorIterator<AZ1SkyModule> It(GetWorld()); It; ++It) { Sky = *It; break; }
	if (!Sky || Timing >= static_cast<int32>(UE_ARRAY_COUNT(TimedPlaces)))
	{
		Leave();
		return;
	}
	const FTimed& Place = TimedPlaces[Timing];
	const FView* View = Views.FindByPredicate([&Place](const FView& V) { return FCString::Strcmp(V.Name, Place.View) == 0; });
	if (View)
	{
		Camera->SetActorLocationAndRotation(Z1Coords::ToUE(View->Eye), FRotator(View->Pitch, View->Yaw, 0.0));
		Game->ViewerOverride = View->Eye;
	}
	if (!bAsked)
	{
		if (Time == 0.0)
		{
			SetNow(TEXT("z1.Hour"), Place.Hour);
			SetNow(TEXT("z1.Weather"), Place.Weather);
		}
		Time += DeltaSeconds;
		if (Time < BeforeTiming) return;
		Sky->StartProfile(FPaths::ProjectSavedDir() / ResultsName);
		bAsked = true;
		return;
	}
	if (Sky->IsProfiling()) return;
	++Timing;
	Time = 0.0;
	bAsked = false;
}

void AZ1Benchmark::Leave()
{
	bRunning = false;
	Timing = -1;
	UZ1GameSubsystem* Game = GameState();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (Game) Game->ViewerOverride.Reset();

	if (PC)
	{
		PC->ConsoleCommand(FString::Printf(TEXT("r.VSync %d"), SavedVSync));
		PC->ConsoleCommand(FString::Printf(TEXT("t.MaxFPS %f"), SavedMaxFps));
		if (APawn* Pawn = PC->GetPawn()) PC->SetViewTarget(Pawn);
	}
	if (bQuitAfter && PC) PC->ConsoleCommand(TEXT("quit"));
}
