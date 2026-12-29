#include "Z1HeldItemComponent.h"
#include "Art/Z1ModelArt.h"
#include "Art/Rules/Z1ItemModels.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Z1Art.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "../Rules/Z1PlayerItems.h"

namespace
{
	const FLinearColor Z1Metal(0.022f, 0.022f, 0.024f);
	const FLinearColor Z1Dark(0.008f, 0.008f, 0.01f);
	const FLinearColor Z1Wood(0.15f, 0.06f, 0.02f);
	const FLinearColor Z1Steel(0.34f, 0.35f, 0.38f);
	const FLinearColor Z1Red(0.26f, 0.01f, 0.008f);
	const FLinearColor Z1Olive(0.07f, 0.09f, 0.04f);
	const FLinearColor Z1Pale(0.7f, 0.7f, 0.6f);
}

void UZ1HeldItemComponent::Add(UStaticMesh* Mesh, const FVector& LocationCm, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(GetOwner());
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetStaticMesh(Mesh);
	// only the engine's shapes are painted a flat colour
	if (Mesh == Z1Art::Cube() || Mesh == Z1Art::Cylinder()) Part->SetMaterial(0, Z1Art::Color(Part, Color));
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCastShadow(bCastShadows);
	Part->SetupAttachment(this);
	Part->SetRelativeLocationAndRotation(LocationCm, Rotation);
	Part->SetRelativeScale3D(Scale);
	Part->RegisterComponent();
	Parts.Add(Part);
}

// the engine's cube and cylinder are 100 cm across, so a scale of 1 is one metre
void UZ1HeldItemComponent::Box(double Length, double Width, double Height, double Forward, double Up, const FLinearColor& Color)
{
	Add(Z1Art::Cube(), FVector(Forward * 100.0, 0.0, Up * 100.0), FRotator::ZeroRotator, FVector(Length, Width, Height), Color);
	Tip = FMath::Max(Tip, Forward + Length * 0.5);
	Top = FMath::Max(Top, Up + Height * 0.5);
}

void UZ1HeldItemComponent::Rod(double Radius, double Back, double Front, double Up, const FLinearColor& Color)
{
	Add(Z1Art::Cylinder(), FVector((Back + Front) * 50.0, 0.0, Up * 100.0), FRotator(90.0, 0.0, 0.0), FVector(Radius * 2.0, Radius * 2.0, FMath::Abs(Front - Back)), Color);
	Tip = FMath::Max(Tip, Front);
	Top = FMath::Max(Top, Up + Radius);
}

// arms posed around the item, riding with it (Tools/art/build_arms.py); only the first-person copy hides its stock
void UZ1HeldItemComponent::AddArms(const FString& Id)
{
	if (!bHideStock) return;
	const char* Model = Id.IsEmpty() ? "fists" : z1::art::ModelFor(TCHAR_TO_UTF8(*Id));
	if (!Model) return;
	if (UStaticMesh* Arms = Z1Models3D::Find(TEXT("Items"), TEXT("arms_") + FString(UTF8_TO_TCHAR(Model))))
	{
		Add(Arms, FVector::ZeroVector, FRotator::ZeroRotator, FVector::OneVector, FLinearColor::Black);
		bArms = true;
	}
}

void UZ1HeldItemComponent::SetItem(const FString& Id)
{
	if (Id == Current) return;
	Current = Id;
	for (UStaticMeshComponent* Part : Parts)
		if (Part) Part->DestroyComponent();
	Parts.Reset();
	Top = 0.02; Tip = 0.05;
	const bool bStock = !bHideStock;
	bArms = false;
	AddArms(Id);

	if (Id.IsEmpty()) return;
	// a real model, when it has been imported, keeps its own materials; the shapes below are the stand-in
	if (UStaticMesh* Model = Z1Models3D::Item(Id))
	{
		Add(Model, FVector::ZeroVector, FRotator::ZeroRotator, FVector::OneVector, FLinearColor::Black);
		const FBox ModelBox = Model->GetBoundingBox();
		Tip = FMath::Max(Tip, ModelBox.Max.X / 100.0);
		Top = FMath::Max(Top, ModelBox.Max.Z / 100.0);
		return;
	}
	if (Id == TEXT("pistol")) { Box(0.045, 0.03, 0.11, -0.01, -0.03, Z1Dark); Box(0.2, 0.032, 0.04, 0.07, 0.035, Z1Metal); }
	else if (Id == TEXT("rifle")) { Rod(0.012, 0.25, 0.95, 0.04, Z1Metal); Box(0.55, 0.05, 0.07, 0.08, 0.02, Z1Wood); Rod(0.018, 0.05, 0.3, 0.1, Z1Dark); if (bStock) Box(0.22, 0.045, 0.11, -0.27, -0.02, Z1Wood); }
	else if (Id == TEXT("carbine")) { Box(0.42, 0.05, 0.08, 0.12, 0.03, Z1Metal); Rod(0.011, 0.33, 0.62, 0.04, Z1Dark); Box(0.06, 0.035, 0.14, 0.12, -0.06, Z1Dark); Box(0.01, 0.006, 0.03, 0.58, 0.07, Z1Dark); if (bStock) Box(0.2, 0.04, 0.1, -0.2, 0.0, Z1Dark); }
	else if (Id == TEXT("shotgun")) { Rod(0.018, 0.15, 0.9, 0.04, Z1Metal); Rod(0.022, 0.35, 0.6, 0.0, Z1Wood); Box(0.2, 0.05, 0.08, 0.05, 0.02, Z1Metal); if (bStock) Box(0.3, 0.045, 0.11, -0.22, -0.02, Z1Wood); }
	else if (Id == TEXT("bow")) { Box(0.03, 0.025, 0.12, 0.0, 0.0, Z1Wood); Box(0.025, 0.02, 0.5, -0.08, 0.3, Z1Wood); Box(0.025, 0.02, 0.5, -0.08, -0.3, Z1Wood); }
	else if (Id == TEXT("knife")) { Rod(0.014, -0.08, 0.04, 0.0, Z1Dark); Box(0.18, 0.004, 0.03, 0.15, 0.0, Z1Steel); }
	else if (Id == TEXT("machete")) { Rod(0.015, -0.08, 0.06, 0.0, Z1Dark); Box(0.45, 0.004, 0.05, 0.3, 0.005, Z1Steel); }
	else if (Id == TEXT("bat")) { Rod(0.025, -0.08, 0.77, 0.0, Z1Wood); }
	else if (Id == TEXT("crowbar")) { Rod(0.011, -0.08, 0.67, 0.0, Z1Red); Box(0.02, 0.02, 0.09, 0.66, 0.04, Z1Red); }
	else if (Id == TEXT("axe")) { Rod(0.016, -0.08, 0.64, 0.0, Z1Wood); Box(0.12, 0.025, 0.17, 0.58, 0.06, Z1Metal); }
	else if (Id == TEXT("sledge")) { Rod(0.018, -0.08, 0.77, 0.0, Z1Wood); Box(0.08, 0.08, 0.22, 0.74, 0.0, Z1Metal); }
	else if (Id == TEXT("hammer")) { Rod(0.013, -0.08, 0.24, 0.0, Z1Wood); Box(0.03, 0.03, 0.12, 0.23, 0.02, Z1Metal); }
	else if (Id == TEXT("flashlight")) { Rod(0.02, -0.05, 0.15, 0.0, Z1Dark); }
	else if (Id == TEXT("grenade")) { Rod(0.025, -0.04, 0.06, 0.0, Z1Olive); }
	else
	{
		const z1::player::ItemDef* Def = z1::player::FindItem(TCHAR_TO_UTF8(*Id));
		const FString Kind = Def ? FString(UTF8_TO_TCHAR(Def->kind)) : FString();
		if (Kind == TEXT("drink")) Rod(0.032, -0.07, 0.07, 0.0, FLinearColor(0.1f, 0.25f, 0.5f));
		else if (Kind == TEXT("med")) { Box(0.11, 0.08, 0.05, 0.0, 0.0, Z1Pale); Box(0.04, 0.082, 0.02, 0.0, 0.02, Z1Red); }
		else if (Kind == TEXT("food")) Rod(0.035, -0.05, 0.05, 0.0, FLinearColor(0.45f, 0.26f, 0.07f));
		else Box(0.07, 0.07, 0.07, 0.0, 0.0, FLinearColor(0.13f, 0.12f, 0.09f));
	}
}

FVector UZ1HeldItemComponent::MuzzleLocation() const
{
	return GetComponentTransform().TransformPosition(FVector(Tip * 100.0, 0.0, Top * 60.0));
}
