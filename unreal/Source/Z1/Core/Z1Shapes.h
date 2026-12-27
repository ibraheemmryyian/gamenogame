// The models of Core/Rules/Z1Models as static meshes, built the first time each is asked for. Folders use these
// in place of the engine's basic shapes.
#pragma once
#include "CoreMinimal.h"
#include "Z1Models.h"

class UStaticMesh;

namespace Z1Shapes
{
	/** three levels of detail; material slot 0 bark, 1 leaves (dead trees have only bark) */
	Z1_API UStaticMesh* Tree(z1::models::TreeKind Kind, int32 Variant);
	Z1_API UStaticMesh* Bush(int32 Variant);
	Z1_API UStaticMesh* Fern(int32 Variant);
	Z1_API UStaticMesh* Rock(int32 Variant);
	Z1_API UStaticMesh* Person(z1::models::Figure Part);
	Z1_API UStaticMesh* Lying();
	Z1_API UStaticMesh* Arm();
	Z1_API UStaticMesh* Hair();
	Z1_API UStaticMesh* SoftBox();
	Z1_API UStaticMesh* CarBody();
	Z1_API UStaticMesh* CarCab();
}
