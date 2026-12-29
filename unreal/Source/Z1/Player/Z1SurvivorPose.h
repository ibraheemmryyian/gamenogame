// A gesture on a real character: while one is playing, a poseable copy of the body takes the walking or standing
// clip and lays the gesture over it (Rules/Z1SkeletonPose.h). The rest of the time the clip plays as it did.
// Console: z1.PoseSkeleton 0 switches this off.
#pragma once
#include "CoreMinimal.h"
#include "UObject/ObjectPtr.h"
#include "UObject/WeakObjectPtr.h"
#include "Rules/Z1SkeletonPose.h"
#include "Z1SurvivorPose.generated.h"

class AActor;
class UPoseableMeshComponent;
class USkeletalMeshComponent;

USTRUCT()
struct FZ1PosedBody
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UPoseableMeshComponent> Shown;
	TWeakObjectPtr<UObject> BuiltFor;  // the mesh the bone map belongs to
	FName HandBone, ForeBone;
	z1::player::SkeletonMap Map;
	z1::player::SkeletonAxes Axes;
	bool bUsable = false;     // the rest pose makes sense: otherwise only the clips play
	bool bComplained = false;
};

namespace Z1SurvivorPose
{
	/** call each frame after the clip has been chosen. `Visible` is whether the body is drawn at all;
	    with both arm weights at 0 and `bGesture` false the clip itself is shown */
	void Update(AActor* Owner, FZ1PosedBody& Posed, USkeletalMeshComponent* Clip, const z1::player::Rig& Base,
		const z1::player::Rig& Act, const z1::player::ArmWeights& Arms, bool bGesture, bool Visible);
	/** where the middle of the right hand is, in the world; false if this body has no such bones */
	bool HandR(const FZ1PosedBody& Posed, const USkeletalMeshComponent* Clip, FVector& Out);
}
