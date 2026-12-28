#include "Z1PlayerActors.h"
#include "Art/Rules/Z1ArtClips.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Z1Art.h"
#include "Core/Z1Shapes.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/Scene.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Net/Z1NetSubsystem.h"
#include "Weapons/Z1HeldItemComponent.h"
#include "Z1Constants.h"
#include "Z1PlayerPawn.h"

namespace
{
	constexpr double Z1RenderDelay = 0.12; // seconds behind the newest snapshot
}

void AZ1PlayerActors::InitModule(UZ1GameSubsystem& Game)
{
	Z1Characters::Load(TEXT("Characters"), TEXT("survivor_"), 5, SurvivorArt);
	Game.Net()->OnActors.AddUObject(this, &AZ1PlayerActors::HandleActors);
	Game.Net()->OnZombies.AddUObject(this, &AZ1PlayerActors::HandleZombies);
	Game.OnMessage.AddUObject(this, &AZ1PlayerActors::HandleMessage);
}

FZ1PersonView AZ1PlayerActors::MakePerson(const z1::ActorRec& Rec)
{
	FZ1PersonView View;
	View.Root = NewObject<USceneComponent>(this);
	View.Root->SetupAttachment(GetRootComponent());
	View.Root->RegisterComponent();

	View.Held = NewObject<UZ1HeldItemComponent>(this);
	View.Held->SetupAttachment(View.Root);
	View.Held->RegisterComponent();
	View.Held->SetRelativeLocation(FVector(30, 22, 120));

	if (SurvivorArt.Num() > 0)
	{
		Z1Characters::Wear(this, View.Body, SurvivorArt, FMath::Abs(Rec.Id) % SurvivorArt.Num());
		View.Body.Component->AttachToComponent(View.Root, FAttachmentTransformRules::KeepRelativeTransform);
		Z1Characters::Pose(View.Body, SurvivorArt, "idle", 0.f);
		return View;
	}

	const FLinearColor Coat = (Rec.Flags & z1::Af::HOSTILE) ? FLinearColor(0.2f, 0.03f, 0.02f)
		: (Rec.Flags & z1::Af::NPC) ? FLinearColor(0.09f, 0.07f, 0.03f) : FLinearColor(0.03f, 0.07f, 0.14f);
	UStaticMeshComponent* Torso = Z1Art::Part(this, Z1Shapes::Person(z1::models::Figure::Upper), Coat);
	Torso->AttachToComponent(View.Root, FAttachmentTransformRules::KeepRelativeTransform);
	Torso->SetRelativeLocation(FVector(0, 0, 75));
	Torso->SetRelativeScale3D(FVector(0.4, 0.5, 1.5));
	UStaticMeshComponent* Legs = Z1Art::Part(this, Z1Shapes::Person(z1::models::Figure::Lower), Coat * 0.45f);
	Legs->AttachToComponent(View.Root, FAttachmentTransformRules::KeepRelativeTransform);
	Legs->SetRelativeLocation(FVector(0, 0, 75));
	Legs->SetRelativeScale3D(FVector(0.4, 0.5, 1.5));
	UStaticMeshComponent* Hair = Z1Art::Part(this, Z1Shapes::Hair(), FLinearColor(0.02f, 0.012f, 0.006f));
	Hair->AttachToComponent(View.Root, FAttachmentTransformRules::KeepRelativeTransform);
	Hair->SetRelativeLocation(FVector(0, 0, 163));
	Hair->SetRelativeScale3D(FVector(0.24));
	UStaticMeshComponent* Head = Z1Art::Part(this, Z1Art::Sphere(), FLinearColor(0.33f, 0.18f, 0.12f));
	Head->AttachToComponent(View.Root, FAttachmentTransformRules::KeepRelativeTransform);
	Head->SetRelativeLocation(FVector(0, 0, 163));
	Head->SetRelativeScale3D(FVector(0.24));
	return View;
}

void AZ1PlayerActors::RemovePerson(int32 Id)
{
	if (FZ1PersonView* View = People.Find(Id))
	{
		if (View->Held) View->Held->SetItem(FString());
		if (View->Root)
		{
			TArray<USceneComponent*> Below;
			View->Root->GetChildrenComponents(true, Below);
			for (USceneComponent* Part : Below) Part->DestroyComponent();
			View->Root->DestroyComponent();
		}
		People.Remove(Id);
	}
	Samples.Remove(Id);
}

void AZ1PlayerActors::HandleActors(const z1::ActorSnapshot& Snapshot)
{
	const double Ours = GetWorld()->GetTimeSeconds();
	const double Now = Snapshot.Time - Ours;
	if (!bHaveOffset || FMath::Abs(Now - Offset) > 1.0) { Offset = Now; bHaveOffset = true; }
	else Offset += (Now - Offset) * 0.05;

	TSet<int32> Seen;
	for (const z1::ActorRec& Rec : Snapshot.List)
	{
		Seen.Add(Rec.Id);
		TArray<FSample>& Track = Samples.FindOrAdd(Rec.Id);
		Track.Add({ Snapshot.Time, Rec });
		if (Track.Num() > 8) Track.RemoveAt(0);
		if (!People.Contains(Rec.Id)) People.Add(Rec.Id, MakePerson(Rec));
	}
	// a snapshot is complete: whoever is missing from it has gone
	TArray<int32> Gone;
	for (const auto& Pair : People)
		if (!Seen.Contains(Pair.Key)) Gone.Add(Pair.Key);
	for (const int32 Id : Gone) RemovePerson(Id);
}

void AZ1PlayerActors::HandleZombies(const z1::ZombieSnapshot& Snapshot)
{
	if (Snapshot.Full) Zombies.Reset();
	for (const z1::ZombieRec& Rec : Snapshot.List) Zombies.Add(Rec.Id, Rec);
}

void AZ1PlayerActors::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	double Id = 0;
	if (Type == TEXT("welcome"))
	{
		TArray<int32> All;
		People.GetKeys(All);
		for (const int32 Key : All) RemovePerson(Key);
		Zombies.Reset();
		bHaveOffset = false;
	}
	else if (Type == TEXT("actorGone") && Message->TryGetNumberField(TEXT("id"), Id)) RemovePerson(static_cast<int32>(Id));
	else if (Type == TEXT("zdead") && Message->TryGetNumberField(TEXT("id"), Id)) Zombies.Remove(static_cast<int32>(Id));
}

void AZ1PlayerActors::CollectBodies(std::vector<z1::player::Target>& Out) const
{
	const UZ1GameSubsystem* State = GameState();
	if (!State || !State->LocalPlayer.IsValid()) return;
	const FVector Me = State->LocalPlayer->GetGamePos();
	auto Near = [&Me](double X, double Z) { return FMath::Abs(X - Me.X) < 200.0 && FMath::Abs(Z - Me.Z) < 200.0; };
	for (const auto& Pair : Zombies)
	{
		const z1::ZombieRec& Z = Pair.Value;
		if (Z.State != z1::Zs::DEAD && Near(Z.X, Z.Z)) Out.push_back({ Z.Id, Z.X, Z.Y, Z.Z, Z.Type == z1::Zt::CRAWLER ? 0.7 : 1.85, 0.42 });
	}
	for (const auto& Pair : Samples)
	{
		if (Pair.Value.Num() == 0) continue;
		const z1::ActorRec& A = Pair.Value.Last().Rec;
		if (Near(A.X, A.Z)) Out.push_back({ A.Id, A.X, A.Y, A.Z, 1.85, 0.42 });
	}
}

// other people's flashlights (their names are drawn by the HUD)
void AZ1PlayerActors::DrawExtras(FZ1PersonView& View, const FVector& At, double Yaw, double Pitch, uint8 Flags)
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) return;
	const double Distance = FVector::Dist(Z1Coords::ToGame(PC->PlayerCameraManager->GetCameraLocation()), At);
	const bool bLit = (Flags & z1::Af::LIGHT) != 0 && Distance < 90.0;
	if (bLit && !View.Torch)
	{
		View.Torch = NewObject<USpotLightComponent>(this);
		View.Torch->SetMobility(EComponentMobility::Movable);
		View.Torch->IntensityUnits = ELightUnits::Candelas;
		View.Torch->SetCastShadows(false);
		View.Torch->SetupAttachment(View.Root);
		View.Torch->SetUsingAbsoluteLocation(true);
		View.Torch->SetUsingAbsoluteRotation(true);
		View.Torch->RegisterComponent();
		View.Torch->SetIntensity(70.f);
		View.Torch->SetAttenuationRadius(6000.f);
		View.Torch->SetOuterConeAngle(37.8f);
		View.Torch->SetInnerConeAngle(2.f);
	}
	if (View.Torch)
	{
		View.Torch->SetVisibility(bLit);
		if (bLit) View.Torch->SetWorldLocationAndRotation(Z1Coords::ToUE(At.X + FMath::Sin(Yaw) * 0.35, At.Y + 1.4, At.Z + FMath::Cos(Yaw) * 0.35), Z1Coords::Rot(Yaw, Pitch));
	}
}

void AZ1PlayerActors::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UZ1GameSubsystem* State = GameState();
	if (!State) return;
	if (!bProviderSet)
	{
		if (AZ1PlayerPawn* Pawn = Cast<AZ1PlayerPawn>(State->LocalPlayer.Get()))
		{
			Pawn->BodiesProvider = [this](std::vector<z1::player::Target>& Out) { CollectBodies(Out); };
			bProviderSet = true;
		}
	}

	const double At = GetWorld()->GetTimeSeconds() + Offset - Z1RenderDelay;
	for (auto& Pair : People)
	{
		const TArray<FSample>* Track = Samples.Find(Pair.Key);
		if (!Track || Track->Num() == 0 || !Pair.Value.Root) continue;
		int32 I = Track->Num() - 1;
		while (I > 0 && (*Track)[I - 1].Time > At) I--;
		const FSample& B = (*Track)[I];
		const FSample& A = (*Track)[I > 0 ? I - 1 : 0];
		const double K = B.Time > A.Time ? FMath::Clamp((At - A.Time) / (B.Time - A.Time), 0.0, 1.0) : 1.0;
		const double X = FMath::Lerp<double>(A.Rec.X, B.Rec.X, K), Y = FMath::Lerp<double>(A.Rec.Y, B.Rec.Y, K), Z = FMath::Lerp<double>(A.Rec.Z, B.Rec.Z, K);
		const double Yaw = A.Rec.Yaw + FMath::FindDeltaAngleRadians(static_cast<double>(A.Rec.Yaw), static_cast<double>(B.Rec.Yaw)) * K;
		Pair.Value.Root->SetWorldLocationAndRotation(Z1Coords::ToUE(X, Y, Z), FRotator(0.0, Z1Coords::YawToUE(Yaw), 0.0));
		const bool bLow = (B.Rec.Flags & z1::Af::CROUCH) || B.Rec.Anim == z1::Anim::DOWN;
		FZ1PersonView& View = Pair.Value;
		if (View.Body.Component)
		{
			// the pose comes from the animation, so the body is not squashed to crouch
			const float Speed = B.Time > A.Time
				? static_cast<float>(FVector2D(B.Rec.X - A.Rec.X, B.Rec.Z - A.Rec.Z).Size() / (B.Time - A.Time)) : 0.f;
			const char* Clip = z1::art::SurvivorClip(B.Rec.Anim, B.Rec.Flags, Speed);
			const float Seconds = Z1Characters::Length(SurvivorArt, View.Body.Art, Clip);
			if (Seconds > 0.f) View.Phase = FMath::Frac(View.Phase + DeltaSeconds / Seconds);
			Z1Characters::Pose(View.Body, SurvivorArt, Clip, B.Rec.Anim == z1::Anim::DEAD ? 1.f : View.Phase);
			View.Body.Component->SetRelativeRotation(FRotator(0.0, Z1Characters::MeshYaw(), 0.0));
		}
		else Pair.Value.Root->SetRelativeScale3D(FVector(1.0, 1.0, bLow ? 0.72 : 1.0));
		if (Pair.Value.Held) Pair.Value.Held->SetItem(State->HeldItem(B.Rec.Held));
		DrawExtras(Pair.Value, FVector(X, Y, Z), Yaw, B.Rec.Pitch, B.Rec.Flags);
	}
}
