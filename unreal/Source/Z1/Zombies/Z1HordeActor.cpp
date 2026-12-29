#include "Zombies/Z1HordeActor.h"
#include "Art/Rules/Z1ArtClips.h"
#include "Core/Z1Art.h"
#include "Core/Z1Shapes.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Net/Z1NetSubsystem.h"
#include "Dom/JsonObject.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

static FAutoConsoleCommandWithWorldAndArgs GZ1HordeDemo(
	TEXT("z1.HordeDemo"),
	TEXT("z1.HordeDemo <count>: draw a pretend horde in front of the camera, no server needed."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World) return;
		const int32 Count = Args.Num() ? FCString::Atoi(*Args[0]) : 500;
		AZ1HordeActor* Horde = nullptr;
		for (TActorIterator<AZ1HordeActor> It(World); It; ++It) { Horde = *It; break; }
		if (Horde) Horde->StartDemo(FMath::Clamp(Count, 0, 20000));
	}));

AZ1HordeActor::AZ1HordeActor()
{
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

UInstancedStaticMeshComponent* AZ1HordeActor::MakeBatch(UStaticMesh* Mesh, const FLinearColor& Color, bool bShadows)
{
	UInstancedStaticMeshComponent* C = Z1Art::Instances(this, Mesh, Color, false, bShadows);
	C->SetNumCustomDataFloats(CustomFloats);
	C->SetCanEverAffectNavigation(false);
	return C;
}

void AZ1HordeActor::InitModule(UZ1GameSubsystem& Game)
{
	const FLinearColor Cloth(0.09f, 0.11f, 0.08f), Skin(0.22f, 0.27f, 0.18f);
	NearBodies = MakeBatch(Z1Shapes::Person(z1::models::Figure::Whole), Cloth, true);
	NearHeads = MakeBatch(Z1Art::Sphere(), Skin, true);
	FarBodies = MakeBatch(Z1Shapes::Person(z1::models::Figure::Whole), Cloth, false);
	FarHeads = MakeBatch(Z1Art::Sphere(), Skin, false);
	CrowdBodies = MakeBatch(Z1Shapes::Person(z1::models::Figure::Whole), Cloth, false);

	Z1Characters::Load(TEXT("Zombies"), TEXT("zombie_"), 10, ZombieArt);

	Game.Net()->OnZombies.AddUObject(this, &AZ1HordeActor::HandleZombies);
	Game.Net()->OnSwarm.AddUObject(this, &AZ1HordeActor::HandleSwarm);
	Game.OnMessage.AddUObject(this, &AZ1HordeActor::HandleMessage);

	FParse::Value(FCommandLine::Get(), TEXT("hordedemo="), DemoCount);
	if (DemoCount > 0) StartDemo(FMath::Min(DemoCount, 20000));
}

void AZ1HordeActor::HandleZombies(const z1::ZombieSnapshot& Snapshot)
{
	if (!Demo.Num()) Sim.Apply(Snapshot, FPlatformTime::Seconds());
}

void AZ1HordeActor::HandleSwarm(const z1::SwarmFrame& Frame)
{
	if (Demo.Num()) return;
	Sim.ApplySwarm(Frame, FPlatformTime::Seconds());
	CrowdTimer = 0;
}

void AZ1HordeActor::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	double Id = -1, X = 0, Y = 0, Z = 0, Yaw = 0;
	if (Type == TEXT("welcome")) { BodyLanguage.Clear(); return; }
	if (Type == TEXT("blood"))
	{
		// which way the blow went: a body that just died falls with it, a living one jolts
		double Dx = 0, Dz = 0;
		bool bHead = false;
		if (!Message->TryGetNumberField(TEXT("x"), X) || !Message->TryGetNumberField(TEXT("z"), Z)) return;
		Message->TryGetNumberField(TEXT("dx"), Dx);
		Message->TryGetNumberField(TEXT("dz"), Dz);
		Message->TryGetBoolField(TEXT("head"), bHead);
		const float Hx = static_cast<float>(X), Hz = static_cast<float>(Z), Ax = static_cast<float>(Dx), Az = static_cast<float>(Dz);
		if (!Sim.FallAway(Hx, Hz, Ax, Az)) BodyLanguage.Hit(Instances, Hx, Hz, Ax, Az, bHead, FPlatformTime::Seconds());
		return;
	}
	if (Type == TEXT("sound"))
	{
		FString Kind;
		if (Message->TryGetStringField(TEXT("k"), Kind) && Kind == TEXT("door_bash")
			&& Message->TryGetNumberField(TEXT("x"), X) && Message->TryGetNumberField(TEXT("z"), Z))
			BodyLanguage.Bash(Instances, static_cast<float>(X), static_cast<float>(Z), FPlatformTime::Seconds());
		return;
	}
	if (Type != TEXT("zdead")) return;
	if (!Message->TryGetNumberField(TEXT("id"), Id) || Id < 0) return;
	Message->TryGetNumberField(TEXT("x"), X);
	Message->TryGetNumberField(TEXT("y"), Y);
	Message->TryGetNumberField(TEXT("z"), Z);
	Message->TryGetNumberField(TEXT("yaw"), Yaw);
	Sim.Kill(static_cast<int32>(Id), static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z), static_cast<float>(Yaw));
}

// Poses for the placeholder shapes, standing in for animation: crawlers lie flat, the dead topple,
// attacks and lunges lean in, a stagger rocks back.
void AZ1HordeActor::Add(const z1::HordeInstance& I, const z1::Motion& M, FBatch& Body, FBatch& Head) const
{
	using z1::EZClip;
	float Lean = 0.f;       // degrees forward
	float Bob = 0.f;        // metres
	const float Swing = FMath::Sin(I.ClipFraction * PI);
	switch (I.Clip)
	{
	case EZClip::Crawl: Lean = 82.f; break;
	case EZClip::Die1: Lean = 90.f * FMath::Min(1.f, I.ClipFraction * 1.4f); break;
	case EZClip::Die2: Lean = -90.f * FMath::Min(1.f, I.ClipFraction * 1.4f); break;
	case EZClip::Fall: Lean = -85.f * I.ClipFraction; break;
	case EZClip::GetUp: Lean = -85.f * (1.f - I.ClipFraction); break;
	case EZClip::Attack1:
	case EZClip::Attack2: Lean = 28.f * Swing; break;
	case EZClip::Lunge: Lean = 45.f * Swing; break;
	case EZClip::Stagger: Lean = -22.f * Swing; break;
	case EZClip::Run: Lean = 16.f; Bob = 0.07f * FMath::Abs(FMath::Sin(I.ClipFraction * 2.f * PI)); break;
	case EZClip::Jog: Lean = 10.f; Bob = 0.05f * FMath::Abs(FMath::Sin(I.ClipFraction * 2.f * PI)); break;
	case EZClip::Walk1:
	case EZClip::Walk2:
	case EZClip::Limp: Lean = 7.f; Bob = 0.03f * FMath::Abs(FMath::Sin(I.ClipFraction * 2.f * PI)); break;
	default: break;
	}

	const float S = I.Scale;
	const FQuat Facing = FRotator(0.0, Z1Coords::YawToUE(I.Yaw), 0.0).Quaternion();
	// pitching the nose down is a negative pitch in Unreal
	const bool bFlat = FMath::Abs(Lean) > 60.f;   // lying down, by its clip
	const FQuat Rotation = Facing * FRotator(-(Lean + M.Lean), M.Twist, M.Roll).Quaternion();
	const FVector Up = Rotation.GetUpVector();
	const FVector Feet = Z1Coords::ToUE(I.X, I.Y + Bob + M.Height + (bFlat ? 0.2f : 0.f), I.Z)
		+ Facing.GetForwardVector() * (100.0 * M.Forward);

	// engine shapes are 100 units across: a 0.45 x 0.3 x 1.45 m body and a 0.26 m head
	Body.Transforms.Emplace(Rotation, Feet + Up * (72.5 * S), FVector(0.30 * S * M.Width, 0.45 * S * M.Width, 1.45 * S));
	Head.Transforms.Emplace(Rotation, Feet + Up * (160.0 * S), FVector(0.26 * S));
	const float Data[CustomFloats] = {I.Row0, I.Row1, I.RowT, I.PrevRow, I.PrevWeight, I.Seed};
	Body.Custom.Append(Data, CustomFloats);
	Head.Custom.Append(Data, CustomFloats);
}

// Instance counts only grow: spare ones are scaled to nothing, so a changing horde never rebuilds.
void AZ1HordeActor::Flush(UInstancedStaticMeshComponent* Component, FBatch& Batch)
{
	const int32 Used = Batch.Transforms.Num();
	const int32 Have = Component->GetInstanceCount();
	const FTransform Hidden(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
	if (Used < Have)
	{
		Batch.Transforms.Reserve(Have);
		while (Batch.Transforms.Num() < Have) Batch.Transforms.Add(Hidden);
	}
	else if (Used > Have)
	{
		TArray<FTransform> More;
		More.Init(Hidden, FMath::Max(Used - Have, 64));
		Component->AddInstances(More, false, true);
		while (Batch.Transforms.Num() < Component->GetInstanceCount()) Batch.Transforms.Add(Hidden);
	}
	if (Batch.Transforms.Num() == 0) return;
	Component->BatchUpdateInstancesTransforms(0, Batch.Transforms, true, false, true);
	for (int32 Index = 0; Index < Used; ++Index)
	{
		Component->SetCustomData(Index, TArrayView<const float>(&Batch.Custom[Index * CustomFloats], CustomFloats), false);
	}
	Component->MarkRenderStateDirty();
}

void AZ1HordeActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager || !NearBodies) return;
	const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
	const double Now = FPlatformTime::Seconds();
	if (Demo.Num()) TickDemo(Now, Camera, PC->PlayerCameraManager->GetCameraRotation().Vector());

	const FVector Eye = Z1Coords::ToGame(Camera);
	const float Cx = Eye.X, Cy = Eye.Y, Cz = Eye.Z;
	Sim.Settings().LodScale = LodScale;
	Sim.Settings().CrowdBudget = CrowdBudget;
	Sim.Step(DeltaSeconds, Now, Cx, Cy, Cz, Instances);
	Sim.TakeLunges();   // the sound folder hears lunges from the snapshots itself

	Motions.clear();
	Motions.reserve(Instances.size());
	// where you stand, which in third person is a few metres ahead of the camera
	const UZ1GameSubsystem* Session = GameState();
	const FVector Feet = Session && Session->LocalPlayer.IsValid() ? Session->LocalPlayer->GetGamePos() : Eye;
	for (const z1::HordeInstance& I : Instances)
	{
		z1::Motion M = BodyLanguage.Step(I, Now);
		z1::Menace(M, I, static_cast<float>(Feet.X), static_cast<float>(Feet.Z), Now);
		Motions.push_back(M);
	}
	if (Now >= ForgetAt) { ForgetAt = Now + 1.0; BodyLanguage.Forget(Now); }

	TSet<int32> Dressed;
	DressNearest(DeltaSeconds, Eye, Dressed);

	FBatch NearBody, NearHead, FarBody, FarHead;
	for (size_t Index = 0; Index < Instances.size(); ++Index)
	{
		const z1::HordeInstance& I = Instances[Index];
		if (Dressed.Contains(I.Id)) continue;
		if (I.CastShadow) Add(I, Motions[Index], NearBody, NearHead);
		else Add(I, Motions[Index], FarBody, FarHead);
	}
	Flush(NearBodies, NearBody);
	Flush(NearHeads, NearHead);
	Flush(FarBodies, FarBody);
	Flush(FarHeads, FarHead);
	Shown = static_cast<int32>(Instances.size());

	// the far crowd moves slowly: rebuilding it a few times a second is enough
	CrowdTimer -= DeltaSeconds;
	if (CrowdTimer <= 0)
	{
		CrowdTimer = 0.4;
		std::function<float(float, float)> Height;
		UZ1GameSubsystem* Game = GameState();
		if (Game && Game->IsWorldLoaded()) Height = [Game](float X, float Z) { return static_cast<float>(Game->Rules().HeightAt(X, Z)); };
		Sim.BuildCrowd(Now, Cx, Cz, Height, Crowd);
		FBatch Body, Head;
		const z1::Motion Still;   // too far off to see how anyone carries themselves
		for (const z1::HordeInstance& I : Crowd) Add(I, Still, Body, Head);
		// no heads: past 255 m one is under two pixels, and thousands of spheres cost a small GPU dearly
		Flush(CrowdBodies, Body);
	}
}

void AZ1HordeActor::DressNearest(float DeltaSeconds, const FVector& Eye, TSet<int32>& Dressed)
{
	if (ZombieArt.Num() == 0) return;
	TArray<TPair<float, const z1::HordeInstance*>> Near;
	for (const z1::HordeInstance& I : Instances)
	{
		const float Squared = FMath::Square(I.X - static_cast<float>(Eye.X)) + FMath::Square(I.Z - static_cast<float>(Eye.Z));
		if (Squared < FMath::Square(DressedDistance)) Near.Emplace(Squared, &I);
	}
	Near.Sort([](const TPair<float, const z1::HordeInstance*>& A, const TPair<float, const z1::HordeInstance*>& B) { return A.Key < B.Key; });
	if (Near.Num() > MaxDressed) Near.SetNum(MaxDressed);
	for (const TPair<float, const z1::HordeInstance*>& Pair : Near) Dressed.Add(Pair.Value->Id);

	// free the bodies of zombies that left, so that newcomers can wear them
	TArray<bool> Used;
	Used.Init(false, Bodies.Num());
	for (auto It = Worn.CreateIterator(); It; ++It)
	{
		if (!Dressed.Contains(It->Key)) It.RemoveCurrent();
		else if (Used.IsValidIndex(It->Value.Slot)) Used[It->Value.Slot] = true;
	}

	for (const TPair<float, const z1::HordeInstance*>& Pair : Near)
	{
		const z1::HordeInstance& I = *Pair.Value;
		FWorn& W = Worn.FindOrAdd(I.Id);
		if (W.Slot == INDEX_NONE)
		{
			W.Slot = Used.Find(false);
			if (W.Slot == INDEX_NONE) { W.Slot = Bodies.AddDefaulted(); Used.Add(false); }
			Used[W.Slot] = true;
			W.Phase = I.Seed;
			W.Last = FVector2f(I.X, I.Z);
		}
		FZ1CharacterBody& Body = Bodies[W.Slot];
		const int32 Look = FMath::Abs(I.Variant) % ZombieArt.Num();
		Z1Characters::Wear(this, Body, ZombieArt, Look);

		const z1::Motion& M = Motions[static_cast<size_t>(&I - Instances.data())];
		const float Stride = z1::TraitsOf(I.Id).Stride;
		const z1::art::ZombiePlay Play = z1::art::PlayFor(I.Clip);
		float Fraction = I.ClipFraction;
		if (Play.CycleMetres > 0.f)
		{
			const float Metres = FVector2f::Distance(W.Last, FVector2f(I.X, I.Z));
			// the clip's own length of stride; a body's own differs only a little, or its feet would slide
			const float Loop = z1::LoopMetres(Play.Clip, Z1Characters::Length(ZombieArt, Look, Play.Clip), Play.CycleMetres);
			const float Own = 1.f + (Stride - 1.f) * 0.25f;
			W.Phase = z1::art::AdvanceGait(W.Phase, Metres * M.GaitRate, Loop * I.Scale * Own, DeltaSeconds);
			Fraction = W.Phase;
		}
		else if (Play.Timed)
		{
			const float Seconds = Z1Characters::Length(ZombieArt, Look, Play.Clip);
			if (Seconds > 0.f) W.Phase = FMath::Frac(W.Phase + DeltaSeconds / (Seconds * Stride));
			Fraction = W.Phase;
		}
		W.Last = FVector2f(I.X, I.Z);
		Z1Characters::Pose(Body, ZombieArt, M.Clip ? M.Clip : Play.Clip, M.Clip ? M.ClipAt : Fraction);

		USkeletalMeshComponent* Component = Body.Component;
		// lean and roll are in the direction it faces; the mesh's own turn goes on after
		const FQuat Facing = FRotator(0.0, Z1Coords::YawToUE(I.Yaw), 0.0).Quaternion();
		const FQuat Turned = Facing * FRotator(-M.Lean, M.Twist, M.Roll).Quaternion()
			* FRotator(0.0, Z1Characters::MeshYaw(), 0.0).Quaternion();
		const FVector At = Z1Coords::ToUE(I.X, I.Y + M.Height, I.Z) + Facing.GetForwardVector() * (100.0 * M.Forward);
		Component->SetWorldLocationAndRotation(At, Turned);
		Component->SetWorldScale3D(FVector(I.Scale * M.Width, I.Scale * M.Width, I.Scale));
		Component->SetCastShadow(I.CastShadow);
		Component->SetVisibility(true);
	}

	for (int32 Slot = 0; Slot < Bodies.Num(); ++Slot)
	{
		if (!Used[Slot] && Bodies[Slot].Component) Bodies[Slot].Component->SetVisibility(false);
	}
}

void AZ1HordeActor::StartDemo(int32 Count)
{
	Sim.Clear();
	Demo.Reset();
	DemoYaw = 0;
	DemoOriginX = DemoOriginY = DemoOriginZ = 0;
	DemoTimer = 0;
	for (int32 I = 0; I < Count; ++I)
	{
		// a disc of bodies, ~1.2 m apart
		const float A = I * 2.399f, R = 1.f + FMath::Sqrt(static_cast<float>(I)) * 0.7f;
		Demo.Add({FMath::Cos(A) * R, FMath::Sin(A) * R, I % 10, static_cast<float>(I)});
	}
}

void AZ1HordeActor::TickDemo(double Now, const FVector& Camera, const FVector& Forward)
{
	if (Now - DemoTimer < 0.1) return;
	if (DemoTimer == 0)
	{
		// set the horde down once, ahead of wherever the camera is looking
		const FVector Flat = Forward.GetSafeNormal2D();
		const FVector Centre = Camera + Flat * (800.0 + 70.0 * FMath::Sqrt(static_cast<float>(Demo.Num())));
		const FVector Ahead = Z1Coords::ToGame(Centre), Eye = Z1Coords::ToGame(Camera);
		DemoOriginX = Ahead.X; DemoOriginZ = Ahead.Z;
		DemoOriginY = Eye.Y - 1.7f;
		DemoYaw = FMath::Atan2(Eye.X - Ahead.X, Eye.Z - Ahead.Z);
	}
	DemoTimer = Now;

	z1::ZombieSnapshot S;
	S.Time = Now;
	S.Full = true;
	S.List.reserve(Demo.Num());
	const float Fx = FMath::Sin(DemoYaw), Fz = FMath::Cos(DemoYaw);
	for (int32 I = 0; I < Demo.Num(); ++I)
	{
		FDemoBody& D = Demo[I];
		z1::ZombieRec R{};
		R.Id = I;
		float Speed = 0.7f;
		switch (D.Kind)
		{
		case 4: Speed = 3.6f; R.Type = z1::Zt::RUNNER; R.State = z1::Zs::CHASE; break;
		case 5: Speed = 0.f; R.State = z1::Zs::ATTACK; break;
		case 6: Speed = 0.f; R.State = FMath::Fmod(Now + D.Phase, 3.0) < 0.9 ? z1::Zs::STAGGER : z1::Zs::ALERT; break;
		case 7: Speed = 0.5f; R.Type = z1::Zt::CRAWLER; R.State = z1::Zs::WANDER; break;
		case 8: Speed = 2.2f; R.State = z1::Zs::CHASE; break;
		case 9: Speed = 0.3f; R.State = z1::Zs::CHASE;
			R.Flags = FMath::Fmod(Now + D.Phase, 2.5) < 0.55 ? z1::ZombieFlagLunge : 0; break;
		default: R.State = z1::Zs::WANDER; break;
		}
		D.X += Fx * Speed * 0.1f;
		D.Z += Fz * Speed * 0.1f;
		if (D.X * Fx + D.Z * Fz > 15.f) { D.X -= Fx * 30.f; D.Z -= Fz * 30.f; }
		R.X = DemoOriginX + D.X;
		R.Z = DemoOriginZ + D.Z;
		UZ1GameSubsystem* Game = GameState();
		R.Y = Game && Game->IsWorldLoaded() ? static_cast<float>(Game->Rules().HeightAt(R.X, R.Z)) : DemoOriginY;
		R.Yaw = DemoYaw;
		R.Speed = Speed;
		S.List.push_back(R);
	}
	Sim.Apply(S, Now);
	// now and then one of them takes a shot, to show the flinch
	if (FMath::FRand() < 0.2f && !S.List.empty())
	{
		const z1::ZombieRec& R = S.List[FMath::RandRange(0, static_cast<int32>(S.List.size()) - 1)];
		BodyLanguage.Hit(Instances, R.X, R.Z, -Fx, -Fz, FMath::FRand() < 0.3f, Now);
	}
}
