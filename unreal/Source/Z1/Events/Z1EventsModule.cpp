#include "Events/Z1EventsModule.h"
#include "Art/Z1ModelArt.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
// the one reach into another folder: the compass is the HUD's and has no shared hook
#include "UI/Z1HUD.h"
#include "UI/Rules/Z1HudLogic.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	z1::events::Event ReadEvent(const TSharedPtr<FJsonObject>& M)
	{
		z1::events::Event E;
		auto Number = [&M](const TCHAR* Key) { double V = 0; M->TryGetNumberField(Key, V); return V; };
		auto Text = [&M](const TCHAR* Key) { FString V; M->TryGetStringField(Key, V); return std::string(TCHAR_TO_UTF8(*V)); };
		E.Id = static_cast<int32>(Number(TEXT("id")));
		E.Kind = Text(TEXT("kind"));
		E.Phase = Text(TEXT("phase"));
		E.Name = Text(TEXT("name"));
		E.Text = Text(TEXT("text"));
		E.X = Number(TEXT("x")); E.Y = Number(TEXT("y")); E.Z = Number(TEXT("z"));
		E.R = Number(TEXT("r")); E.Ends = Number(TEXT("ends"));
		M->TryGetBoolField(TEXT("open"), E.Open);
		M->TryGetBoolField(TEXT("crash"), E.Crash);
		E.Floor = static_cast<int32>(Number(TEXT("floor")));
		E.Flare = Number(TEXT("flare"));
		E.At = Number(TEXT("at"));
		const TArray<TSharedPtr<FJsonValue>>* Legs = nullptr;
		if (M->TryGetArrayField(TEXT("legs"), Legs))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Legs)
			{
				const TSharedPtr<FJsonObject> L = Value->AsObject();
				if (!L.IsValid()) continue;
				z1::events::Leg Leg;
				L->TryGetNumberField(TEXT("x0"), Leg.X0); L->TryGetNumberField(TEXT("z0"), Leg.Z0);
				L->TryGetNumberField(TEXT("x1"), Leg.X1); L->TryGetNumberField(TEXT("z1"), Leg.Z1);
				L->TryGetNumberField(TEXT("dur"), Leg.Dur);
				E.Legs.push_back(Leg);
			}
		}
		return E;
	}

	const FColor Olive(0x5a, 0x60, 0x4c), Dark(0x2e, 0x31, 0x2c), Glass(0x1b, 0x23, 0x21), CrateGreen(0x5d, 0x63, 0x48),
		Steel(0x3a, 0x3d, 0x3c), Brass(0x9a, 0x8f, 0x6a), Stencil(0xd8, 0xd2, 0xb8);
}

void AZ1EventsModule::InitModule(UZ1GameSubsystem& Game)
{
	Game.OnMessage.AddUObject(this, &AZ1EventsModule::HandleMessage);
}

double AZ1EventsModule::Now() const { return GetWorld()->GetTimeSeconds(); }

void AZ1EventsModule::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	if (Type == TEXT("event")) Apply(ReadEvent(Message));
	else if (Type == TEXT("eventGone"))
	{
		double Id = 0;
		if (Message->TryGetNumberField(TEXT("id"), Id)) Remove(static_cast<int32>(Id));
	}
	else if (Type == TEXT("welcome"))
	{
		TArray<int32> Old;
		Views.GetKeys(Old);
		for (const int32 Id : Old) Remove(Id);
		Store.All.clear();
		Pry.Stop();
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!Message->TryGetArrayField(TEXT("events"), List)) return;
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			if (!Value->AsObject().IsValid()) continue;
			const z1::events::Event E = ReadEvent(Value->AsObject());
			Store.Set(E, Now(), true);
			Draw(E.Id, *Store.Find(E.Id));
		}
	}
	else if (Type == TEXT("pry"))
	{
		double Id = 0, Seconds = 0;
		Message->TryGetNumberField(TEXT("id"), Id);
		Message->TryGetNumberField(TEXT("s"), Seconds);
		const z1::events::Event* E = Store.Find(static_cast<int32>(Id));
		Pry.Start(static_cast<int32>(Id), E ? E->Kind : std::string(), Seconds);
		if (UZ1GameSubsystem* Game = GameState()) Game->OnLocalSound.Broadcast(TEXT("crate_pry"), Game->ViewerGamePos());
	}
	else if (Type == TEXT("hurt") || Type == TEXT("dead")) Pry.Stop();
}

void AZ1EventsModule::Apply(const z1::events::Event& E)
{
	UZ1GameSubsystem* Game = GameState();
	const z1::events::News News = Store.Set(E, Now());
	if (Game && News.Say) Game->OnToast.Broadcast(UTF8_TO_TCHAR(E.Text.c_str()), UTF8_TO_TCHAR(News.Tone.c_str()));
	if (Game && News.Toll) Game->OnLocalSound.Broadcast(TEXT("toll"), Game->ViewerGamePos());
	if (Pry.Active() && Pry.Id == E.Id && E.Open) Pry.Stop();
	Draw(E.Id, *Store.Find(E.Id));
}

void AZ1EventsModule::Remove(int32 Id)
{
	Store.Gone(Id);
	if (Pry.Id == Id) Pry.Stop();
	FZ1EventView View;
	if (!Views.RemoveAndCopyValue(Id, View)) return;
	for (USceneComponent* Root : {View.Box.Get(), View.Heli.Get()})
	{
		if (!Root) continue;
		TArray<USceneComponent*> Parts;
		Root->GetChildrenComponents(true, Parts);
		for (USceneComponent* Child : Parts) Child->DestroyComponent();
		Root->DestroyComponent();
	}
}

USceneComponent* AZ1EventsModule::Group(USceneComponent* Parent)
{
	USceneComponent* Comp = NewObject<USceneComponent>(this);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetupAttachment(Parent);
	Comp->RegisterComponent();
	return Comp;
}

// GameAt and GameSize in metres, in the group's own space: x across, y up, z forward
UStaticMeshComponent* AZ1EventsModule::Piece(USceneComponent* Parent, UStaticMesh* Mesh, const FColor& Colour, const FVector& GameAt, const FVector& GameSize, const FRotator& Turn)
{
	UStaticMeshComponent* Comp = Z1Art::Part(this, Mesh, FLinearColor::FromSRGBColor(Colour));
	Comp->AttachToComponent(Parent, FAttachmentTransformRules::KeepRelativeTransform);
	// a group faces +X in Unreal, so game "forward" is X and "across" is Y
	Comp->SetRelativeLocation(FVector(GameAt.Z, GameAt.X, GameAt.Y) * Z1Coords::CM);
	Comp->SetRelativeRotation(Turn);
	Comp->SetRelativeScale3D(FVector(GameSize.Z, GameSize.X, GameSize.Y));
	return Comp;
}

void AZ1EventsModule::Draw(int32 Id, const z1::events::Event& E)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || (E.Kind != "drop" && E.Kind != "stash")) return;
	FZ1EventView& View = Views.FindOrAdd(Id);
	const bool bStash = E.Kind == "stash";
	const bool bThere = bStash || E.Phase == "down" || E.Phase == "open";
	// an imported model (Tools/art/build_heli.py) in place of the boxes, with its own materials
	auto Real = [this](USceneComponent* Parent, UStaticMesh* Mesh, const FVector& At)
	{
		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetStaticMesh(Mesh);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetupAttachment(Parent);
		Comp->RegisterComponent();
		Comp->SetRelativeLocation(At);
		return Comp;
	};
	if (bThere && !View.Box)
	{
		const double Y = bStash || !Game->IsWorldLoaded() ? E.Y : Game->Rules().HeightAt(E.X, E.Z);
		View.Box = Group(GetRootComponent());
		View.Box->SetWorldLocationAndRotation(Z1Coords::ToUE(E.X, Y, E.Z), FRotator(0.0, FMath::Fmod(Id * 137.5, 360.0), 0.0));
		if (bStash)
		{
			Piece(View.Box, Z1Art::Cube(), Steel, FVector(0, 0.1, 0), FVector(0.52, 0.2, 0.34));
			Piece(View.Box, Z1Art::Cube(), Brass, FVector(0, 0.13, 0.172), FVector(0.08, 0.06, 0.01));
			View.Lid = Piece(View.Box, Z1Art::Cube(), Steel, FVector(0, 0.225, 0), FVector(0.54, 0.05, 0.36));
		}
		else
		{
			UStaticMesh* Crate = Z1Models3D::Find(TEXT("Props"), TEXT("supply_crate"));
			UStaticMesh* CrateLid = Z1Models3D::Find(TEXT("Props"), TEXT("supply_crate_lid"));
			if (Crate && CrateLid)
			{
				Real(View.Box, Crate, FVector::ZeroVector);
				View.Lid = Real(View.Box, CrateLid, FVector(0, 0, 68));
			}
			else
			{
				Piece(View.Box, Z1Art::Cube(), CrateGreen, FVector(0, 0.33, 0), FVector(1.24, 0.66, 0.84));
				for (const double X : {-0.5, 0.5}) Piece(View.Box, Z1Art::Cube(), Dark, FVector(X, 0.33, 0), FVector(0.08, 0.58, 0.88));
				Piece(View.Box, Z1Art::Cube(), Stencil, FVector(0, 0.33, 0.422), FVector(0.6, 0.15, 0.005));
				View.Lid = Piece(View.Box, Z1Art::Cube(), CrateGreen, FVector(0, 0.695, 0), FVector(1.28, 0.07, 0.88));
			}

			UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetupAttachment(View.Box);
			Light->RegisterComponent();
			Light->SetRelativeLocation(FVector(0, 90, 60));
			Light->SetLightColor(FLinearColor::FromSRGBColor(FColor(0xff, 0x24, 0x14)));
			Light->SetAttenuationRadius(3000.f);
			Light->SetIntensity(0.f);
			Light->SetCastShadows(false);
			View.Flare = Light;
		}
	}
	if (View.Lid && E.Open && !View.bOpened)
	{
		View.bOpened = true;
		View.Lid->SetRelativeLocation(bStash ? FVector(-33, 5, 21) : FVector(90, 20, 4));
		View.Lid->SetRelativeRotation(bStash ? FRotator(70, 0, 0) : FRotator(5, 0, 0));
	}
	if (E.Kind == "drop")
	{
		z1::events::Follow(View.Flight, E, Now());
		if (!View.Flight.Legs.empty() && !View.Heli && !View.Flight.Flown)
		{
			View.Heli = Group(GetRootComponent());
			UStaticMesh* Hull = Z1Models3D::Find(TEXT("Props"), TEXT("helicopter"));
			UStaticMesh* Blades = Z1Models3D::Find(TEXT("Props"), TEXT("helicopter_rotor"));
			if (Hull && Blades)
			{
				Real(View.Heli, Hull, FVector::ZeroVector);
				View.Rotor = Group(View.Heli);
				View.Rotor->SetRelativeLocation(FVector(0, 0, 390));
				Real(View.Rotor, Blades, FVector::ZeroVector);
			}
			else
			{
				USceneComponent* Body = View.Heli;
				const FRotator Along(90, 0, 0);   // a cylinder stands up; lay it along the body
				Piece(Body, Z1Art::Cylinder(), Olive, FVector(0, 1.7, 0.35), FVector(2.3, 5.3, 2.3), Along);
				Piece(Body, Z1Art::Sphere(), Glass, FVector(0, 1.85, 3.1), FVector(2.0, 1.6, 2.6));
				Piece(Body, Z1Art::Cylinder(), Olive, FVector(0, 2.2, -5.5), FVector(0.7, 6.4, 0.7), Along);
				Piece(Body, Z1Art::Cube(), Olive, FVector(0, 3.1, -8.65), FVector(0.12, 2.0, 0.9));
				Piece(Body, Z1Art::Cube(), Dark, FVector(0, 3.05, -0.2), FVector(1.64, 0.6, 3.0));
				Piece(Body, Z1Art::Cylinder(), Dark, FVector(0, 3.6, 0), FVector(0.28, 0.5, 0.28));
				for (const double S : {-1.35, 1.35}) Piece(Body, Z1Art::Cube(), Dark, FVector(S, 0.05, 0.35), FVector(0.14, 0.14, 5.3));
				View.Rotor = Group(Body);
				View.Rotor->SetRelativeLocation(FVector(0, 0, 390));
				Piece(View.Rotor, Z1Art::Cube(), Dark, FVector::ZeroVector, FVector(0.44, 0.06, 14.8));
				Piece(View.Rotor, Z1Art::Cube(), Dark, FVector::ZeroVector, FVector(14.8, 0.06, 0.44));
			}
			View.Heli->SetVisibility(false, true);
		}
	}
}

z1::events::Target AZ1EventsModule::Looking() const
{
	const UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->LocalPlayer.IsValid()) return {};
	FVector Start, Dir;
	if (!Game->LocalPlayer->GetViewRay(Start, Dir)) return {};
	const FVector P = Game->LocalPlayer->GetGamePos();
	return Store.Reach(P.X, P.Y, P.Z, Start.X, Start.Z, Dir.X, Dir.Z);
}

bool AZ1EventsModule::HandleInteract(bool bPressed)
{
	if (!bPressed)
	{
		const bool bMine = HoldId != 0;
		HoldId = 0;
		return bMine;
	}
	if (Pry.Active()) return true;
	const z1::events::Target T = Looking();
	if (!T.Found) return false;
	HoldId = T.Id;
	HoldTime = 0;
	return true;
}

bool AZ1EventsModule::GetPrompt(FZ1Prompt& Out) const
{
	if (Pry.Active())
	{
		Out.Text = FString::Printf(TEXT("%s. It is loud; walking off stops it"), UTF8_TO_TCHAR(Pry.Label.c_str()));
		Out.Progress = static_cast<float>(Pry.Fraction());
		return true;
	}
	const z1::events::Target T = Looking();
	if (!T.Found) return false;
	Out.Text = FString::Printf(TEXT("Pry open: %s. %d seconds, and the dead can hear it"), UTF8_TO_TCHAR(T.Name.c_str()),
		FMath::RoundToInt(z1::events::PrySeconds(T.Kind)));
	Out.Progress = HoldId == T.Id ? static_cast<float>(HoldTime / z1::events::PryHold) : -1.f;
	return true;
}

void AZ1EventsModule::MarkCompass()
{
	UZ1GameSubsystem* Game = GameState();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AZ1HUD* Hud = PC ? Cast<AZ1HUD>(PC->GetHUD()) : nullptr;
	if (!Game || !Hud) return;
	const FVector Me = Game->ViewerGamePos();
	for (const z1::events::Mark& M : Store.Marks(Now()))
	{
		const double D = FMath::Sqrt(FMath::Square(M.X - Me.X) + FMath::Square(M.Z - Me.Z));
		if (D > (M.Near > 0 ? M.Near : z1::events::FarShow)) continue;
		Hud->Model.Compass.Heard("ev:" + M.Key, M.Label, z1::hud::BearingTo(Me.X, Me.Z, M.X, M.Z),
			static_cast<float>(FMath::Max(3.0, D - M.R * 0.5)), M.Strong);
	}
}

// a column of round puffs, the landmark for a wreck or a flare. They are solid, so instead of fading they shrink away
// at the top; they are made the first time they are needed and go with the crate.
void AZ1EventsModule::DrawSmoke(USceneComponent* Box, TArray<TObjectPtr<UStaticMeshComponent>>& Puffs, const FColor& Colour, const FVector& GameFrom, double Life, double Rise, double FromSize, double ToSize, bool bOn)
{
	constexpr int32 Count = 12;
	if (bOn && Puffs.Num() == 0)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			UStaticMeshComponent* Puff = Piece(Box, Z1Art::Sphere(), Colour, GameFrom, FVector(FromSize));
			Puff->SetCastShadow(false);
			Puffs.Add(Puff);
		}
	}
	for (int32 I = 0; I < Puffs.Num(); ++I)
	{
		UStaticMeshComponent* Puff = Puffs[I];
		Puff->SetVisibility(bOn);
		if (!bOn) continue;
		const double T = FMath::Frac(Now() / Life + static_cast<double>(I) / Count);
		const double Size = FMath::Lerp(FromSize, ToSize, T) * FMath::Min(1.0, (1.0 - T) * 4.0);
		const double Sway = FMath::Sin(I * 2.4 + T * 3.0) * 0.3 * ToSize * T;
		Puff->SetRelativeLocation(FVector(GameFrom.Z + Sway, GameFrom.X + Sway * 0.5, GameFrom.Y + Rise * T) * Z1Coords::CM);
		Puff->SetRelativeScale3D(FVector(Size));
	}
}

void AZ1EventsModule::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UZ1GameSubsystem* Game = GameState();
	if (!Game) return;
	const double Time = Now();
	const FVector Me = Game->ViewerGamePos();
	const double Speed = DeltaSeconds > 0 ? FVector::Dist2D(FVector(Me.X, Me.Z, 0), FVector(LastPos.X, LastPos.Z, 0)) / DeltaSeconds : 0.0;
	LastPos = Me;
	Pry.Step(DeltaSeconds, Speed);

	if (HoldId != 0)
	{
		const z1::events::Target T = Looking();
		if (!T.Found || T.Id != HoldId) HoldId = 0;
		else if ((HoldTime += DeltaSeconds) >= z1::events::PryHold)
		{
			const TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
			Body->SetStringField(TEXT("kind"), TEXT("event"));
			Body->SetNumberField(TEXT("id"), HoldId);
			Game->Send(TEXT("interact"), Body);
			HoldId = 0;
		}
	}

	if ((MarkTime -= DeltaSeconds) <= 0) { MarkTime = 0.25; MarkCompass(); }
	const bool bHeliSound = (HeliSoundTime -= DeltaSeconds) <= 0;
	if (bHeliSound) HeliSoundTime = 0.3;

	for (auto& Pair : Views)
	{
		FZ1EventView& View = Pair.Value;
		const z1::events::Event* E = Store.Find(Pair.Key);
		if (!E) continue;
		if (View.Flare)
		{
			const bool bBurning = E->Flare - (Time - E->Recv) > 0;
			View.Flare->SetIntensity(bBurning ? 40000.f * (0.75f + 0.25f * FMath::PerlinNoise1D(static_cast<float>(Time) * 11.f)) : 0.f);
		}
		if (View.Box && E->Kind == "drop")
		{
			const double Away = FMath::Sqrt(FMath::Square(E->X - Me.X) + FMath::Square(E->Z - Me.Z));
			const bool bBurning = E->Flare - (Time - E->Recv) > 0;
			DrawSmoke(View.Box, View.FlareSmoke, FColor(207, 129, 124), FVector(0, 0.3, 0.9), 5.0, 7.0, 0.2, 1.4, bBurning && Away < 400.0);
			DrawSmoke(View.Box, View.WreckSmoke, FColor(111, 111, 108), FVector(0, 1.5, 0), 9.0, 20.0, 0.6, 3.6, E->Crash && Away < 700.0);
		}
		if (!View.Heli) continue;
		const z1::events::Pose P = z1::events::Fly(View.Flight, Time, E->Crash);
		if (P.Gone)
		{
			View.Flight.Flown = true;
			TArray<USceneComponent*> Parts;
			View.Heli->GetChildrenComponents(true, Parts);
			for (USceneComponent* Child : Parts) Child->DestroyComponent();
			View.Heli->DestroyComponent();
			View.Heli = nullptr;
			View.Rotor = nullptr;
			continue;
		}
		View.Heli->SetVisibility(P.Visible, true);
		if (!P.Visible) continue;
		const double Ground = Game->IsWorldLoaded() ? Game->Rules().HeightAt(P.X, P.Z) : E->Y;
		View.Heli->SetWorldLocationAndRotation(Z1Coords::ToUE(P.X, Ground + P.Alt, P.Z),
			FRotator(FMath::RadiansToDegrees(-P.Pitch), Z1Coords::YawToUE(P.Yaw), FMath::RadiansToDegrees(P.Roll)));
		if (View.Rotor && !P.Wrecked) View.Rotor->AddLocalRotation(FRotator(0.0, 1490.0 * DeltaSeconds, 0.0));
		// the audio folder hears this as the helicopter's loop and keeps it at the latest spot
		if (bHeliSound && !(E->Crash && E->Phase != "inbound")) Game->OnLocalSound.Broadcast(TEXT("loop:heli"), FVector(P.X, Ground + P.Alt, P.Z));
	}
}
