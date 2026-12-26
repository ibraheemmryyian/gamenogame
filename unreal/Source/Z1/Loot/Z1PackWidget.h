// The field book's pages that belong to the building task: pack and crafting, blueprints, the road.
// Plain Slate, so it needs no widget assets. It only draws what AZ1LootActor holds and calls back into it.
#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class AZ1LootActor;
class SVerticalBox;

class SZ1Pack : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SZ1Pack) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args, AZ1LootActor* InOwner);
	void Rebuild();

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	TSharedRef<SWidget> Button(const FString& Text, TFunction<void()> Click, bool bEnabled = true, bool bMarked = false);
	TSharedRef<SWidget> Line(const FString& Text, int32 Size = 11, bool bDim = false);
	void BuildPack(SVerticalBox& Left, SVerticalBox& Right);
	void BuildPlans(SVerticalBox& Left);
	void BuildRoad(SVerticalBox& Left);

	TWeakObjectPtr<AZ1LootActor> Owner;
};
