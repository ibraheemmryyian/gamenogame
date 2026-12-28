// Small things the two graphics actors share: asset slots, the quality level and finding the map's actor.
#pragma once
#include "CoreMinimal.h"
#include "UObject/ObjectPtr.h"

class AActor;
class UMaterialInterface;
class UStaticMesh;
class UTexture2D;

namespace Z1Graphics
{
	/** a material slot: Content/Z1/Art/<Category>/<Name>, else Content/Z1/Open/<Category>/<Name>, else null */
	UMaterialInterface* SlotMaterial(const TCHAR* Category, const FString& Name);
	/** mesh slots: <Name> and <Name>_01 .. _10, from Z1/Art, else from Z1/Open */
	void SlotMeshes(const TCHAR* Category, const TCHAR* Name, TArray<TObjectPtr<UStaticMesh>>& Out);
	/** a material made by Plugins/Z1Graphics/Content/Python/init_unreal.py, or null when it hasn't run */
	UMaterialInterface* Generated(const TCHAR* Name);
	/** a photo texture brought in by Tools/import_art.py: Asset is ambientCG's name, Map is Color, NormalDX, Roughness or AmbientOcclusion */
	UTexture2D* PhotoTexture(const TCHAR* Asset, const TCHAR* Map);
	/** 0 low, 1 medium, 2 high, 3 epic: the console variable z1.Quality, else the menu's "Picture" setting */
	int32 Quality();
	/** World/Z1WorldActor, found by name so that this folder includes nothing of the world's */
	AActor* WorldActor(const AActor* Context);
}
