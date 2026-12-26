// Placeholder art made from the engine's basic shapes (all 100 cm, centred), so the project needs no asset files.
#pragma once
#include "CoreMinimal.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;

namespace Z1Art
{
	Z1_API UStaticMesh* Cube();
	Z1_API UStaticMesh* Cylinder();
	Z1_API UStaticMesh* Cone();
	Z1_API UStaticMesh* Sphere();
	Z1_API UStaticMesh* Plane();
	/** a flat lit material of one colour */
	Z1_API UMaterialInstanceDynamic* Color(UObject* Outer, const FLinearColor& Value);
	/** many copies of one shape, attached to Owner's root and registered; no collision (the rules collide, not Unreal) */
	Z1_API UInstancedStaticMeshComponent* Instances(AActor* Owner, UStaticMesh* Mesh, const FLinearColor& Value, bool bHierarchical = false, bool bShadows = true);
	/** one shape, attached to Owner's root and registered; no collision */
	Z1_API UStaticMeshComponent* Part(AActor* Owner, UStaticMesh* Mesh, const FLinearColor& Value);
	/** a box given in game space (centre and size in metres, x / y up / z), turned by a UE yaw in degrees */
	Z1_API FTransform Box(const FVector& GameCentre, const FVector& GameSize, double UEYaw = 0.0);
}
