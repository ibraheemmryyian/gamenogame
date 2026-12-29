#include "Z1PlayerActors.h"
#include "Art/Rules/Z1ArtClips.h"
#include "Camera/PlayerCameraManager.h"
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
#include "Z1BodyComponent.h"
#include "Rules/Z1Fell.h"
#include "Rules/Z1Motor.h"
#include "Rules/Z1PlayerItems.h"
#include "Rules/Z1Rig.h"
#include "Z1Constants.h"
#include "Z1PlayerPawn.h"

namespace
{
	constexpr double Z1RenderDelay = 0.12; // seconds behind the newest snapshot
}

void AZ1PlayerActors::InitModule(UZ1GameSubsystem& Game)
{
	Z1Characters::Load(TEXT("Characters"), TEXT("survivor_"), 8, SurvivorArt);
	Game.Net()->OnActors.AddUObject(this, &AZ1PlayerActors::HandleActors);
	Game.Net()->OnZombies.AddUObject(this, &AZ1PlayerActors::HandleZombies);
	Game.OnMessage.AddUObject(this, &AZ1PlayerActors::HandleMessage);
}

FZ1PersonView AZ1PlayerActors::MakePerson(const z1::ActorRec& Rec)
{
	FZ1PersonView View;
	View.Root = NewObject<UZ1BodyComponent>(this);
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
	View.Root->Build(Coat);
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
	Motions.Remove(Id);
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
		if (Track.Num() > 0)
		{
			// a storey or so up or down in one snapshot, hardly any way across: a watchtower ladder
			const z1::ActorRec& Was = Track.Last().Rec;
			const double Rise = Rec.Y - Was.Y, Across = FVector2D(Rec.X - Was.X, Rec.Z - Was.Z).Size();
			if (FMath::Abs(Rise) > 2.5 && FMath::Abs(Rise) < 9.0 && Across < 6.0)
			{
				FMotion& Motion = Motions.FindOrAdd(Rec.Id);
				Motion.ClimbAt = Track.Last().Time;
				Motion.ClimbFor = z1::player::ClimbSeconds(Rise);
				Motion.ClimbFrom = FVector(Was.X, Was.Y, Was.Z);
				Motion.ClimbTo = FVector(Rec.X, Rec.Y, Rec.Z);
			}
		}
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
		Loaded.Reset();
		Helpers.Reset();
		Haulers.Reset();
		bHaveOffset = false;
	}
	else if (Type == TEXT("timber")) HandleTimber(Message);
	else if (Type == TEXT("swing") && Message->TryGetNumberField(TEXT("id"), Id))
	{
		// the server says a blow started: swing what they hold
		const int32 Who = static_cast<int32>(Id);
		const TArray<FSample>* Track = Samples.Find(Who);
		const UZ1GameSubsystem* State = GameState();
		if (!Track || Track->Num() == 0 || !State) return;
		if (Message->HasField(TEXT("shove")))
		{
			Motions.FindOrAdd(Who).Gesture.Start(z1::player::GestureKind::Shove);
			return;
		}
		const FString Item = State->HeldItem(Track->Last().Rec.Held);
		const z1::player::ItemDef* Def = Item.IsEmpty() ? nullptr : z1::player::FindItem(TCHAR_TO_UTF8(*Item));
		Motions.FindOrAdd(Who).Gesture.Start(Def && Def->chop ? z1::player::GestureKind::Fell : z1::player::SwingGesture(Def),
			Def && Def->rate > 0 ? FMath::Min(Def->rate, 1.0) : 0.6);
	}
	else if (Type == TEXT("treehit") && Message->TryGetNumberField(TEXT("by"), Id))
	{
		// their axe takes the way ours does: it bites, or skids off the side of the trunk
		const int32 Who = static_cast<int32>(Id);
		const TArray<FSample>* Track = Samples.Find(Who);
		const UZ1GameSubsystem* State = GameState();
		double Tree = -1;
		if (!Track || Track->Num() == 0 || !State || Who == State->MyId || !Message->TryGetNumberField(TEXT("id"), Tree)) return;
		const std::vector<z1::Tree>& Trees = State->Rules().Trees;
		const int32 Which = static_cast<int32>(Tree);
		if (Which < 0 || Which >= static_cast<int32>(Trees.size())) return;
		z1::player::GesturePlayer& Arms = Motions.FindOrAdd(Who).Gesture;
		if (Arms.Kind() != z1::player::GestureKind::Fell || Arms.Stopping())
		{
			Arms.Start(z1::player::GestureKind::Fell, 1.1); // a survivor at their own tree: no swing was announced
			return;
		}
		const z1::ActorRec& Rec = Track->Last().Rec;
		const z1::Tree& Trunk = Trees[Which];
		const z1::player::Vec3 Eye{ Rec.X, Rec.Y + 1.6, Rec.Z }, Look = z1::player::LookDir(Rec.Yaw, Rec.Pitch);
		Arms.Strike(z1::player::GlanceOf(Eye, Look, { Trunk.X, Trunk.Y, Trunk.Z }, { Trunk.X, Trunk.Y + 3.0, Trunk.Z }, z1::player::TRUNK_RADIUS * Trunk.S));
	}
	else if (Type == TEXT("sound") && Message->TryGetNumberField(TEXT("by"), Id))
	{
		// what somebody else did with their hands, from the noise it made
		const int32 Who = static_cast<int32>(Id);
		const UZ1GameSubsystem* State = GameState();
		FString Kind;
		if (!State || Who == State->MyId || !People.Contains(Who) || !Message->TryGetStringField(TEXT("k"), Kind)) return;
		if (Kind != TEXT("door") && Kind != TEXT("loot")) return;
		FMotion& Motion = Motions.FindOrAdd(Who);
		if (!Motion.Gesture.Active()) Motion.Gesture.Start(Kind == TEXT("door") ? z1::player::GestureKind::Push : z1::player::GestureKind::PickUp);
	}
	else if (Type == TEXT("actorGone") && Message->TryGetNumberField(TEXT("id"), Id)) RemovePerson(static_cast<int32>(Id));
	else if (Type == TEXT("zdead") && Message->TryGetNumberField(TEXT("id"), Id)) Zombies.Remove(static_cast<int32>(Id));
}

// who carries what, and what they just did with it
void AZ1PlayerActors::HandleTimber(const TSharedPtr<FJsonObject>& Message)
{
	using z1::player::GestureKind;
	// who has a sled's rope
	const TArray<TSharedPtr<FJsonValue>>* Sleds = nullptr;
	if (Message->TryGetArrayField(TEXT("sleds"), Sleds))
	{
		for (const TSharedPtr<FJsonValue>& One : *Sleds)
		{
			const TSharedPtr<FJsonObject> Sled = One.IsValid() ? One->AsObject() : nullptr;
			double SledId = 0, Puller = 0;
			if (!Sled.IsValid() || !Sled->TryGetNumberField(TEXT("id"), SledId)) continue;
			Sled->TryGetNumberField(TEXT("by"), Puller);
			if (Puller > 0) Haulers.Add(static_cast<int32>(SledId), static_cast<int32>(Puller));
			else Haulers.Remove(static_cast<int32>(SledId));
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Gone = nullptr;
	if (Message->TryGetArrayField(TEXT("sgone"), Gone))
		for (const TSharedPtr<FJsonValue>& One : *Gone) Haulers.Remove(static_cast<int32>(One->AsNumber()));

	const TSharedPtr<FJsonObject>* Help = nullptr;
	if (Message->TryGetObjectField(TEXT("help"), Help))
	{
		for (const auto& Pair : (*Help)->Values)
		{
			const int32 Carrier = FCString::Atoi(*FString(*Pair.Key)), Helper = Pair.Value.IsValid() ? static_cast<int32>(Pair.Value->AsNumber()) : 0;
			if (Helper) Helpers.Add(Carrier, Helper);
			else Helpers.Remove(Carrier);
		}
	}
	const TSharedPtr<FJsonObject>* Carry = nullptr;
	if (Message->TryGetObjectField(TEXT("carry"), Carry))
	{
		for (const auto& Pair : (*Carry)->Values)
		{
			const int32 Who = FCString::Atoi(*FString(*Pair.Key));
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (Pair.Value.IsValid() && Pair.Value->TryGetArray(List) && List->Num() > 0) Loaded.Add(Who);
			else Loaded.Remove(Who);
		}
	}

	double By = -1;
	FString Why;
	const UZ1GameSubsystem* State = GameState();
	if (!State || !Message->TryGetNumberField(TEXT("by"), By) || !Message->TryGetStringField(TEXT("why"), Why)) return;
	const int32 Who = static_cast<int32>(By);
	if (Who == State->MyId || !People.Contains(Who)) return;
	const GestureKind Kind = Why == TEXT("place") ? GestureKind::Lay : Why == TEXT("pick") ? GestureKind::Shoulder
		: Why == TEXT("drop") ? GestureKind::Drop : Why == TEXT("throw") ? GestureKind::Throw : Why == TEXT("take") ? GestureKind::TakeBack
		: Why == TEXT("grab") ? GestureKind::PickUp : Why == TEXT("load") ? GestureKind::Lay : GestureKind::None;
	if (Kind == GestureKind::None) return;
	FMotion& Motion = Motions.FindOrAdd(Who);
	Motion.Gesture.Start(Kind);
	Motion.ToldAt = GetWorld()->GetTimeSeconds();
}

void AZ1PlayerActors::Animate(int32 Id, FZ1PersonView& View, const z1::ActorRec& Rec, const FVector& GamePos, double DeltaSeconds)
{
	using z1::player::GestureKind;
	const UZ1GameSubsystem* State = GameState();
	FMotion& Motion = Motions.FindOrAdd(Id);
	z1::player::GesturePlayer& Gesture = Motion.Gesture;

	const double Moved = Motion.bHasPos ? FVector::Dist2D(FVector(GamePos.X, GamePos.Z, 0), FVector(Motion.LastPos.X, Motion.LastPos.Z, 0)) : 0.0;
	Motion.LastPos = GamePos;
	Motion.bHasPos = true;
	if (DeltaSeconds > 0) Motion.Speed += (FMath::Min(Moved / DeltaSeconds, 7.0) - Motion.Speed) * z1::player::Ease(8, DeltaSeconds);
	if (Moved < 2.0) Motion.Phase += Moved * z1::player::Pi / 0.75; // half a cycle a step
	Motion.Crouch += (((Rec.Flags & z1::Af::CROUCH) ? 1.0 : 0.0) - Motion.Crouch) * z1::player::Ease(10, DeltaSeconds);

	const FString Item = State->HeldItem(Rec.Held);
	const z1::player::ItemDef* Def = Item.IsEmpty() ? nullptr : z1::player::FindItem(TCHAR_TO_UTF8(*Item));
	const bool bWorking = Rec.Anim == z1::Anim::WORK;
	if (bWorking && !Gesture.Active())
	{
		// work goes on: hammer blows with a hammer out, otherwise something made by hand
		if (Def && Def->build) Gesture.Start(GestureKind::Hammer, 0.5);
		else if (Motion.Speed < 1.0) Gesture.Start(GestureKind::Craft);
	}
	else if (!bWorking && Gesture.Kind() == GestureKind::Craft) Gesture.Stop();
	if (Rec.Anim != z1::Anim::USE && Gesture.Kind() == GestureKind::Wrap) Gesture.Stop();
	if (Rec.Anim == z1::Anim::USE && Motion.LastAnim != z1::Anim::USE && !Gesture.Active() && GetWorld()->GetTimeSeconds() - Motion.ToldAt > 0.6)
	{
		const bool bConsume = Def && (Def->Is("food") || Def->Is("drink"));
		// a bandage goes round for as long as they are at it
		if (Def && Def->Is("med")) Gesture.Start(GestureKind::Wrap);
		else Gesture.Start(bConsume ? GestureKind::Eat : GestureKind::MarkOut);
	}
	Motion.LastAnim = Rec.Anim;
	bool bHauling = false;
	for (const TPair<int32, int32>& Rope : Haulers)
		if (Rope.Value == Id) bHauling = true;
	if (bHauling && !Gesture.Active()) Gesture.Start(GestureKind::Haul);
	else if (!bHauling && Gesture.Kind() == GestureKind::Haul) Gesture.Stop();
	// busy for long with nothing to eat or bind: going through something
	Motion.UseFor = Rec.Anim == z1::Anim::USE ? Motion.UseFor + DeltaSeconds : 0;
	const bool bGoingThrough = Motion.UseFor > 0.9 && Motion.Speed < 0.6 && !(Def && (Def->Is("food") || Def->Is("drink") || Def->Is("med")));
	if (bGoingThrough && !Gesture.Active()) Gesture.Start(GestureKind::Search);
	else if (Rec.Anim != z1::Anim::USE && Gesture.Kind() == GestureKind::Search) Gesture.Stop();
	if (Motion.ClimbFor > 0 && Gesture.Kind() != GestureKind::Climb) Gesture.Start(GestureKind::Climb);
	else if (Motion.ClimbFor <= 0 && Gesture.Kind() == GestureKind::Climb) Gesture.Stop();

	std::vector<z1::player::GestureEvent> Unheard; // the server sends their sounds
	Gesture.Update(DeltaSeconds, Unheard);
	const z1::player::GesturePose Pose = Gesture.Pose();

	z1::player::RigInput In;
	In.speed = Motion.Speed;
	In.phase = Motion.Phase;
	In.crouch = Motion.Crouch;
	In.pitch = Rec.Pitch;
	In.kind = z1::player::PoseKindOf(Def);
	In.aim = (Rec.Flags & z1::Af::AIMING) || Rec.Anim == z1::Anim::AIM || Rec.Anim == z1::Anim::FIRE;
	In.carrying = Loaded.Contains(Id); // the logs themselves are drawn by the building folder
	for (const TPair<int32, int32>& Two : Helpers)
		if (Two.Value == Id) In.carrying = true; // the far end of somebody's log
	In.down = Rec.Anim == z1::Anim::DOWN || Rec.Anim == z1::Anim::DEAD;
	// the snapshot only says they are reloading: count from when it began
	Motion.ReloadFor = Rec.Anim == z1::Anim::RELOAD ? Motion.ReloadFor + DeltaSeconds : 0;
	In.reload = Rec.Anim == z1::Anim::RELOAD && Def && Def->reload > 0 && Motion.ReloadFor < Def->reload ? Motion.ReloadFor / Def->reload : -1;
	if (Gesture.Active())
	{
		In.gesture = &Pose;
		In.weight = Gesture.Weight();
		In.gestureLeft = Gesture.Def().useLeft;
		In.leftOnTool = Gesture.Def().leftOnTool;
		In.keepRight = Gesture.Def().keepRight;
	}
	const z1::player::Rig Rig = z1::player::BuildRig(In);
	const bool bModel = View.Body.Component != nullptr; // an imported survivor: its own clips move it
	if (!bModel) View.Root->Pose(Rig);
	else
	{
		z1::player::RigInput Plain = In;
		Plain.gesture = nullptr;
		Plain.weight = 0;
		Plain.carrying = false;
		Plain.reload = -1;
		Z1SurvivorPose::Update(this, View.Posed, View.Body.Component, z1::player::BuildRig(Plain), Rig, z1::player::ArmsOf(In), Gesture.Active() && !In.down, true);
	}

	if (View.Held)
	{
		FString Shown = In.carrying ? FString() : Item;
		if (Gesture.Active() && Gesture.Weight() > 0.3)
		{
			const z1::player::GestureDef& Now = Gesture.Def();
			if (Now.hideItem) Shown.Reset();
			else if (Now.tool && Item.IsEmpty()) Shown = UTF8_TO_TCHAR(Now.tool);
		}
		View.Held->SetItem(Shown);
		FVector Hand;
		if (!bModel) View.Held->SetRelativeLocationAndRotation(UZ1BodyComponent::Local(Rig.handR), UZ1BodyComponent::ItemRotation(Rig.tool));
		else if (Z1SurvivorPose::HandR(View.Posed, View.Body.Component, Hand))
		{
			View.Held->SetWorldLocation(Hand);
			View.Held->SetRelativeRotation(UZ1BodyComponent::ItemRotation(Rig.tool));
		}
	}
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
			Pawn->ViewTimeProvider = [this]() { return bHaveOffset ? GetWorld()->GetTimeSeconds() + Offset - Z1RenderDelay : 0.0; };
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
		double X = FMath::Lerp<double>(A.Rec.X, B.Rec.X, K), Y = FMath::Lerp<double>(A.Rec.Y, B.Rec.Y, K), Z = FMath::Lerp<double>(A.Rec.Z, B.Rec.Z, K);
		if (FMotion* Motion = Motions.Find(Pair.Key))
		{
			if (Motion->ClimbFor > 0)
			{
				const double Part = (At - Motion->ClimbAt) / Motion->ClimbFor;
				if (Part >= 1.0) Motion->ClimbFor = 0;
				else
				{
					const z1::player::Vec3 On = z1::player::ClimbPath({ Motion->ClimbFrom.X, Motion->ClimbFrom.Y, Motion->ClimbFrom.Z }, { Motion->ClimbTo.X, Motion->ClimbTo.Y, Motion->ClimbTo.Z }, Part);
					X = On.x; Y = On.y; Z = On.z;
				}
			}
			// gone through a window since the last frame: hands on the sill
			else if (Motion->bHasPos && State->IsWorldLoaded())
			{
				const z1::World& Map = State->Rules();
				const int32 Dx = FMath::FloorToInt32(X) - FMath::FloorToInt32(Motion->LastPos.X), Dz = FMath::FloorToInt32(Z) - FMath::FloorToInt32(Motion->LastPos.Z);
				if (FMath::Abs(Dx) + FMath::Abs(Dz) == 1)
				{
					const int32 Node = Map.NodeAt(Motion->LastPos.X, Motion->LastPos.Z, Motion->LastPos.Y);
					for (int32 Dir = 0; Dir < 4; ++Dir)
						if (z1::DIR_X[Dir] == Dx && z1::DIR_Z[Dir] == Dz && Node >= 0 && Node < Map.NodeCount && Map.EdgeKind(Node, Dir) == z1::Edge::WINDOW_BROKEN)
							Motion->Gesture.Start(z1::player::GestureKind::Vault);
				}
			}
		}
		const double Yaw = A.Rec.Yaw + FMath::FindDeltaAngleRadians(static_cast<double>(A.Rec.Yaw), static_cast<double>(B.Rec.Yaw)) * K;
		Pair.Value.Root->SetWorldLocationAndRotation(Z1Coords::ToUE(X, Y, Z), FRotator(0.0, Z1Coords::YawToUE(Yaw), 0.0));
		FZ1PersonView& View = Pair.Value;
		if (View.Body.Component)
		{
			// the pose comes from the animation, so the body is not squashed to crouch
			const float Speed = B.Time > A.Time
				? static_cast<float>(FVector2D(B.Rec.X - A.Rec.X, B.Rec.Z - A.Rec.Z).Size() / (B.Time - A.Time)) : 0.f;
			const char* Clip = z1::art::SurvivorClip(B.Rec.Anim, B.Rec.Flags, Speed);
			// a gesture does its own work and swinging: under it the body just stands
			const FMotion* Motion = Motions.Find(Pair.Key);
			if (Motion && Motion->Gesture.Active() && (FCStringAnsi::Strcmp(Clip, "work") == 0 || FCStringAnsi::Strcmp(Clip, "melee") == 0)) Clip = "idle";
			const float Seconds = Z1Characters::Length(SurvivorArt, View.Body.Art, Clip);
			if (Seconds > 0.f) View.Phase = FMath::Frac(View.Phase + DeltaSeconds / Seconds);
			Z1Characters::Pose(View.Body, SurvivorArt, Clip, B.Rec.Anim == z1::Anim::DEAD ? 1.f : View.Phase);
			View.Body.Component->SetRelativeRotation(FRotator(0.0, Z1Characters::MeshYaw(), 0.0));
		}
		// the placeholder figure's gestures, what is in the hand and the load on the shoulder
		Animate(Pair.Key, View, B.Rec, FVector(X, Y, Z), DeltaSeconds);
		DrawExtras(Pair.Value, FVector(X, Y, Z), Yaw, B.Rec.Pitch, B.Rec.Flags);
	}
}
