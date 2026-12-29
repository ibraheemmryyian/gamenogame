#include "UI/Z1Menus.h"
#include "UI/Z1SettingsSubsystem.h"
#include "Rules/Z1HudData.gen.h"
#include "Rules/Z1HudLogic.h"

#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace Z1MenuStyle
{
	static FLinearColor Chalk() { return FLinearColor::FromSRGBColor(FColor(0xe4, 0xe4, 0xd6)); }
	static FLinearColor Dim() { return FLinearColor::FromSRGBColor(FColor(0xb3, 0xb5, 0xa4)); }
	static FLinearColor Tape() { return FLinearColor::FromSRGBColor(FColor(0xc0, 0xaa, 0x70)); }
	static FLinearColor Night(float Alpha) { FLinearColor C = FLinearColor::FromSRGBColor(FColor(0x14, 0x17, 0x11)); C.A = Alpha; return C; }
	static FText Text(const FString& S) { return FText::FromString(S); }

	static TSharedRef<STextBlock> Label(const FString& S, int32 Size, const FLinearColor& Color, bool bBold = false)
	{
		return SNew(STextBlock).Text(Text(S)).Font(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size))
			.ColorAndOpacity(FSlateColor(Color)).AutoWrapText(true);
	}
	static const FButtonStyle* Flat()
	{
		static const FButtonStyle Style = FButtonStyle()
			.SetNormal(*FCoreStyle::Get().GetBrush("WhiteBrush"))
			.SetHovered(*FCoreStyle::Get().GetBrush("WhiteBrush"))
			.SetPressed(*FCoreStyle::Get().GetBrush("WhiteBrush"));
		return &Style;
	}
	static TSharedRef<SButton> Button(const FString& S, TFunction<void()> Click, int32 Size = 16, TAttribute<FSlateColor> Back = FSlateColor(Chalk()))
	{
		return SNew(SButton).ButtonStyle(Flat()).ButtonColorAndOpacity(Back).ContentPadding(FMargin(14, 6))
			.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
			[ SNew(STextBlock).Text(Text(S)).Font(FCoreStyle::GetDefaultFontStyle("Bold", Size)).ColorAndOpacity(FSlateColor(Night(1.f))) ];
	}
	static void Row(SVerticalBox& Box, const TSharedRef<SWidget>& Widget, float Gap = 6.f)
	{
		Box.AddSlot().AutoHeight().Padding(0, Gap).HAlign(HAlign_Left)[ Widget ];
	}
}

void SZ1Menus::Construct(const FArguments&, UZ1SettingsSubsystem* InSettings)
{
	Settings = InSettings;
	if (InSettings) PlayerName = UTF8_TO_TCHAR(InSettings->GetStore().Text("name").c_str());
	Rebuild();
}

void SZ1Menus::Show(EZ1Screen Next)
{
	if (Next == EZ1Screen::Settings && Screen != EZ1Screen::Settings) Before = Screen;
	Screen = Next;
	Rebinding.Reset();
	RebindNote.Reset();
	Rebuild();
	if (OnScreen) OnScreen(Screen);
	if (Screen != EZ1Screen::None && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetKeyboardFocus(FocusTarget.IsValid() ? FocusTarget : TSharedPtr<SWidget>(AsShared()));
	}
}

void SZ1Menus::ShowDeath(double Days, const FString& By, int32 Kills, const TArray<TPair<int32, FString>>& Beds)
{
	DeathBeds = Beds;
	DeathTitle = UTF8_TO_TCHAR(z1::hud::DeathHeadline(Days).c_str());
	DeathText = UTF8_TO_TCHAR(z1::hud::DeathLine(TCHAR_TO_UTF8(*By), Kills).c_str());
	Show(EZ1Screen::Death);
}

void SZ1Menus::ShowNotice(const FString& Title, const FString& Text)
{
	NoticeTitle = Title;
	NoticeText = Text;
	Show(EZ1Screen::Notice);
}

void SZ1Menus::Rebuild()
{
	FocusTarget.Reset();
	if (Screen == EZ1Screen::None)
	{
		SetVisibility(EVisibility::Collapsed);
		ChildSlot[ SNullWidget::NullWidget ];
		return;
	}
	SetVisibility(EVisibility::Visible);
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (Screen == EZ1Screen::Chat)
	{
		TSharedPtr<SEditableTextBox> Input;
		ChildSlot
		.HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(40, 0, 0, 220)
		[
			SNew(SBox).WidthOverride(520)
			[
				SAssignNew(Input, SEditableTextBox).HintText(Z1MenuStyle::Text(TEXT("Say something to everyone, Enter to send")))
				.OnTextCommitted_Lambda([this](const FText& Value, ETextCommit::Type How)
				{
					if (How == ETextCommit::Default) return;
					const FString Line = Value.ToString().TrimStartAndEnd().Left(200);
					if (How == ETextCommit::OnEnter && !Line.IsEmpty() && OnChat) OnChat(Line);
					if (Screen == EZ1Screen::Chat) Show(EZ1Screen::None);
				})
			]
		];
		FocusTarget = Input;
		return;
	}
	switch (Screen)
	{
	case EZ1Screen::Title: BuildTitle(*Box); break;
	case EZ1Screen::Pause: BuildPause(*Box); break;
	case EZ1Screen::Settings: BuildSettings(*Box); break;
	case EZ1Screen::Death: BuildDeath(*Box); break;
	case EZ1Screen::Notice:
		Z1MenuStyle::Row(*Box, Z1MenuStyle::Label(NoticeTitle, 36, Z1MenuStyle::Chalk(), true));
		Z1MenuStyle::Row(*Box, Z1MenuStyle::Label(NoticeText, 14, Z1MenuStyle::Chalk()));
		break;
	default: break;
	}
	ChildSlot
	.HAlign(HAlign_Fill).VAlign(VAlign_Fill).Padding(0)
	[
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(Z1MenuStyle::Night(Screen == EZ1Screen::Settings ? 0.97f : 0.85f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SDPIScaler).DPIScale_Lambda([this]()
			{
				const float High = static_cast<float>(GetCachedGeometry().GetLocalSize().Y);
				return High > 0.f ? FMath::Clamp(High / 1080.f, 1.f, 1.34f) : 1.f;
			})
			[ SNew(SBox).WidthOverride(820).MaxDesiredHeight(900)[ Box ] ]
		]
	];
}

void SZ1Menus::BuildTitle(SVerticalBox& Box)
{
	using namespace Z1MenuStyle;
	Row(Box, Label(TEXT("Hush"), 72, Chalk(), true));
	Row(Box, Label(TEXT("Every sound you make travels a set distance, and everything dead inside it turns to look. Walk, and 7 metres hear you. Fire a rifle, and 260 do."), 16, Chalk()), 12);
	auto Play = [this]()
	{
		FString Name = PlayerName.TrimStartAndEnd().Left(20);
		if (Name.IsEmpty()) Name = TEXT("Survivor");
		if (Settings.IsValid()) Settings->Set(TEXT("name"), z1::settings::Value(std::string(TCHAR_TO_UTF8(*Name))));
		Show(EZ1Screen::None);
		if (OnPlay) OnPlay(Name);
	};
	TSharedPtr<SEditableTextBox> NameBox;
	Box.AddSlot().AutoHeight().Padding(0, 8)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 12, 0)
		[
			SNew(SBox).WidthOverride(260)
			[
				SAssignNew(NameBox, SEditableTextBox).HintText(Text(TEXT("Your name"))).Text(Text(PlayerName))
				.OnTextChanged_Lambda([this](const FText& V) { PlayerName = V.ToString(); })
				.OnTextCommitted_Lambda([Play](const FText&, ETextCommit::Type How) { if (How == ETextCommit::OnEnter) Play(); })
			]
		]
		+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("Play"), Play, 20) ]
	];
	FocusTarget = NameBox;
	Row(Box, Button(TEXT("Settings and controls"), [this]() { Show(EZ1Screen::Settings); }));
	Row(Box, Label(TEXT("Headphones recommended. You will hear them before you see them."), 12, Dim()), 16);
}

void SZ1Menus::BuildPause(SVerticalBox& Box)
{
	using namespace Z1MenuStyle;
	Row(Box, Label(TEXT("Stay low"), 44, Chalk(), true));
	Row(Box, Label(TEXT("The world does not stop while this is open."), 14, Chalk()), 8);
	Row(Box, Button(TEXT("Back to it"), [this]() { Show(EZ1Screen::None); if (OnResume) OnResume(); }, 20));
	Row(Box, Button(TEXT("Journal"), [this]() { if (OnJournal) OnJournal(); }, 20));
	Row(Box, Button(TEXT("Settings and controls"), [this]() { Show(EZ1Screen::Settings); }, 20));
	Row(Box, Button(TEXT("Leave the valley"), [this]() { if (OnQuit) OnQuit(); }, 20));
}

void SZ1Menus::BuildDeath(SVerticalBox& Box)
{
	using namespace Z1MenuStyle;
	Row(Box, Label(DeathTitle, 40, Chalk(), true));
	Row(Box, Label(DeathText, 14, Chalk()));
	Row(Box, Label(TEXT("What you carried is still on your body, where you fell."), 14, Dim()), 10);
	Row(Box, Button(TEXT("Start again on the west road"), [this]() { if (OnRespawn) OnRespawn(TEXT("coast")); }));
	for (const TPair<int32, FString>& Bed : DeathBeds)
	{
		const int32 Id = Bed.Key;
		Row(Box, Button(TEXT("Wake at your ") + Bed.Value, [this, Id]() { if (OnRespawn) OnRespawn(FString::FromInt(Id)); }));
	}
}

void SZ1Menus::BuildSettings(SVerticalBox& Box)
{
	using namespace Z1MenuStyle;
	UZ1SettingsSubsystem* S = Settings.Get();
	if (!S) return;
	Row(Box, Label(TEXT("Settings"), 40, Chalk(), true));

	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	const TCHAR* const PageNames[] = {TEXT("Picture"), TEXT("Camera"), TEXT("Controls"), TEXT("Sound")};
	for (int32 I = 0; I < 4; ++I)
	{
		Tabs->AddSlot().AutoWidth().Padding(0, 0, 8, 0)
		[ Button(PageNames[I], [this, I]() { Page = I; Rebinding.Reset(); Rebuild(); }, 14, FSlateColor(I == Page ? Tape() : Dim())) ];
	}
	Box.AddSlot().AutoHeight().Padding(0, 8)[ Tabs ];

	TSharedRef<SScrollBox> Scroll = SNew(SScrollBox);
	Box.AddSlot().AutoHeight()[ SNew(SBox).HeightOverride(520)[ Scroll ] ];

	auto Line = [&Scroll](const FString& Name, const TSharedRef<SWidget>& Control)
	{
		Scroll->AddSlot().Padding(0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SBox).WidthOverride(200)[ Label(Name, 13, Chalk()) ] ]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ Control ]
		];
	};
	struct FOption { const TCHAR* Text; z1::settings::Value Value; };
	auto Choice = [this, &Line](const TCHAR* Key, const TCHAR* Name, std::initializer_list<FOption> Options)
	{
		TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
		for (const FOption& O : Options)
		{
			const FString Id = Key;
			const z1::settings::Value V = O.Value;
			const TAttribute<FSlateColor> Back = TAttribute<FSlateColor>::CreateLambda([this, Id, V]()
			{
				const bool bOn = Settings.IsValid() && Settings->GetStore().Get(TCHAR_TO_UTF8(*Id)) == V;
				return FSlateColor(bOn ? Z1MenuStyle::Chalk() : Z1MenuStyle::Dim() * 0.45f);
			});
			Buttons->AddSlot().AutoWidth().Padding(0, 0, 3, 0)
			[ Z1MenuStyle::Button(O.Text, [this, Id, V]() { if (Settings.IsValid()) Settings->Set(Id, V); }, 12, Back) ];
		}
		Line(Name, Buttons);
	};
	auto Range = [this, &Line](const TCHAR* Key, const TCHAR* Name, float Low, float High, float Step, bool bPercent)
	{
		const FString Id = Key;
		auto Value = [this, Id]() { return Settings.IsValid() ? static_cast<float>(Settings->GetStore().Number(TCHAR_TO_UTF8(*Id))) : 0.f; };
		Line(Name,
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SSlider).MinValue(Low).MaxValue(High).StepSize(Step).MouseUsesStep(true)
				.Value_Lambda(Value)
				.OnValueChanged_Lambda([this, Id](float V) { if (Settings.IsValid()) Settings->Set(Id, z1::settings::Value(static_cast<double>(V))); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(60)
				[
					SNew(STextBlock).ColorAndOpacity(FSlateColor(Chalk()))
					.Text_Lambda([Value, bPercent]()
					{
						const float V = Value();
						return Z1MenuStyle::Text(bPercent ? FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V * 100)) : FString::SanitizeFloat(FMath::RoundToFloat(V * 100) / 100, 0));
					})
				]
			]);
	};

	if (Page == 0)
	{
		Choice(TEXT("quality"), TEXT("Picture"), {{TEXT("Low"), "low"}, {TEXT("Medium"), "medium"}, {TEXT("High"), "high"}});
		Choice(TEXT("window"), TEXT("Window"), {{TEXT("Window"), "windowed"}, {TEXT("Borderless"), "borderless"}, {TEXT("Full screen"), "fullscreen"}});
		Choice(TEXT("vsync"), TEXT("Vertical sync"), {{TEXT("On"), 1.0}, {TEXT("Off"), 0.0}});
		Range(TEXT("fps_cap"), TEXT("Frame limit"), 0, 240, 10, false);
		Range(TEXT("render_scale"), TEXT("Render scale"), 0.5f, 1.f, 0.05f, true);
		Choice(TEXT("msaa"), TEXT("Smooth edges"), {{TEXT("Off"), 0.0}, {TEXT("2x"), 2.0}, {TEXT("4x"), 4.0}, {TEXT("8x"), 8.0}});
		Choice(TEXT("fxaa"), TEXT("Soften jaggies"), {{TEXT("On"), 1.0}, {TEXT("Off"), 0.0}});
		Choice(TEXT("shadows"), TEXT("Shadows"), {{TEXT("Off"), "off"}, {TEXT("Low"), "low"}, {TEXT("Medium"), "medium"}, {TEXT("High"), "high"}});
		Choice(TEXT("ssao"), TEXT("Contact shadows"), {{TEXT("On"), 1.0}, {TEXT("Off"), 0.0}});
		Choice(TEXT("glow"), TEXT("Glow"), {{TEXT("On"), 1.0}, {TEXT("Off"), 0.0}});
		Choice(TEXT("motion_blur"), TEXT("Motion blur"), {{TEXT("On"), 1.0}, {TEXT("Off"), 0.0}});
		Range(TEXT("view_distance"), TEXT("View distance"), 0.5f, 1.5f, 0.05f, true);
		Range(TEXT("brightness"), TEXT("Brightness"), 0.6f, 1.4f, 0.02f, true);
	}
	else if (Page == 1)
	{
		Range(TEXT("fov"), TEXT("Field of view"), 55, 95, 1, false);
		Choice(TEXT("view"), TEXT("Camera"), {{TEXT("Over the shoulder"), "third"}, {TEXT("First person"), "first"}});
		Choice(TEXT("shoulder"), TEXT("Shoulder"), {{TEXT("Right"), "right"}, {TEXT("Left"), "left"}});
		Range(TEXT("head_bob"), TEXT("Head bob"), 0, 1, 0.05f, true);
		Range(TEXT("sens"), TEXT("Mouse speed"), 0.2f, 3, 0.05f, false);
		Range(TEXT("aim_sens"), TEXT("Aiming speed"), 0.3f, 1, 0.05f, true);
		Choice(TEXT("invert"), TEXT("Look up with"), {{TEXT("Mouse up"), 0.0}, {TEXT("Mouse down"), 1.0}});
	}
	else if (Page == 2)
	{
		Choice(TEXT("toggle_crouch"), TEXT("Crouch"), {{TEXT("Press to toggle"), 1.0}, {TEXT("Hold"), 0.0}});
		Choice(TEXT("toggle_aim"), TEXT("Aim"), {{TEXT("Hold"), 0.0}, {TEXT("Press to toggle"), 1.0}});
		if (!RebindNote.IsEmpty()) Scroll->AddSlot()[ Label(RebindNote, 13, Tape()) ];
		for (const z1::data::KeyRow& Key : z1::data::Keys)
		{
			const FString Action = UTF8_TO_TCHAR(Key.Action), Name = UTF8_TO_TCHAR(Key.Label);
			const FKey Bound = S->KeyFor(Action);
			const FString Cap = Rebinding == Action ? FString(TEXT("Press a key")) : (Bound.IsValid() ? Bound.GetDisplayName().ToString() : FString(TEXT("?")));
			Line(Name, Button(Cap, [this, Action, Name]()
			{
				Rebinding = Action;
				RebindNote = FString::Printf(TEXT("Press the key for: %s. Escape keeps the old one."), *Name);
				Rebuild();
				FSlateApplication::Get().SetKeyboardFocus(AsShared());
			}, 12));
		}
		for (const z1::data::TextRow& Help : z1::data::MouseHelp) Line(UTF8_TO_TCHAR(Help.Key), Label(UTF8_TO_TCHAR(Help.Text), 13, Chalk()));
		Line(TEXT(""), Button(TEXT("Put every key back"), [this]() { if (Settings.IsValid()) Settings->ResetKeys(); Rebuild(); }, 12));
	}
	else
	{
		Range(TEXT("volume"), TEXT("Volume"), 0, 1, 0.02f, true);
		Range(TEXT("music"), TEXT("Music"), 0, 1, 0.02f, true);
		Range(TEXT("sfx"), TEXT("Effects"), 0, 1, 0.02f, true);
		Range(TEXT("ambience"), TEXT("Surroundings"), 0, 1, 0.02f, true);
		Range(TEXT("ui_volume"), TEXT("Menus"), 0, 1, 0.02f, true);
		Choice(TEXT("mute_unfocused"), TEXT("In the background"), {{TEXT("Silent"), 1.0}, {TEXT("Keep playing"), 0.0}});
	}

	Box.AddSlot().AutoHeight().Padding(0, 10)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[ Button(TEXT("Done"), [this]() { Show(Before); }, 18) ]
		+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("Defaults"), [this]() { if (Settings.IsValid()) Settings->ResetAll(); Rebuild(); }, 14, FSlateColor(Dim())) ]
	];
}

// while rebinding, the next key belongs to us, before any button sees it
FReply SZ1Menus::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Rebinding.IsEmpty() || !Settings.IsValid()) return SCompoundWidget::OnPreviewKeyDown(Geometry, Event);
	const FString Action = Rebinding;
	Rebinding.Reset();
	RebindNote.Reset();
	if (Event.GetKey() != EKeys::Escape)
	{
		const FString Lost = Settings->Rebind(Action, Event.GetKey());
		if (!Lost.IsEmpty()) RebindNote = FString::Printf(TEXT("%s no longer has a key."), *Lost);
	}
	Rebuild();
	FSlateApplication::Get().SetKeyboardFocus(AsShared());
	return FReply::Handled();
}

FReply SZ1Menus::OnKeyDown(const FGeometry&, const FKeyEvent& Event)
{
	// while the menu has the keyboard the game never sees the Pause key, so P closes it from here
	if (Event.GetKey() == EKeys::Escape || (Event.GetKey() == EKeys::P && Screen == EZ1Screen::Pause))
	{
		if (Screen == EZ1Screen::Settings) Show(Before);
		else if (Screen == EZ1Screen::Pause || Screen == EZ1Screen::Notice) { Show(EZ1Screen::None); if (OnResume) OnResume(); }
		else if (Screen == EZ1Screen::Chat) Show(EZ1Screen::None);
		return FReply::Handled();
	}
	return FReply::Unhandled();
}
