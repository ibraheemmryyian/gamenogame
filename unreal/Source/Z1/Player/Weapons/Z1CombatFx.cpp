#include "Weapons/Z1CombatFx.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Scene.h"
#include "Player/Rules/Z1RulesWorld.h"

namespace
{
	bool Z1Triple(const FJsonObject& M, const TCHAR* Name, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
		if (!M.TryGetArrayField(Name, Parts) || Parts->Num() < 3) return false;
		Out = FVector((*Parts)[0]->AsNumber(), (*Parts)[1]->AsNumber(), (*Parts)[2]->AsNumber());
		return true;
	}
	double Z1Num(const FJsonObject& M, const TCHAR* Name, double Fallback = 0)
	{
		double Value = Fallback;
		M.TryGetNumberField(Name, Value);
		return Value;
	}
	z1::player::Vec3 Z1Vec(const FVector& V) { return { V.X, V.Y, V.Z }; }
}

AZ1CombatFx::AZ1CombatFx()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AZ1CombatFx::InitModule(UZ1GameSubsystem& Game)
{
	if (Game.IsWorldLoaded()) World = MakeUnique<z1::player::RulesWorld>(Game.Rules());
	Game.OnMessage.AddUObject(this, &AZ1CombatFx::HandleMessage);

	Flash = NewObject<UPointLightComponent>(this);
	Flash->SetMobility(EComponentMobility::Movable);
	Flash->IntensityUnits = ELightUnits::Candelas;
	Flash->SetCastShadows(false);
	Flash->SetupAttachment(GetRootComponent());
	Flash->RegisterComponent();
	Flash->SetLightColor(FLinearColor(1.f, 0.6f, 0.25f));
	Flash->SetAttenuationRadius(1600.f);
	Flash->SetVisibility(false);
}

void AZ1CombatFx::OwnShot(const FVector& From, const FVector& To, bool bSuppressed, bool bBow, bool bWall)
{
	const FVector A = Z1Coords::ToUE(From), B = Z1Coords::ToUE(To);
	const FVector Along = (B - A).GetSafeNormal();
	if (!bBow)
	{
		if (!bSuppressed && Flash)
		{
			Flash->SetWorldLocation(A + Along * 40.0);
			Flash->SetIntensity(26.f);
			Flash->SetVisibility(true);
			FlashLeft = 0.07f;
		}
		FBit Tracer;
		Tracer.bTracer = true;
		Tracer.Mesh = Z1Art::Part(this, Z1Art::Cube(), FLinearColor(3.0f, 1.9f, 0.9f));
		Tracer.From = A;
		Tracer.To = B;
		Tracer.Life = static_cast<float>(((B - A).Size() + 900.0) / 33000.0); // 9 m of light at 330 m/s
		Tracer.Mesh->SetWorldScale3D(FVector::ZeroVector);
		Tracer.Mesh->SetCastShadow(false);
		Bits.Add(Tracer);
	}
	if (!bWall) return; // the audio folder plays what the bullet struck
	for (int32 I = 0; I < 5; I++)
	{
		FBit Dust;
		Dust.Mesh = Z1Art::Part(this, Z1Art::Sphere(), FLinearColor(0.22f, 0.2f, 0.17f));
		Dust.From = B;
		Dust.To = B + (-Along + FMath::VRand() * 0.7) * 60.0;
		Dust.Life = FMath::FRandRange(0.35f, 0.7f);
		Dust.Mesh->SetWorldLocation(B);
		Dust.Mesh->SetWorldScale3D(FVector(0.04));
		Dust.Mesh->SetCastShadow(false);
		Bits.Add(Dust);
	}
}

void AZ1CombatFx::Jolt(double Amount)
{
	const UZ1GameSubsystem* State = GameState();
	if (State && State->LocalPlayer.IsValid()) State->LocalPlayer->AddShake(Amount);
}

void AZ1CombatFx::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	UZ1GameSubsystem* State = GameState();
	if (!State || !Message.IsValid()) return;
	const FJsonObject& M = *Message;

	if (Type == TEXT("welcome"))
	{
		for (FThrown& Each : Thrown) Each.Mesh->DestroyComponent();
		Thrown.Reset();
	}
	else if (Type == TEXT("shot") && static_cast<int32>(Z1Num(M, TEXT("id"), -1)) != State->MyId)
	{
		FVector O, D, Hit;
		if (!Z1Triple(M, TEXT("o"), O) || !Z1Triple(M, TEXT("d"), D) || !Z1Triple(M, TEXT("hit"), Hit)) return;
		const AZ1PlayerPawnBase* Pawn = State->LocalPlayer.Get();
		z1::player::Vec3 At;
		if (Pawn && z1::player::Whizz(Z1Vec(Pawn->GetGamePos()), Z1Vec(O), Z1Vec(D), Z1Vec(Hit), At)) Jolt(0.35);
	}
	else if (Type == TEXT("boom"))
	{
		if (const AZ1PlayerPawnBase* Pawn = State->LocalPlayer.Get())
		{
			const FVector Feet = Pawn->GetGamePos();
			Jolt(z1::player::BoomShake(FVector2D(Z1Num(M, TEXT("x")) - Feet.X, Z1Num(M, TEXT("z")) - Feet.Z).Size()));
		}
	}
	else if (Type == TEXT("throw"))
	{
		FVector O, V;
		if (!Z1Triple(M, TEXT("o"), O) || !Z1Triple(M, TEXT("v"), V) || !World) return;
		FString Item;
		M.TryGetStringField(TEXT("item"), Item);
		FThrown Each;
		Each.State.p = Z1Vec(O);
		Each.State.v = Z1Vec(V);
		Each.State.molotov = Item == TEXT("molotov");
		const double Fuse = Z1Num(M, TEXT("fuse"));
		Each.State.life = Fuse != 0 ? Fuse : Each.State.molotov ? 4 : 6;
		Each.Mesh = Z1Art::Part(this, Z1Art::Sphere(), FLinearColor(0.02f, 0.02f, 0.02f));
		Each.Mesh->SetWorldScale3D(FVector(0.1));
		Each.Mesh->SetWorldLocation(Z1Coords::ToUE(O));
		Thrown.Add(Each);
	}
}

void AZ1CombatFx::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);

	if (FlashLeft > 0.f)
	{
		FlashLeft -= Dt;
		if (FlashLeft <= 0.f && Flash) Flash->SetVisibility(false);
	}

	for (int32 I = Bits.Num() - 1; I >= 0; I--)
	{
		FBit& Bit = Bits[I];
		Bit.Age += Dt;
		if (Bit.Age >= Bit.Life)
		{
			Bit.Mesh->DestroyComponent();
			Bits.RemoveAtSwap(I);
			continue;
		}
		if (!Bit.bTracer)
		{
			const float K = Bit.Age / Bit.Life;
			Bit.Mesh->SetWorldLocation(FMath::Lerp(Bit.From, Bit.To, K));
			Bit.Mesh->SetWorldScale3D(FVector(FMath::Lerp(0.04f, 0.16f, K)));
			continue;
		}
		const FVector Path = Bit.To - Bit.From;
		const double Length = FMath::Max(Path.Size(), 1.0), Head = Bit.Age * 33000.0;
		const FVector A = Bit.From + Path * FMath::Clamp((Head - 900.0) / Length, 0.0, 1.0);
		const FVector B = Bit.From + Path * FMath::Clamp(Head / Length, 0.0, 1.0);
		Bit.Mesh->SetWorldLocationAndRotation((A + B) * 0.5, Path.Rotation());
		Bit.Mesh->SetWorldScale3D(FVector((B - A).Size() / 100.0, 0.012, 0.012));
	}

	for (int32 I = Thrown.Num() - 1; I >= 0; I--)
	{
		FThrown& Each = Thrown[I];
		if (!World || !z1::player::StepFlying(*World, Each.State, Dt))
		{
			Each.Mesh->DestroyComponent();
			Thrown.RemoveAtSwap(I);
			continue;
		}
		Each.Mesh->SetWorldLocation(Z1Coords::ToUE(Each.State.p.x, Each.State.p.y, Each.State.p.z));
	}
}
