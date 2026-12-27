#include "Z1BodyComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Z1Art.h"
#include "Core/Z1Shapes.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	enum EZ1Part
	{
		PartTorso, PartHips, PartHead, PartHair,
		PartUpperR, PartForeR, PartHandR, PartUpperL, PartForeL, PartHandL,
		PartThighR, PartShinR, PartFootR, PartThighL, PartShinL, PartFootL,
		PartCount
	};
}

UStaticMeshComponent* UZ1BodyComponent::Add(UStaticMesh* Mesh, const FLinearColor& Color)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(GetOwner());
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetStaticMesh(Mesh);
	Part->SetMaterial(0, Z1Art::Color(Part, Color));
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetupAttachment(this);
	Part->RegisterComponent();
	Part->SetVisibility(IsVisible());
	Parts.Add(Part);
	return Part;
}

void UZ1BodyComponent::Build(const FLinearColor& Coat)
{
	if (Parts.Num() > 0) return;
	const FLinearColor Legs(0.022f, 0.022f, 0.03f), Skin(0.33f, 0.18f, 0.12f), Boots(0.03f, 0.015f, 0.008f), Hair(0.02f, 0.012f, 0.006f);
	for (int32 I = 0; I < PartCount; ++I)
	{
		const bool bSkin = I == PartHead || I == PartHandR || I == PartHandL;
		const bool bLeg = I == PartHips || I == PartThighR || I == PartShinR || I == PartThighL || I == PartShinL;
		const bool bFoot = I == PartFootR || I == PartFootL;
		// our own shapes (Core/Z1Shapes): a soft box for the trunk and boots, a sleeve with a hand for the forearms
		UStaticMesh* Mesh = bSkin ? Z1Art::Sphere() : I == PartHair ? Z1Shapes::Hair()
			: (bFoot || I == PartTorso || I == PartHips) ? Z1Shapes::SoftBox()
			: (I == PartForeR || I == PartForeL) ? Z1Shapes::Arm() : Z1Art::Cylinder();
		Add(Mesh, bSkin ? Skin : bLeg ? Legs : bFoot ? Boots : I == PartHair ? Hair : Coat);
	}
}

// a cylinder stretched from one joint to the next
void UZ1BodyComponent::Limb(int32 Part, const z1::player::Vec3& From, const z1::player::Vec3& To, double Thick)
{
	const FVector A = Local(From), B = Local(To), Delta = B - A;
	const double Length = Delta.Size();
	Parts[Part]->SetRelativeLocationAndRotation((A + B) * 0.5, FQuat::FindBetweenNormals(FVector::UpVector, Delta.GetSafeNormal()));
	Parts[Part]->SetRelativeScale3D(FVector(Thick, Thick, (Length + Thick * 40.0) / 100.0)); // a little over, to close the joints
}

void UZ1BodyComponent::Blob(int32 Part, const z1::player::Vec3& At, const FVector& Scale)
{
	Parts[Part]->SetRelativeLocation(Local(At));
	Parts[Part]->SetRelativeScale3D(Scale);
}

void UZ1BodyComponent::Pose(const z1::player::Rig& R)
{
	if (Parts.Num() < PartCount) return;
	// the chest: up the spine, shoulders across
	const FVector Pelvis = Local(R.pelvis), Chest = Local(R.chest);
	const FVector Up = (Chest - Pelvis).GetSafeNormal(), Across = (Local(R.shoulderR) - Local(R.shoulderL)).GetSafeNormal();
	Parts[PartTorso]->SetRelativeLocationAndRotation((Pelvis + Chest) * 0.5 + Up * 4.0, FRotationMatrix::MakeFromZY(Up, Across).ToQuat());
	Parts[PartTorso]->SetRelativeScale3D(FVector(0.22, 0.36, 0.52));
	Blob(PartHips, R.pelvis, FVector(0.2, 0.3, 0.18));
	Blob(PartHead, R.head, FVector(0.23));
	Blob(PartHair, R.head, FVector(0.23));

	Limb(PartUpperR, R.shoulderR, R.elbowR, 0.11);
	Limb(PartForeR, R.elbowR, R.handR, 0.085);
	Blob(PartHandR, R.handR, FVector(0.09));
	Limb(PartUpperL, R.shoulderL, R.elbowL, 0.11);
	Limb(PartForeL, R.elbowL, R.handL, 0.085);
	Blob(PartHandL, R.handL, FVector(0.09));

	Limb(PartThighR, R.hipR, R.kneeR, 0.15);
	Limb(PartShinR, R.kneeR, R.footR, 0.115);
	Limb(PartThighL, R.hipL, R.kneeL, 0.15);
	Limb(PartShinL, R.kneeL, R.footL, 0.115);
	Blob(PartFootR, { R.footR.x, R.footR.y, R.footR.z + .06 }, FVector(0.25, 0.11, 0.09));
	Blob(PartFootL, { R.footL.x, R.footL.y, R.footL.z + .06 }, FVector(0.25, 0.11, 0.09));
}
