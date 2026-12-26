// The four strokes that confirm a hit, red for a head or a kill. The crosshair itself is the HUD's.
#pragma once
#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class SZ1HitMarker : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SZ1HitMarker) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** set by the pawn every frame */
	bool bShowMark = false;
	bool bMarkStrong = false; // a head or a kill

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D(64.0, 64.0); }
};
