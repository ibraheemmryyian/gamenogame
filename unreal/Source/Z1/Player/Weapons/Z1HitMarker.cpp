#include "Z1HitMarker.h"
#include "Rendering/DrawElements.h"

void SZ1HitMarker::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SZ1HitMarker::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!bShowMark) return LayerId;
	// the widget covers the screen, so the middle is the crosshair
	const FVector2D Size = AllottedGeometry.GetLocalSize(), Mid = Size * 0.5;
	const FLinearColor Color = bMarkStrong ? FLinearColor(1.f, 0.25f, 0.2f) : bMarkLegs ? FLinearColor(1.f, 0.65f, 0.15f) : FLinearColor::White;
	for (const double SX : { -1.0, 1.0 })
	{
		for (const double SY : { -1.0, 1.0 })
		{
			TArray<FVector2D> Points;
			Points.Add(Mid + FVector2D(SX * 6.0, SY * 6.0));
			Points.Add(Mid + FVector2D(SX * 13.0, SY * 13.0));
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, 2.f);
		}
	}
	if (bShowSpot)
	{
		const FVector2D At(Spot.X * Size.X, Spot.Y * Size.Y);
		TArray<FVector2D> Dot;
		Dot.Add(At + FVector2D(-2.0, 0.0));
		Dot.Add(At + FVector2D(2.0, 0.0));
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Dot, ESlateDrawEffect::None, Color, true, 4.f);
	}
	return LayerId;
}
