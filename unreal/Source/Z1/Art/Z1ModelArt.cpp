#include "Art/Z1ModelArt.h"
#include "Art/Rules/Z1ItemModels.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Misc/PackageName.h"

namespace Z1Models3D
{
	UStaticMesh* Find(const TCHAR* Category, const FString& Name)
	{
		const FString Asset = TEXT("SM_") + Name;
		for (const TCHAR* Root : {TEXT("/Game/Z1/Art/"), TEXT("/Game/Z1/Open/")})
		{
			const FString Package = FString(Root) + Category + TEXT("/") + Asset;
			if (FPackageName::DoesPackageExist(Package)) return LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + Asset));
		}
		return nullptr;
	}

	UInstancedStaticMeshComponent* Instances(AActor* Owner, UStaticMesh* Mesh, bool bShadows)
	{
		UInstancedStaticMeshComponent* Made = NewObject<UInstancedStaticMeshComponent>(Owner);
		Made->SetMobility(EComponentMobility::Movable);
		Made->SetStaticMesh(Mesh);
		Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Made->SetCastShadow(bShadows);
		Made->SetupAttachment(Owner->GetRootComponent());
		Made->RegisterComponent();
		return Made;
	}

	UStaticMesh* Item(const FString& Id)
	{
		const char* Model = z1::art::ModelFor(TCHAR_TO_UTF8(*Id));
		return Model ? Find(TEXT("Items"), FString(UTF8_TO_TCHAR(Model))) : nullptr;
	}

	FTransform OnGround(const UStaticMesh& Mesh, const FVector& Where, double Yaw)
	{
		const FBox Box = Mesh.GetBoundingBox();
		const FVector Size = Box.GetSize();
		// long, thin and upright when held (a gun, an axe): laid on its side
		const bool bOnSide = Size.X > Size.Z && Size.Z > Size.Y * 1.3;
		const double Scale = FMath::Clamp(22.0 / FMath::Max(1.0, Size.GetMax()), 1.0, 2.0);
		const FQuat Turn = FRotator(0.0, Yaw, 0.0).Quaternion() * FRotator(0.0, 0.0, bOnSide ? 90.0 : 0.0).Quaternion();
		const FBox Lying = Box.TransformBy(FTransform(Turn, FVector::ZeroVector, FVector(Scale)));
		return FTransform(Turn, Where - FVector(0.0, 0.0, Lying.Min.Z - 0.5), FVector(Scale));
	}
}
