// A full-screen panel in the menus' look (UI/Z1Menus.cpp: same colours and flat buttons), and how one is put up
// and taken down. Shared by the server screen and Book's screens.
#pragma once

#include "CoreMinimal.h"
#include <string>
#include "InputCoreTypes.h"
#include "Styling/SlateColor.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class AZ1HUD;
class SButton;
class STextBlock;
class SVerticalBox;
class UWorld;

namespace Z1Panel
{
	FLinearColor Chalk();
	FLinearColor Dim();
	FLinearColor Tape();
	FLinearColor Red();
	FLinearColor Night(float Alpha);
	FString Str(const std::string& S);
	std::string Utf8(const FString& S);
	TSharedRef<STextBlock> Label(const FString& S, int32 Size, const FLinearColor& Color, bool bBold = false);
	TSharedRef<SButton> Button(const FString& S, TFunction<void()> Click, int32 Size = 13, const FSlateColor& Back = FSlateColor(Chalk()), bool bEnabled = true);
	void Row(SVerticalBox& Box, const TSharedRef<SWidget>& Widget, float Gap = 3.f);

	AZ1HUD* Hud(const UWorld* World);
	/** the HUD's title, pause, death, settings, notice or chat is up */
	bool MenusOpen(const UWorld* World);
	/** show over everything, with the mouse and keyboard */
	void Open(UWorld* World, const TSharedRef<SWidget>& Widget, int32 ZOrder);
	/** take down, and give the mouse and keyboard back to the game or to the menu underneath */
	void Close(UWorld* World, const TSharedPtr<SWidget>& Widget);
}

// Escape closes; so do CloseKeys, unless a text box is being typed in.
class SZ1Panel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SZ1Panel) {}
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	TFunction<void()> OnClose;
	/** other keys the screen wants; true when used */
	TFunction<bool(const FKey&)> OnKey;
	TArray<FKey> CloseKeys;

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
};
