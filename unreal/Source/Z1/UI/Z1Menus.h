// The full-screen states: title, pause, settings, death, notice, and the chat line.
// Worded like the web build (godot/ui/menus.gd). Plain Slate, so it needs no widget assets.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SVerticalBox;
class UZ1SettingsSubsystem;

enum class EZ1Screen : uint8 { None, Title, Pause, Settings, Death, Notice, Chat };

class SZ1Menus : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SZ1Menus) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args, UZ1SettingsSubsystem* InSettings);
	void Show(EZ1Screen Screen);
	EZ1Screen Current() const { return Screen; }
	// Beds = your own beds, nearest first: the id to send and what the button calls it
	void ShowDeath(double Days, const FString& By, int32 Kills, const TArray<TPair<int32, FString>>& Beds = TArray<TPair<int32, FString>>());
	void ShowNotice(const FString& Title, const FString& Text);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

	// the game listens to these; nothing here touches the world or the network
	TFunction<void(const FString&)> OnPlay;
	TFunction<void()> OnResume;
	TFunction<void()> OnJournal;
	TFunction<void()> OnQuit;
	TFunction<void(const FString&)> OnRespawn;
	TFunction<void(const FString&)> OnChat;
	// called whenever the screen changes, so the owner can move the mouse and keyboard
	TFunction<void(EZ1Screen)> OnScreen;

private:
	void Rebuild();
	void BuildTitle(SVerticalBox& Box);
	void BuildPause(SVerticalBox& Box);
	void BuildSettings(SVerticalBox& Box);
	void BuildDeath(SVerticalBox& Box);

	TWeakObjectPtr<UZ1SettingsSubsystem> Settings;
	EZ1Screen Screen = EZ1Screen::None;
	EZ1Screen Before = EZ1Screen::None;
	int32 Page = 0;
	FString PlayerName;
	FString Rebinding;
	FString RebindNote;
	FString DeathTitle, DeathText, NoticeTitle, NoticeText;
	TArray<TPair<int32, FString>> DeathBeds;
	TSharedPtr<SWidget> FocusTarget;
};
