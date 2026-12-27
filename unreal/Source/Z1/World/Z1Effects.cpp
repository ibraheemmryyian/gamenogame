#include "World/Z1Effects.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Net/Z1NetSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

namespace
{
	constexpr int32 MaxBits = 900;

	double Z1Number(const FJsonObject& O, const TCHAR* Field, double Default = 0.0)
	{
		double V = Default;
		O.TryGetNumberField(Field, V);
		return V;
	}

	bool Z1Triple(const FJsonObject& O, const TCHAR* Field, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!O.TryGetArrayField(Field, List) || List->Num() < 3) return false;
		Out = FVector((*List)[0]->AsNumber(), (*List)[1]->AsNumber(), (*List)[2]->AsNumber());
		return true;
	}
}

void AZ1Effects::InitModule(UZ1GameSubsystem& Game)
{
	const FLinearColor Colours[ColourCount] = {
		FLinearColor(1.0f, 0.72f, 0.25f), FLinearColor(0.12f, 0.004f, 0.002f), FLinearColor(1.0f, 0.28f, 0.02f),
		FLinearColor(0.09f, 0.085f, 0.08f), FLinearColor(0.26f, 0.19f, 0.11f)
	};
	for (const FLinearColor& Colour : Colours) Batches.Add(Z1Art::Instances(this, Z1Art::Cube(), Colour, false, false));
	Game.OnMessage.AddUObject(this, &AZ1Effects::HandleMessage);
	Game.Net()->OnActors.AddUObject(this, &AZ1Effects::HandleActors);
}

void AZ1Effects::HandleActors(const z1::ActorSnapshot& Snapshot)
{
	Actors.Reset();
	for (const z1::ActorRec& A : Snapshot.List) Actors.Add(A.Id, FVector(A.X, A.Y, A.Z));
}

void AZ1Effects::Sound(const TCHAR* Name, const FVector& At) const
{
	if (UZ1GameSubsystem* Game = GameState()) Game->OnLocalSound.Broadcast(FString(Name), At);
}

void AZ1Effects::Burst(EColour Colour, const FVector& At, int32 Count, double Speed, double Size, double Life, double Gravity, const FVector& Push)
{
	for (int32 I = 0; I < Count && Bits.Num() < MaxBits; ++I)
	{
		FBit Bit;
		Bit.Colour = Colour;
		Bit.Pos = At;
		Bit.Vel = FMath::VRand() * Speed * FMath::FRandRange(0.3, 1.0) + Push;
		Bit.Size = Size * FMath::FRandRange(0.6, 1.4);
		Bit.Life = Life * FMath::FRandRange(0.7, 1.3);
		Bit.Gravity = Gravity;
		Bit.Grow = Colour == Smoke ? Size * 1.5 : 0.0;
		Bits.Add(Bit);
	}
}

void AZ1Effects::Glow(const FVector& At, double Radius, double Seconds, double Intensity, bool bFlames)
{
	FGlow Item;
	Item.Pos = At;
	Item.Radius = Radius;
	Item.Left = Seconds;
	Item.bFlames = bFlames;
	Item.Light = NewObject<UPointLightComponent>(this);
	Item.Light->SetMobility(EComponentMobility::Movable);
	Item.Light->SetupAttachment(RootComponent);
	Item.Light->SetCastShadows(false);
	Item.Light->RegisterComponent();
	Item.Light->SetWorldLocation(Z1Coords::ToUE(At + FVector(0.0, 1.2, 0.0)));
	Item.Light->SetLightColor(FLinearColor(1.0f, 0.55f, 0.2f));
	Item.Light->SetAttenuationRadius(static_cast<float>(Radius * 500.0));
	Item.Light->SetIntensity(static_cast<float>(Intensity));
	Glows.Add(Item);
}

void AZ1Effects::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Message.IsValid()) return;
	const FJsonObject& M = *Message;
	const FVector At(Z1Number(M, TEXT("x")), Z1Number(M, TEXT("y")), Z1Number(M, TEXT("z")));
	const int32 Id = static_cast<int32>(Z1Number(M, TEXT("id"), -1.0));

	if (Type == TEXT("shot"))
	{
		FVector From, Hit;
		if (Id == Game->MyId || !Z1Triple(M, TEXT("o"), From) || !Z1Triple(M, TEXT("hit"), Hit)) return;
		const FVector Way = Hit - From;
		const double Length = Way.Size();
		if (Length < 0.1) return;
		const FVector Dir = Way / Length;
		FString Item, What;
		M.TryGetStringField(TEXT("item"), Item);
		M.TryGetStringField(TEXT("what"), What);
		if (Item != TEXT("bow"))
		{
			FBit Streak;
			Streak.Colour = Tracer;
			Streak.Pos = From + Dir * (Length * 0.5);
			Streak.Vel = Dir;
			Streak.Length = Length;
			Streak.Size = 0.015;
			Streak.Life = 0.07;
			Bits.Add(Streak);
			Burst(Flame, From, 5, 1.5, 0.08, 0.06, 0.0, Dir * 3.0);
		}
		if (What == TEXT("wall")) Burst(Chip, Hit, 9, 2.5, 0.03, 0.6, 9.8, Dir * -1.5);
		// a bullet that passes close is heard going by
		const FVector Head = Game->ViewerGamePos() + FVector(0.0, 1.5, 0.0);
		const double Along = FVector::DotProduct(Head - From, Dir);
		if (Along > 4.0 && Along < Length && FVector::Dist(From + Dir * Along, Head) < 2.4) Sound(TEXT("whizz"), From + Dir * Along);
	}
	else if (Type == TEXT("swing"))
	{
		const FVector* Where = Actors.Find(Id);
		if (Where && Id != Game->MyId) Sound(TEXT("swing_mid"), *Where + FVector(0.0, 1.2, 0.0));
	}
	else if (Type == TEXT("blood"))
	{
		const FVector Push(Z1Number(M, TEXT("dx")) * 2.0, 0.6, Z1Number(M, TEXT("dz")) * 2.0);
		bool bHead = false;
		M.TryGetBoolField(TEXT("head"), bHead);
		Burst(Blood, At, bHead ? 22 : 12, 1.6, 0.035, 0.55, 9.8, Push);
		Sound(TEXT("hit"), At);
	}
	else if (Type == TEXT("boom"))
	{
		const double R = Z1Number(M, TEXT("r"), 8.0);
		Burst(Flame, At + FVector(0.0, 0.5, 0.0), 40, R, 0.5, 0.45, 0.0);
		Burst(Smoke, At + FVector(0.0, 0.8, 0.0), 30, R * 0.35, 0.8, 3.0, -0.6);
		Burst(Chip, At + FVector(0.0, 0.2, 0.0), 40, R * 1.6, 0.09, 1.4, 9.8, FVector(0.0, 5.0, 0.0));
		Glow(At, R, 0.35, 60000.0, false);
	}
	else if (Type == TEXT("fire"))
	{
		const double R = Z1Number(M, TEXT("r"), 2.0);
		Glow(At, R, Z1Number(M, TEXT("s"), 10.0), 6000.0, true);
	}
	else if (Type == TEXT("pour"))
	{
		Burst(Chip, At + FVector(0.0, 1.0, 0.0), 14, 1.8, 0.03, 1.0, 9.8);
		Burst(Smoke, At, 5, 0.6, 0.35, 1.6, 0.0);
		Sound(TEXT("z_scream"), At);
	}
	else if (Type == TEXT("treehit"))
	{
		if (!Game->IsWorldLoaded() || Id < 0 || Id >= static_cast<int32>(Game->Rules().Trees.size())) return;
		const z1::Tree& Tree = Game->Rules().Trees[Id];
		const FVector Trunk(Tree.X, Tree.Y + 1.1, Tree.Z);
		// the chips come off the side you are on (game space: y is up)
		FVector Toward = Game->ViewerGamePos() - Trunk;
		Toward.Y = 0.0;
		Burst(Chip, Trunk + Toward.GetSafeNormal() * (0.25 * Tree.S), 14, 1.6, 0.03, 0.8, 9.8);
	}
}

void AZ1Effects::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Batches.Num() != ColourCount) return;
	const double Dt = DeltaSeconds;

	for (int32 I = Glows.Num() - 1; I >= 0; --I)
	{
		FGlow& Item = Glows[I];
		Item.Left -= Dt;
		if (Item.Left <= 0.0)
		{
			if (Item.Light) Item.Light->DestroyComponent();
			Glows.RemoveAtSwap(I);
			continue;
		}
		if (!Item.bFlames) continue;
		Item.Spawn += Dt * 18.0 * FMath::Max(0.5, Item.Radius);
		for (; Item.Spawn >= 1.0; Item.Spawn -= 1.0)
		{
			const double A = FMath::FRandRange(0.0, 2.0 * UE_DOUBLE_PI), D = FMath::Sqrt(FMath::FRand()) * Item.Radius;
			const FVector Foot = Item.Pos + FVector(FMath::Cos(A) * D, 0.1, FMath::Sin(A) * D);
			Burst(FMath::FRand() < 0.2f ? Smoke : Flame, Foot, 1, 0.15, 0.18, 0.7, -1.2, FVector(0.0, 1.0, 0.0));
		}
		if (Item.Light) Item.Light->SetIntensity(static_cast<float>(FMath::FRandRange(4500.0, 7500.0)));
	}

	TArray<FTransform> Out[ColourCount];
	for (int32 I = Bits.Num() - 1; I >= 0; --I)
	{
		FBit& Bit = Bits[I];
		Bit.Age += Dt;
		if (Bit.Age > Bit.Life)
		{
			Bits.RemoveAtSwap(I);
			continue;
		}
		if (Bit.Length > 0.0)
		{
			Out[Bit.Colour].Emplace(Z1Coords::DirToUE(Bit.Vel).Rotation(), Z1Coords::ToUE(Bit.Pos), FVector(Bit.Length, Bit.Size, Bit.Size));
			continue;
		}
		Bit.Vel.Y -= Bit.Gravity * Dt;
		Bit.Pos += Bit.Vel * Dt;
		Bit.Size += Bit.Grow * Dt;
		// shrink away at the end instead of popping
		const double Fade = FMath::Clamp((Bit.Life - Bit.Age) / (Bit.Life * 0.3), 0.0, 1.0);
		Out[Bit.Colour].Emplace(FQuat::Identity, Z1Coords::ToUE(Bit.Pos), FVector(Bit.Size * Fade));
	}
	for (int32 C = 0; C < ColourCount; ++C)
	{
		if (Batches[C]->GetInstanceCount() == 0 && Out[C].Num() == 0) continue;
		Batches[C]->ClearInstances();
		if (Out[C].Num() > 0) Batches[C]->AddInstances(Out[C], false, true);
	}
}
