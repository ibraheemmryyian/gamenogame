// A jointed stand-in body made of engine shapes, posed by Rules/Z1Rig. The component sits at the feet, facing +X.
// Character meshes and their animations would replace it (slot names in docs/unreal/ASSETS.md).
#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Rules/Z1Rig.h"
#include "Z1BodyComponent.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class UZ1BodyComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	/** call once, after this component is registered */
	void Build(const FLinearColor& Coat);
	void Pose(const z1::player::Rig& Rig);

	/** the rig's body space (metres, x right, y up, z forward) to this component's (cm) */
	static FVector Local(const z1::player::Vec3& V) { return FVector(V.z, V.x, V.y) * 100.0; }
	/** an item's rotation as the gestures give it: x tips up, y turns left, z rolls left */
	static FQuat ItemRotation(const z1::player::Vec3& R)
	{
		return FQuat(FVector::UpVector, -R.y) * FQuat(FVector::RightVector, -R.x) * FQuat(FVector::ForwardVector, R.z);
	}

private:
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	UStaticMeshComponent* Add(UStaticMesh* Mesh, const FLinearColor& Color);
	void Limb(int32 Part, const z1::player::Vec3& From, const z1::player::Vec3& To, double Thick);
	void Blob(int32 Part, const z1::player::Vec3& At, const FVector& Scale);
};
