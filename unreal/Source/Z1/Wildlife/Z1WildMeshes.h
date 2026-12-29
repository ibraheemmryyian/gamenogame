// Turns the wild shapes into static meshes, finds their material, and finds finished animals somebody put in the project.
#pragma once
#include "CoreMinimal.h"
#include "Art/Z1CharacterArt.h"
#include "Rules/Z1WildModels.h"

class UMaterialInterface;
class UStaticMesh;

namespace Z1WildMeshes
{
	/** one mesh from its levels of detail. Near and Far are the distances (cm) at which levels 1 and 2 take over */
	UStaticMesh* Make(const TArray<z1::wild::Mesh>& Levels, double Near = 0, double Far = 0);
	/** the plugin's M_Z1_Wild, or null before the editor has made it */
	UMaterialInterface* Material();
	/** rigged animals from Fab's Animal Variety Pack or Content/Z1/Art/Animals. At[beast][variant] is an index into Out, or INDEX_NONE */
	void LoadReal(TArray<FZ1CharacterArt>& Out, int32 (&At)[6][2]);
	/** degrees that turn such an animal to face the way it goes (console variable z1.WildYaw) */
	double MeshYaw();
}
