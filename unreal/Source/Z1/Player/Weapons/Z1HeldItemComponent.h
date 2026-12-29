// Placeholder models for what a person holds, built from the shared engine shapes (Core/Z1Art).
// The grip is at the component's origin, the barrel or blade points along +X. Swap Rebuild() for real meshes later.
#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Z1HeldItemComponent.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class UZ1HeldItemComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	/** an item id from shared/items.js, or empty for bare hands */
	void SetItem(const FString& Id);
	/** where shots leave the item, in world space */
	FVector MuzzleLocation() const;
	/** metres the item reaches up from the grip, for lining up the sights */
	double TopMetres() const { return Top; }
	/** metres the item reaches forward from the grip */
	double TipMetres() const { return Tip; }
	/** drop the shoulder stock: in first person it would sit against the lens */
	bool bHideStock = false;
	bool bCastShadows = true;
	/** the first-person copy also shows the player's own arms; true when they have been imported for this item */
	bool HasArms() const { return bArms; }
	/** turns the arms apart from the item, about the grip, so that they still come from the shoulder while
	    a gesture swings the tool (the arms are the first part added) */
	void TurnArms(const FQuat& Turn) { if (bArms && Parts.Num() > 0 && Parts[0]) Parts[0]->SetRelativeRotation(Turn); }

private:
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	FString Current = TEXT("~");
	double Top = 0.05;
	double Tip = 0.3;
	bool bArms = false;
	void AddArms(const FString& Id);

	/** a box: length (forward), width, height and centre, all in metres */
	void Box(double Length, double Width, double Height, double Forward, double Up, const FLinearColor& Color);
	/** a round bar lying along the barrel from Back to Front (metres forward of the grip) */
	void Rod(double Radius, double Back, double Front, double Up, const FLinearColor& Color);
	void Add(UStaticMesh* Mesh, const FVector& LocationCm, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color);
};
