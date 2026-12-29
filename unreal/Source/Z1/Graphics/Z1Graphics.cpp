#include "Graphics/Z1Graphics.h"
#include "Core/Z1ModuleActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"

namespace
{
	TAutoConsoleVariable<FString> CVarZ1Quality(TEXT("z1.Quality"), TEXT(""),
		TEXT("Picture quality: low, medium, high or epic. Empty follows the menu."));

	template <typename T>
	T* LoadIfThere(const FString& Package, const FString& Name)
	{
		// asking first keeps the log free of warnings for empty slots
		if (!FPackageName::DoesPackageExist(Package)) return nullptr;
		return LoadObject<T>(nullptr, *(Package + TEXT(".") + Name));
	}

	const TCHAR* const SlotRoots[] = {TEXT("/Game/Z1/Art/"), TEXT("/Game/Z1/Open/")};
}

namespace Z1Graphics
{
	UMaterialInterface* SlotMaterial(const TCHAR* Category, const FString& Name)
	{
		if (Name.IsEmpty()) return nullptr;
		for (const TCHAR* Root : SlotRoots)
		{
			const FString Package = FString(Root) + Category + TEXT("/") + Name;
			if (UMaterialInterface* Found = LoadIfThere<UMaterialInterface>(Package, Name)) return Found;
		}
		return nullptr;
	}

	void SlotMeshes(const TCHAR* Category, const TCHAR* Name, TArray<TObjectPtr<UStaticMesh>>& Out)
	{
		Out.Reset();
		for (const TCHAR* Root : SlotRoots)
		{
			for (int32 Variant = 0; Variant <= 10; ++Variant)
			{
				const FString Asset = Variant == 0 ? FString(Name) : FString::Printf(TEXT("%s_%02d"), Name, Variant);
				const FString Package = FString(Root) + Category + TEXT("/") + Asset;
				if (UStaticMesh* Mesh = LoadIfThere<UStaticMesh>(Package, Asset)) Out.Add(Mesh);
			}
			if (Out.Num() > 0) return;
		}
	}

	UMaterialInterface* Generated(const TCHAR* Name)
	{
		// the folder number is VERSION in init_unreal.py. A material changed since it first shipped is made again
		// with "_r2" on its name, because the script never remakes one that is there.
		const FString Folder(TEXT("/Z1Graphics/Materials/V4/"));
		const FString Newer = FString(Name) + TEXT("_r2");
		if (UMaterialInterface* Found = LoadIfThere<UMaterialInterface>(Folder + Newer, Newer)) return Found;
		return LoadIfThere<UMaterialInterface>(Folder + Name, Name);
	}

	int32 Quality()
	{
		FString Level = CVarZ1Quality.GetValueOnGameThread();
		if (Level.IsEmpty()) GConfig->GetString(TEXT("Z1.Settings"), TEXT("quality"), Level, GGameUserSettingsIni);
		if (Level == TEXT("low")) return 0;
		if (Level == TEXT("medium")) return 1;
		if (Level == TEXT("epic")) return 3;
		return 2;
	}

	AActor* WorldActor(const AActor* Context)
	{
		UWorld* Map = Context ? Context->GetWorld() : nullptr;
		if (!Map) return nullptr;
		for (TActorIterator<AZ1ModuleActor> It(Map); It; ++It)
		{
			if (It->GetClass()->GetName() == TEXT("Z1WorldActor")) return *It;
		}
		return nullptr;
	}
}
