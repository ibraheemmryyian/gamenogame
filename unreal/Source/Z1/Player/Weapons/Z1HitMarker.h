// The four strokes that confirm a hit, red for a head or a kill, amber for the legs, and a dot where the round
// landed. The crosshair itself is the HUD's.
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
	bool bMarkLegs = false;
	bool bShowSpot = false;
	FVector2D Spot = FVector2D::ZeroVector; // where on the screen, 0..1
	TArray<FVector2D> Arc; // the flight of what you are about to throw, on the screen, 0..1

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D(64.0, 64.0); }
};
