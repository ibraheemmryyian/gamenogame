// Turns the city's plain C++ shapes into static meshes, and finds better ones in the art folders.
#pragma once
#include "CoreMinimal.h"
#include "Rules/Z1CityKit.h"

class UMaterialInterface;
class UStaticMesh;

namespace Z1CityMeshes
{
	/** one mesh from its levels of detail. Near and Far are the distances (cm) at which levels 1 and 2 take over */
	UStaticMesh* Make(const TArray<z1::city::Mesh>& Levels, double Near, double Far);
	/** Content/Z1/Art/<Category>/<Name>, <Name>_01.., else Content/Z1/Open/...; empty when nobody has filled the slot */
	void Slot(const char* Category, const char* Name, TArray<UStaticMesh*>& Out);
	UMaterialInterface* SlotMaterial(const FString& Name);
	/** a material made by the Z1Graphics plugin's Python, from its newest folder, or null */
	UMaterialInterface* Generated(const TCHAR* Name);
}
