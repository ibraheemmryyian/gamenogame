#include "Z1HitMarker.h"
#include "Rendering/DrawElements.h"

void SZ1HitMarker::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SZ1HitMarker::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// the widget covers the screen, so the middle is the crosshair
	const FVector2D Size = AllottedGeometry.GetLocalSize(), Mid = Size * 0.5;
	// short dashes along the throw, the last one bigger: where it first comes down
	for (int32 I = 0; I < Arc.Num(); ++I)
	{
		const FVector2D At(Arc[I].X * Size.X, Arc[I].Y * Size.Y);
		const bool bLast = I == Arc.Num() - 1;
		TArray<FVector2D> Dot;
		Dot.Add(At + FVector2D(bLast ? -5.0 : -1.5, 0.0));
		Dot.Add(At + FVector2D(bLast ? 5.0 : 1.5, 0.0));
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Dot, ESlateDrawEffect::None,
			FLinearColor(1.f, 1.f, 1.f, 0.8f), true, bLast ? 6.f : 3.f);
	}
	if (!bShowMark) return LayerId;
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
