#include "Book/Z1PackCell.h"
#include "Online/Z1Panel.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<FZ1CellDrag> FZ1CellDrag::Make(bool bFromBox, int32 From, const FString& What)
{
	TSharedRef<FZ1CellDrag> Drag = MakeShared<FZ1CellDrag>();
	Drag->bBox = bFromBox;
	Drag->Index = From;
	Drag->Name = What;
	Drag->Construct();
	return Drag;
}

TSharedPtr<SWidget> FZ1CellDrag::GetDefaultDecorator() const
{
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Z1Panel::Tape()).Padding(FMargin(8, 4))
		[ Z1Panel::Label(Name, 11, Z1Panel::Night(1.f), true) ];
}

void SZ1Cell::Construct(const FArguments& Args)
{
	Look = Args._Look;
	Size = Args._Size;
}

int32 SZ1Cell::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const FVector2f Full(Geometry.GetLocalSize());
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	auto Box = [&](int32 At, float X, float Y, float W, float H, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeBox(Out, At, Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))), White, ESlateDrawEffect::None, Color);
	};
	const bool bPicked = IsPicked && IsPicked();
	const FLinearColor Edge = bPicked ? Z1Panel::Tape() : bOver ? Z1Panel::Chalk() : Z1Panel::Dim() * (Look.bEmpty ? 0.18f : 0.4f);
	Box(Layer, 0, 0, Full.X, Full.Y, Edge);
	const float B = bPicked || bOver ? 2.f : 1.f;
	Box(Layer + 1, B, B, Full.X - 2 * B, Full.Y - 2 * B, Look.bHeld ? FLinearColor(0.09f, 0.085f, 0.06f, 1.f) : FLinearColor(0.022f, 0.026f, 0.018f, 1.f));

	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	auto Text = [&](const FString& S, float X, float Y, int32 Points, const FLinearColor& Color, float Align)
	{
		if (S.IsEmpty()) return;
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", Points);
		const float W = static_cast<float>(Measure->Measure(S, Font).X);
		FSlateDrawElement::MakeText(Out, Layer + 3, Geometry.ToPaintGeometry(FVector2f(W, Points * 1.6f), FSlateLayoutTransform(FVector2f(X - W * Align, Y))), S, Font, ESlateDrawEffect::None, Color);
	};
	if (Look.Key > 0) Text(FString::FromInt(Look.Key), 5, 2, 8, Z1Panel::Tape(), 0.f);
	if (Look.bEmpty) return Layer + 3;

	const FLinearColor Ink = Look.bDim ? Z1Panel::Dim() * 0.6f : Z1Panel::Chalk();
	const bool bNamed = !Look.Name.IsEmpty();
	const float Side = FMath::Min(Full.X - 24.f, Full.Y - (bNamed ? 34.f : 10.f));
	const FVector2f At((Full.X - Side) * 0.5f, bNamed ? 8.f : (Full.Y - Side) * 0.5f);
	for (const z1::hud::Stroke& S : Look.Icon)
	{
		TArray<FVector2f> Points;
		Points.Add(At + FVector2f(S.X0, S.Y0) * Side);
		Points.Add(At + FVector2f(S.X1, S.Y1) * Side);
		FSlateDrawElement::MakeLines(Out, Layer + 2, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Ink, true, FMath::Max(1.5f, S.Width * Side));
	}
	// a name too long for the square loses its end rather than spilling out
	FString Name = Look.Name;
	const FSlateFontInfo Small = FCoreStyle::GetDefaultFontStyle("Bold", 8);
	while (Name.Len() > 3 && Measure->Measure(Name, Small).X > Full.X - 8) Name.LeftChopInline(1);
	Text(Name, Full.X * 0.5f, Full.Y - 21.f, 8, Ink, 0.5f);
	Text(Look.Corner, Full.X - 5.f, 2.f, 9, Z1Panel::Chalk(), 1.f);
	if (Look.Condition >= 0.f)
	{
		Box(Layer + 2, 6, Full.Y - 6.f, Full.X - 12, 3, Z1Panel::Dim() * 0.25f);
		Box(Layer + 3, 6, Full.Y - 6.f, (Full.X - 12) * FMath::Clamp(Look.Condition, 0.f, 1.f), 3, Look.Condition < 0.25f ? Z1Panel::Red() : Z1Panel::Tape());
	}
	return Layer + 3;
}

FReply SZ1Cell::OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::RightMouseButton)
	{
		if (!Look.bEmpty && OnMain) OnMain();
		return FReply::Handled();
	}
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	if (Event.IsShiftDown())
	{
		if (!Look.bEmpty && OnAcross) OnAcross();
		return FReply::Handled();
	}
	if (Look.bEmpty || !OnDropped) return FReply::Handled();
	return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
}

FReply SZ1Cell::OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton || Event.IsShiftDown()) return FReply::Unhandled();
	if (OnPick) OnPick();
	return FReply::Handled();
}

FReply SZ1Cell::OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton || Look.bEmpty || !OnMain) return FReply::Unhandled();
	OnMain();
	return FReply::Handled();
}

void SZ1Cell::OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
	bOver = true;
	if (OnHover) OnHover(true);
}

void SZ1Cell::OnMouseLeave(const FPointerEvent& Event)
{
	bOver = false;
	if (OnHover) OnHover(false);
}

FReply SZ1Cell::OnDragDetected(const FGeometry&, const FPointerEvent&)
{
	return FReply::Handled().BeginDragDrop(FZ1CellDrag::Make(bBox, Index, Look.Name));
}

FReply SZ1Cell::OnDrop(const FGeometry&, const FDragDropEvent& Event)
{
	bOver = false;
	const TSharedPtr<FZ1CellDrag> Drag = Event.GetOperationAs<FZ1CellDrag>();
	if (!Drag.IsValid() || !OnDropped) return FReply::Unhandled();
	OnDropped(*Drag);
	return FReply::Handled();
}

void SZ1Cell::OnDragEnter(const FGeometry&, const FDragDropEvent&) { bOver = true; }
void SZ1Cell::OnDragLeave(const FDragDropEvent&) { bOver = false; }
