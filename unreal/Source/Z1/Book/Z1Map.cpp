#include "Book/Z1Map.h"
#include "Core/Rules/Z1Constants.h"
#include "Online/Z1Panel.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	constexpr double MapMetres = z1::MAP_N, Half = MapMetres / 2;
}

void SZ1Map::Construct(const FArguments&, const FSlateBrush* InSheet, FZ1MapView* InView)
{
	Sheet = InSheet;
	View = InView;
	SetClipping(EWidgetClipping::ClipToBounds);
}

double SZ1Map::Scale() const { return Side / MapMetres * View->Zoom; }

void SZ1Map::Clamp()
{
	const double Reach = Side / 2 / Scale();
	View->X = Reach >= Half ? 0.0 : FMath::Clamp(View->X, -Half + Reach, Half - Reach);
	View->Z = Reach >= Half ? 0.0 : FMath::Clamp(View->Z, -Half + Reach, Half - Reach);
}

int32 SZ1Map::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out,
	int32 Layer, const FWidgetStyle&, bool) const
{
	const double S = Scale();
	auto At = [this, S](double X, double Z) { return FVector2f(static_cast<float>((X - View->X) * S + Side / 2), static_cast<float>((Z - View->Z) * S + Side / 2)); };
	const float Sheets = static_cast<float>(MapMetres * S);
	if (Sheet)
	{
		FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2f(Sheets, Sheets), FSlateLayoutTransform(At(-Half, -Half))), Sheet);
	}
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 9);
	auto Line = [&](std::initializer_list<FVector2f> Points, const FLinearColor& Color)
	{
		TArray<FVector2f> List(Points);
		FSlateDrawElement::MakeLines(Out, Layer + 1, Geometry.ToPaintGeometry(), List, ESlateDrawEffect::None, Color, true, 2.f);
	};
	auto Text = [&](const FString& Value, const FVector2f& Where, const FLinearColor& Color)
	{
		// a pale backing so the ink reads over woods and streets
		const FVector2f Back(Where.X - 2, Where.Y);
		FSlateDrawElement::MakeBox(Out, Layer + 2, Geometry.ToPaintGeometry(FVector2f(Value.Len() * 6.6f + 4, 14.f), FSlateLayoutTransform(Back)),
			FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, FLinearColor(0.55f, 0.58f, 0.46f, 0.8f));
		FSlateDrawElement::MakeText(Out, Layer + 3, Geometry.ToPaintGeometry(FVector2f(300, 16), FSlateLayoutTransform(Where)), Value, Font, ESlateDrawEffect::None, Color);
	};

	TArray<FZ1MapMark> List;
	if (Marks) Marks(List);
	for (const FZ1MapMark& M : List)
	{
		const FVector2f P = At(M.X, M.Z);
		if (M.R > 4)
		{
			TArray<FVector2f> Ring;
			for (int32 I = 0; I <= 32; ++I)
			{
				const float A = I * UE_TWO_PI / 32;
				Ring.Add(P + FVector2f(FMath::Cos(A), FMath::Sin(A)) * static_cast<float>(M.R * S));
			}
			FSlateDrawElement::MakeLines(Out, Layer + 1, Geometry.ToPaintGeometry(), Ring, ESlateDrawEffect::None, M.Color, true, 1.5f);
		}
		Line({P + FVector2f(-6, 0), P + FVector2f(6, 0)}, M.Color);
		Line({P + FVector2f(0, -6), P + FVector2f(0, 6)}, M.Color);
		if (!M.Text.IsEmpty()) Text(M.Text, P + FVector2f(8, -16), M.Color);
	}

	double X = 0, Z = 0, Yaw = 0;
	if (Me && Me(X, Z, Yaw))
	{
		// an arrow the way we face: forward = (sin yaw, cos yaw)
		const FVector2f P = At(X, Z), F(static_cast<float>(FMath::Sin(Yaw)), static_cast<float>(FMath::Cos(Yaw))), R(-F.Y, F.X);
		const FLinearColor Red = FLinearColor::FromSRGBColor(FColor(0x9c, 0x2a, 0x20));
		Line({P + F * 11, P - F * 8 + R * 7, P - F * 4, P - F * 8 - R * 7, P + F * 11}, Red);
	}
	Text(TEXT("N"), FVector2f(Side - 22, 8), FLinearColor::Black);
	return Layer + 4;
}

FReply SZ1Map::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bDown = true;
	Moved = 0;
	Last = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SZ1Map::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bDown) return FReply::Unhandled();
	const FVector2D Now = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), Delta = Now - Last;
	Last = Now;
	Moved += FMath::Abs(Delta.X) + FMath::Abs(Delta.Y);
	if (Moved > 4)
	{
		View->X -= Delta.X / Scale();
		View->Z -= Delta.Y / Scale();
		Clamp();
	}
	return FReply::Handled();
}

FReply SZ1Map::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bDown) return FReply::Unhandled();
	bDown = false;
	const FVector2D P = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	const double X = (P.X - Side / 2) / Scale() + View->X, Z = (P.Y - Side / 2) / Scale() + View->Z;
	const bool bClick = Moved <= 4;
	const FReply Reply = FReply::Handled().ReleaseMouseCapture();
	if (bClick && OnPick) OnPick(X, Z);
	return Reply;
}

FReply SZ1Map::OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FVector2D P = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	const double Before = Scale(), X = (P.X - Side / 2) / Before + View->X, Z = (P.Y - Side / 2) / Before + View->Z;
	View->Zoom = FMath::Clamp(View->Zoom * (Event.GetWheelDelta() > 0 ? 1.25 : 0.8), 1.0, 9.0);
	// what was under the cursor stays there
	View->X = X - (P.X - Side / 2) / Scale();
	View->Z = Z - (P.Y - Side / 2) / Scale();
	Clamp();
	return FReply::Handled();
}
