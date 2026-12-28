// The scanned models (Tools/art/build_props.py, imported by Tools/import_art.py): where the game finds them.
// Every function returns null when nothing has been imported, and the caller keeps its placeholder.
#pragma once
#include "CoreMinimal.h"

class AActor;
class UInstancedStaticMeshComponent;
class UStaticMesh;

namespace Z1Models3D
{
	/** Content/Z1/Art/<Category>/SM_<Name>, else the same under Z1/Open, else null */
	UStaticMesh* Find(const TCHAR* Category, const FString& Name);
	/** the model that stands for an item of shared/items.js */
	UStaticMesh* Item(const FString& Id);
	/** how an item lies on the ground: guns and tools on their side, small things big enough to be spotted */
	FTransform OnGround(const UStaticMesh& Mesh, const FVector& Where, double Yaw);
	/** a registered, collisionless set of copies that keeps the model's own materials */
	UInstancedStaticMeshComponent* Instances(AActor* Owner, UStaticMesh* Mesh, bool bShadows);
}
