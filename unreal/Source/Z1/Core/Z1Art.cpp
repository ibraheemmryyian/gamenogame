#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	UStaticMesh* LoadShape(const TCHAR* Path) { return LoadObject<UStaticMesh>(nullptr, Path); }

	void Setup(AActor* Owner, UStaticMeshComponent* Comp, UStaticMesh* Mesh, const FLinearColor& Value)
	{
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetStaticMesh(Mesh);
		Comp->SetMaterial(0, Z1Art::Color(Comp, Value));
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetupAttachment(Owner->GetRootComponent());
		Comp->RegisterComponent();
	}
}

namespace Z1Art
{
	UStaticMesh* Cube() { return LoadShape(TEXT("/Engine/BasicShapes/Cube.Cube")); }
	UStaticMesh* Cylinder() { return LoadShape(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")); }
	UStaticMesh* Cone() { return LoadShape(TEXT("/Engine/BasicShapes/Cone.Cone")); }
	UStaticMesh* Sphere() { return LoadShape(TEXT("/Engine/BasicShapes/Sphere.Sphere")); }
	UStaticMesh* Plane() { return LoadShape(TEXT("/Engine/BasicShapes/Plane.Plane")); }

	UMaterialInstanceDynamic* Color(UObject* Outer, const FLinearColor& Value)
	{
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(Base, Outer);
		if (Mat) Mat->SetVectorParameterValue(TEXT("Color"), Value);
		return Mat;
	}

	UInstancedStaticMeshComponent* Instances(AActor* Owner, UStaticMesh* Mesh, const FLinearColor& Value, bool bHierarchical, bool bShadows)
	{
		UInstancedStaticMeshComponent* Comp = bHierarchical
			? NewObject<UHierarchicalInstancedStaticMeshComponent>(Owner)
			: NewObject<UInstancedStaticMeshComponent>(Owner);
		Comp->SetCastShadow(bShadows);
		Setup(Owner, Comp, Mesh, Value);
		return Comp;
	}

	UStaticMeshComponent* Part(AActor* Owner, UStaticMesh* Mesh, const FLinearColor& Value)
	{
		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(Owner);
		Setup(Owner, Comp, Mesh, Value);
		return Comp;
	}

	FTransform Box(const FVector& GameCentre, const FVector& GameSize, double UEYaw)
	{
		return FTransform(FRotator(0.0, UEYaw, 0.0), Z1Coords::ToUE(GameCentre), FVector(GameSize.X, GameSize.Z, GameSize.Y));
	}
}
