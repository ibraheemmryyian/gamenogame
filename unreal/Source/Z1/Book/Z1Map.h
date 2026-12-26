// The paper map on screen: the drawn sheet (z1::book::DrawMap), dragged and zoomed, with marks on top.
#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

// where the map is looking; kept by the owner so a redraw does not lose it
struct FZ1MapView
{
	double X = 0, Z = 0;      // game metres at the middle
	double Zoom = 1;          // 1 to 9
	bool bCentred = false;
};

struct FZ1MapMark
{
	double X = 0, Z = 0, R = 0;
	FString Text;
	FLinearColor Color = FLinearColor::Black;
};

class SZ1Map : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SZ1Map) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args, const FSlateBrush* InSheet, FZ1MapView* InView);
	/** read every frame, so the arrow moves */
	TFunction<void(TArray<FZ1MapMark>&)> Marks;
	TFunction<bool(double&, double&, double&)> Me;     // x, z, yaw
	TFunction<void(double, double)> OnPick;            // a click that did not drag

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Side, Side); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;

	static constexpr float Side = 620.f;

private:
	double Scale() const;                              // widget units per metre
	void Clamp();
	const FSlateBrush* Sheet = nullptr;
	FZ1MapView* View = nullptr;
	FVector2D Last = FVector2D::ZeroVector;
	bool bDown = false;
	double Moved = 0;
};
