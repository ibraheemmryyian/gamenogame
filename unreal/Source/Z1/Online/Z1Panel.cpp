#include "Online/Z1Panel.h"
// the menus underneath: only to know whether they are up, and to hand the keyboard back
#include "UI/Z1HUD.h"
#include "UI/Z1Menus.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace Z1Panel
{
	FLinearColor Chalk() { return FLinearColor::FromSRGBColor(FColor(0xe4, 0xe4, 0xd6)); }
	FLinearColor Dim() { return FLinearColor::FromSRGBColor(FColor(0xb3, 0xb5, 0xa4)); }
	FLinearColor Tape() { return FLinearColor::FromSRGBColor(FColor(0xc0, 0xaa, 0x70)); }
	FLinearColor Red() { return FLinearColor::FromSRGBColor(FColor(0xef, 0x7a, 0x63)); }
	FLinearColor Night(float Alpha) { FLinearColor C = FLinearColor::FromSRGBColor(FColor(0x14, 0x17, 0x11)); C.A = Alpha; return C; }
	FString Str(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
	std::string Utf8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }

	TSharedRef<STextBlock> Label(const FString& S, int32 Size, const FLinearColor& Color, bool bBold)
	{
		return SNew(STextBlock).Text(FText::FromString(S)).Font(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size))
			.ColorAndOpacity(FSlateColor(Color)).AutoWrapText(true);
	}

	TSharedRef<SButton> Button(const FString& S, TFunction<void()> Click, int32 Size, const FSlateColor& Back, bool bEnabled)
	{
		static const FButtonStyle Flat = FButtonStyle()
			.SetNormal(*FCoreStyle::Get().GetBrush("WhiteBrush"))
			.SetHovered(*FCoreStyle::Get().GetBrush("WhiteBrush"))
			.SetPressed(*FCoreStyle::Get().GetBrush("WhiteBrush"));
		return SNew(SButton).ButtonStyle(&Flat).ButtonColorAndOpacity(Back).ContentPadding(FMargin(10, 4)).IsEnabled(bEnabled)
			.OnClicked_Lambda([Click]() { if (Click) Click(); return FReply::Handled(); })
			[ SNew(STextBlock).Text(FText::FromString(S)).Font(FCoreStyle::GetDefaultFontStyle("Bold", Size)).ColorAndOpacity(FSlateColor(Night(1.f))) ];
	}

	void Row(SVerticalBox& Box, const TSharedRef<SWidget>& Widget, float Gap)
	{
		Box.AddSlot().AutoHeight().Padding(0, Gap)[ Widget ];
	}

	AZ1HUD* Hud(const UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AZ1HUD>(PC->GetHUD()) : nullptr;
	}

	bool MenusOpen(const UWorld* World)
	{
		const AZ1HUD* H = Hud(World);
		return H && H->Menus.IsValid() && H->Menus->Current() != EZ1Screen::None;
	}

	void Open(UWorld* World, const TSharedRef<SWidget>& Widget, int32 ZOrder)
	{
		if (!GEngine || !GEngine->GameViewport || !World) return;
		GEngine->GameViewport->AddViewportWidgetContent(Widget, ZOrder);
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			PC->SetShowMouseCursor(true);
			FInputModeUIOnly Mode;
			Mode.SetWidgetToFocus(Widget);
			PC->SetInputMode(Mode);
		}
	}

	void Close(UWorld* World, const TSharedPtr<SWidget>& Widget)
	{
		if (!GEngine || !GEngine->GameViewport || !Widget.IsValid()) return;
		GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!PC) return;
		AZ1HUD* H = Hud(World);
		if (H && H->Menus.IsValid() && H->Menus->Current() != EZ1Screen::None) H->Menus->Show(H->Menus->Current());
		else
		{
			PC->SetShowMouseCursor(false);
			PC->SetInputMode(FInputModeGameOnly());
		}
	}
}

void SZ1Panel::Construct(const FArguments& Args)
{
	ChildSlot
	.HAlign(HAlign_Fill).VAlign(VAlign_Fill)
	[
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Z1Panel::Night(0.96f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			// grows with the screen, so the small print can still be read at 1440p
			SNew(SDPIScaler).DPIScale_Lambda([this]()
			{
				const float High = static_cast<float>(GetCachedGeometry().GetLocalSize().Y);
				return High > 0.f ? FMath::Clamp(High / 900.f, 1.f, 1.6f) : 1.f;
			})
			[ SNew(SBox).WidthOverride(980).HeightOverride(660)[ Args._Content.Widget ] ]
		]
	];
}

FReply SZ1Panel::OnKeyDown(const FGeometry&, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
	const bool bTyping = Focused.IsValid() && Focused->GetType().ToString().Contains(TEXT("Editable"));
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || (!bTyping && CloseKeys.Contains(Key)))
	{
		// closing may take this widget down, so nothing of it is touched afterwards
		if (OnClose) OnClose();
		return FReply::Handled();
	}
	if (!bTyping && OnKey && OnKey(Key)) return FReply::Handled();
	return FReply::Unhandled();
}
