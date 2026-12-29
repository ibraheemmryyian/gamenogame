// The benchmark (godot/platform/benchmark.gd): the same viewpoints on every PC, a slow full turn at each, every frame
// timed. Run it from the console in Play with z1.Bench, or start with -z1bench (it then quits when done).
// The report is written to unreal/Saved/z1-benchmark-<date>.txt. With -z1bench it then times what each part of the
// picture costs (z1.Profile) at a few of the places, and unreal/Saved/z1-results.txt holds both.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Z1Benchmark.generated.h"

class ACameraActor;

UCLASS()
class Z1_API AZ1Benchmark : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	virtual int32 GetModuleOrder() const override { return 95; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;
	void Start();

private:
	struct FView
	{
		const TCHAR* Name;
		FVector Eye;  // game space
		double Pitch;  // degrees
		double Yaw = 90.0;  // degrees, where the turn starts
		bool bTurn = true;  // false: hold still, for a picture of one thing
	};
	void Finish();
	void TickTiming(float DeltaSeconds);
	void Leave();

	UPROPERTY() TObjectPtr<ACameraActor> Camera;
	TArray<FView> Views;
	TArray<TArray<float>> Frames;  // milliseconds, per view
	int32 Current = 0;
	double Time = 0.0;
	int32 SavedVSync = 0;
	float SavedMaxFps = 0.0f;
	bool bRunning = false;
	bool bQuitAfter = false;
	bool bPending = false;
	int32 Timing = -1;  // the place being timed part by part; -1 when not
	bool bAsked = false;
};
