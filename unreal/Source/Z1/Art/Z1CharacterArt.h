// The survivors and zombies that Tools/import_art.py puts under Content/Z1. Every slot is optional: with none
// imported, the callers keep their placeholder shapes.
#pragma once
#include "CoreMinimal.h"
#include "UObject/ObjectPtr.h"
#include "Z1CharacterArt.generated.h"

class AActor;
class UAnimSequence;
class USkeletalMesh;
class USkeletalMeshComponent;

USTRUCT()
struct FZ1CharacterArt
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<USkeletalMesh> Mesh;
	UPROPERTY() TMap<FName, TObjectPtr<UAnimSequence>> Clips;
};

USTRUCT()
struct FZ1CharacterBody
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Component;
	int32 Art = INDEX_NONE;
	FName Clip;
};

namespace Z1Characters
{
	/** every <Prefix>01.. slot under Content/Z1/Art/<Category> (else Z1/Open), with its clips */
	void Load(const TCHAR* Category, const TCHAR* Prefix, int32 Count, TArray<FZ1CharacterArt>& Out);
	/** a registered, collisionless body showing Art[Index] */
	void Wear(AActor* Owner, FZ1CharacterBody& Body, const TArray<FZ1CharacterArt>& Art, int32 Index);
	/** show the pose at Fraction (0..1) of a clip; returns the clip's length in seconds, or 0 if it is missing */
	float Pose(FZ1CharacterBody& Body, const TArray<FZ1CharacterArt>& Art, const char* Clip, float Fraction);
	float Length(const TArray<FZ1CharacterArt>& Art, int32 Index, const char* Clip);
	/** turns a mesh that faces its own +Y to face the game's forward (console variable z1.ArtYaw) */
	float MeshYaw();
}
