#include "Online/Z1OnlineModule.h"
#include "Online/Z1Panel.h"
#include "Core/Z1GameSubsystem.h"
#include "Net/Z1NetSubsystem.h"
#include "UI/Z1HUD.h"
#include "UI/Z1Menus.h"
#include "UI/Z1SettingsSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace Z1Panel;

namespace
{
	FString SavedServers() { return FPaths::ProjectSavedDir() / TEXT("z1_servers.txt"); }

	/** GET a small JSON answer; Done gets the status (0 for none), the body when it parsed, and how long it took */
	void GetJson(const FString& Url, TFunction<void(int32, TSharedPtr<FJsonObject>, int32)> Done)
	{
		const double Started = FPlatformTime::Seconds();
		auto Request = FHttpModule::Get().CreateRequest();
		Request->SetURL(Url);
		Request->SetVerb(TEXT("GET"));
		Request->SetTimeout(4.f);
		Request->OnProcessRequestComplete().BindLambda([Done, Started](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
		{
			const int32 Code = bOk && Response.IsValid() ? Response->GetResponseCode() : 0;
			TSharedPtr<FJsonObject> Body;
			if (Code == 200)
			{
				const FString Text = Response->GetContentAsString();
				if (Text.Len() <= 65536) FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Body);
			}
			Done(Code, Body, FMath::RoundToInt((FPlatformTime::Seconds() - Started) * 1000));
		});
		Request->ProcessRequest();
	}

	// what a server or the list says about one server; lengths as the web client cuts them
	z1::servers::Info ReadInfo(const FJsonObject& From)
	{
		z1::servers::Info I;
		I.Ok = true;
		FString Text;
		double Number = 0;
		I.Name = Utf8(From.TryGetStringField(TEXT("name"), Text) && !Text.IsEmpty() ? Text.Left(40) : FString(TEXT("HUSH server")));
		if (From.TryGetStringField(TEXT("motd"), Text)) I.Motd = Utf8(Text.Left(200));
		if (From.TryGetStringField(TEXT("registry"), Text)) I.Registry = Utf8(Text);
		if (From.TryGetNumberField(TEXT("players"), Number)) I.Players = static_cast<int>(Number);
		if (From.TryGetNumberField(TEXT("maxPlayers"), Number)) I.MaxPlayers = static_cast<int>(Number);
		From.TryGetBoolField(TEXT("locked"), I.Locked);
		return I;
	}
}

void AZ1OnlineModule::InitModule(UZ1GameSubsystem& Game)
{
	UZ1NetSubsystem* Net = Game.Net();
	Net->OnStatus.AddUObject(this, &AZ1OnlineModule::HandleStatus);
	// the name given last time, before the first connection goes out; -name= and z1.cfg have already had their say
	const UZ1SettingsSubsystem* Settings = GetGameInstance()->GetSubsystem<UZ1SettingsSubsystem>();
	if (Settings && Net->PlayerName == TEXT("Survivor"))
	{
		const FString Name = Str(Settings->GetStore().Text("name"));
		if (!Name.IsEmpty()) Net->PlayerName = Name;
	}
	LoadSaved();
}

void AZ1OnlineModule::EndPlay(const EEndPlayReason::Type Reason)
{
	ShowButton(false);
	if (Panel.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Panel.ToSharedRef());
	Panel.Reset();
	Super::EndPlay(Reason);
}

void AZ1OnlineModule::LoadSaved()
{
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *SavedServers())) Saved.Read(Utf8(Text));
}

void AZ1OnlineModule::Keep() const
{
	FFileHelper::SaveStringToFile(Str(Saved.Write()), *SavedServers(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

FString AZ1OnlineModule::CurrentName() const
{
	const UZ1GameSubsystem* Game = GameState();
	return Game ? Game->Net()->PlayerName : FString(TEXT("Survivor"));
}

void AZ1OnlineModule::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AZ1HUD* H = Hud(GetWorld());
	if (!H || !H->Menus.IsValid()) return;
	if (!bWired)
	{
		bWired = true;
		// Play on the title: join under the name typed there (the first connection went out before it was typed)
		TWeakObjectPtr<AZ1OnlineModule> Self(this);
		H->Menus->OnPlay = [Self](const FString& Name)
		{
			UZ1GameSubsystem* Game = Self.IsValid() ? Self->GameState() : nullptr;
			if (Game && (Name != Game->Net()->PlayerName || !Game->Net()->IsJoined())) Game->Net()->Connect(FString(), Name);
		};
	}
	const EZ1Screen Screen = H->Menus->Current();
	ShowButton(!Panel.IsValid() && (Screen == EZ1Screen::Title || Screen == EZ1Screen::Pause || Screen == EZ1Screen::Notice));
	if (!PendingRefusal.IsEmpty())
	{
		// a tick later than the HUD's own notice, so this is the one on top
		const FString Why = PendingRefusal;
		PendingRefusal.Reset();
		const UZ1GameSubsystem* Game = GameState();
		const z1::servers::Address Here = z1::servers::ParseAddress(Utf8(Game->Net()->Url));
		Hide();
		if (Here.Ok) { AddressText = Str(Here.Host); Found = Here.Origin; }
		Show(Why.Left(1).ToUpper() + Why.Mid(1) + TEXT(". Type the password and press Join."));
		if (Here.Ok) Check(Here.Origin);
		if (PasswordBox.IsValid()) FSlateApplication::Get().SetKeyboardFocus(PasswordBox);
	}
}

void AZ1OnlineModule::HandleStatus(const FString& State, const FString& Detail)
{
	if (State == TEXT("refused") && Detail.Contains(TEXT("password"))) PendingRefusal = Detail;
}

void AZ1OnlineModule::ShowButton(bool bShow)
{
	if (bShow == ServersButton.IsValid() || !GEngine || !GEngine->GameViewport) return;
	if (!bShow)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(ServersButton.ToSharedRef());
		ServersButton.Reset();
		return;
	}
	TWeakObjectPtr<AZ1OnlineModule> Self(this);
	// an overlay that only the button itself catches the mouse on, so the menu under it still works
	SAssignNew(ServersButton, SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(40)
		[
			SNew(SVerticalBox)
			// what this server says about itself: its name and message
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 0, 0, 10)
			[
				SNew(SBox).MaxDesiredWidth(420)
				[
					SNew(STextBlock).AutoWrapText(true).Justification(ETextJustify::Right).ColorAndOpacity(FSlateColor(Dim()))
					.Text_Lambda([Self]() { return Self.IsValid() ? FText::FromString(Self->HereLine) : FText::GetEmpty(); })
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
			[ Button(TEXT("Servers"), [Self]() { if (Self.IsValid()) Self->Show(); }, 18) ]
		];
	GEngine->GameViewport->AddViewportWidgetContent(ServersButton.ToSharedRef(), 25);
	FetchHere();
}

void AZ1OnlineModule::FetchHere()
{
	HereLine.Reset();
	const UZ1GameSubsystem* Game = GameState();
	const z1::servers::Address Here = z1::servers::ParseAddress(Game ? Utf8(Game->Net()->Url) : std::string());
	if (!Here.Ok) return;
	TWeakObjectPtr<AZ1OnlineModule> Self(this);
	GetJson(Str(Here.Origin) + TEXT("/info"), [Self, Origin = Here.Origin](int32, TSharedPtr<FJsonObject> Body, int32)
	{
		if (!Self.IsValid() || !Body.IsValid()) return;
		// an answer about a server we have since left says nothing about this one
		const UZ1GameSubsystem* Now = Self->GameState();
		FString Kind;
		if (!Now || z1::servers::ParseAddress(Utf8(Now->Net()->Url)).Origin != Origin) return;
		if (!Body->TryGetStringField(TEXT("game"), Kind) || Kind != TEXT("hush")) return;
		const z1::servers::Info I = ReadInfo(*Body);
		Self->HereLine = TEXT("On ") + Str(I.Name) + (I.Motd.empty() ? FString() : TEXT(": ") + Str(I.Motd));
	});
}

void AZ1OnlineModule::Hide()
{
	if (!Panel.IsValid()) return;
	const TSharedPtr<SZ1Panel> Old = Panel;
	Panel.Reset();
	Lists.Reset();
	PasswordBox.Reset();
	Z1Panel::Close(GetWorld(), Old);
}

void AZ1OnlineModule::Show(const FString& Note)
{
	if (Panel.IsValid()) return;
	ShowButton(false);
	NoteText = Note;
	NameText = CurrentName();
	PasswordText.Reset();
	TWeakObjectPtr<AZ1OnlineModule> Self(this);
	auto FindNow = [Self]() { if (Self.IsValid()) Self->Find(); };
	auto Field = [](const FString& Hint, const FString& Value, float Width, TFunction<void(const FString&)> Changed, TFunction<void()> Entered, bool bSecret, TSharedPtr<SEditableTextBox>* Out)
	{
		TSharedRef<SEditableTextBox> Input = SNew(SEditableTextBox).HintText(FText::FromString(Hint)).Text(FText::FromString(Value)).IsPassword(bSecret)
			.OnTextChanged_Lambda([Changed](const FText& V) { Changed(V.ToString()); })
			.OnTextCommitted_Lambda([Entered](const FText&, ETextCommit::Type How) { if (How == ETextCommit::OnEnter) Entered(); });
		if (Out) *Out = Input;
		return SNew(SBox).WidthOverride(Width)[ Input ];
	};

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Row(*Box, Label(TEXT("Servers"), 30, Chalk(), true));
	Row(*Box, Label(TEXT("Join a friend by address. The name is who you are on that server."), 12, Dim()));
	Box->AddSlot().AutoHeight().Padding(0, 6)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
		[ Field(TEXT("Your name"), NameText, 170, [Self](const FString& V) { if (Self.IsValid()) Self->NameText = V; }, FindNow, false, nullptr) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
		[ Field(TEXT("203.0.113.7:3000"), AddressText, 300, [Self](const FString& V) { if (Self.IsValid()) Self->AddressText = V; }, FindNow, false, nullptr) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
		[ Field(TEXT("Password, if it has one"), FString(), 220, [Self](const FString& V) { if (Self.IsValid()) Self->PasswordText = V; }, FindNow, true, &PasswordBox) ]
		+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("Find"), FindNow, 14) ]
	];
	TSharedRef<SScrollBox> Scroll = SNew(SScrollBox);
	Scroll->AddSlot()[ SAssignNew(Lists, SVerticalBox) ];
	Box->AddSlot().FillHeight(1.f)[ Scroll ];
	Row(*Box, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("Back"), [Self]() { if (Self.IsValid()) Self->Hide(); }, 16) ], 8);

	SAssignNew(Panel, SZ1Panel)[ Box ];
	Panel->OnClose = [Self]() { if (Self.IsValid()) Self->Hide(); };
	Z1Panel::Open(GetWorld(), Panel.ToSharedRef(), 30);

	Public.clear();
	ListNote = "Looking for the public list";
	for (const z1::servers::Saved& F : Saved.List) Check(F.Origin);
	// the public list is the one the server we are set to points at
	const UZ1GameSubsystem* Game = GameState();
	const z1::servers::Address Here = z1::servers::ParseAddress(Game ? Utf8(Game->Net()->Url) : std::string());
	if (Here.Ok)
	{
		GetJson(Str(Here.Origin) + TEXT("/info"), [Self](int32 Code, TSharedPtr<FJsonObject> Body, int32)
		{
			if (!Self.IsValid()) return;
			FString Registry;
			if (Body.IsValid() && Body->TryGetStringField(TEXT("registry"), Registry) && !Registry.IsEmpty()) Self->FetchList(Utf8(Registry));
			else
			{
				Self->ListNote = "This server does not use a public server list. Ask your friend for their address and type it above.";
				Self->Refresh();
			}
		});
	}
	else ListNote = "No public list: join a server by address first.";
	Refresh();
}

void AZ1OnlineModule::Find()
{
	const z1::servers::Address A = z1::servers::ParseAddress(Utf8(AddressText));
	if (!A.Ok)
	{
		NoteText = TEXT("That does not look like an address. Try something like 203.0.113.7:3000.");
		Found.clear();
		Refresh();
		return;
	}
	NoteText.Reset();
	Found = A.Origin;
	Known.erase(Found);
	Check(Found);
	Refresh();
}

void AZ1OnlineModule::Check(const std::string& Origin)
{
	TWeakObjectPtr<AZ1OnlineModule> Self(this);
	GetJson(Str(Origin) + TEXT("/info"), [Self, Origin](int32 Code, TSharedPtr<FJsonObject> Body, int32 Ms)
	{
		if (!Self.IsValid()) return;
		z1::servers::Info I;
		FString Game;
		if (Body.IsValid() && Body->TryGetStringField(TEXT("game"), Game) && Game == TEXT("hush"))
		{
			I = ReadInfo(*Body);
			I.Ms = Ms;
			if (Self->Saved.Rename(Origin, I.Name)) Self->Keep();
		}
		else I.Why = Code == 0 ? "no answer" : (Code == 200 ? "not a HUSH server" : "answered " + std::to_string(Code));
		Self->Known[Origin] = I;
		Self->Refresh();
	});
}

void AZ1OnlineModule::FetchList(const std::string& Registry)
{
	TWeakObjectPtr<AZ1OnlineModule> Self(this);
	ListNote = "From " + Registry;
	GetJson(Str(Registry) + TEXT("/api/servers"), [Self](int32 Code, TSharedPtr<FJsonObject> Body, int32)
	{
		if (!Self.IsValid()) return;
		const TArray<TSharedPtr<FJsonValue>>* Servers = nullptr;
		if (!Body.IsValid() || !Body->TryGetArrayField(TEXT("servers"), Servers))
		{
			Self->ListNote = "The public list could not be loaded.";
			Self->Refresh();
			return;
		}
		Self->Public.clear();
		std::vector<std::string> Ask;
		for (const TSharedPtr<FJsonValue>& Value : *Servers)
		{
			const TSharedPtr<FJsonObject> S = Value->AsObject();
			FString Address;
			if (!S.IsValid() || !S->TryGetStringField(TEXT("address"), Address)) continue;
			const z1::servers::Address A = z1::servers::ParseAddress(Utf8(Address));
			if (!A.Ok || A.Origin.rfind("http://", 0) != 0 || Self->Public.size() >= 100) continue;
			Self->Public.push_back(A.Origin);
			// shown from the list's word at once, then asked directly
			Self->Known.emplace(A.Origin, ReadInfo(*S));
			Ask.push_back(A.Origin);
		}
		if (Self->Public.empty()) Self->ListNote = "Nobody is listed right now.";
		Self->Refresh();
		for (const std::string& Origin : Ask) Self->Check(Origin);
	});
}

TSharedRef<SWidget> AZ1OnlineModule::ServerRow(const std::string& Origin, const std::string& Name)
{
	const auto It = Known.find(Origin);
	const z1::servers::Info* I = It == Known.end() ? nullptr : &It->second;
	const z1::servers::Address A = z1::servers::ParseAddress(Origin);
	const std::string Title = I && I->Ok ? I->Name : (Name.empty() ? A.Host : Name);
	const UZ1GameSubsystem* Game = GameState();
	const bool bHere = Game && Game->Net()->IsJoined() && z1::servers::ParseAddress(Utf8(Game->Net()->Url)).Origin == Origin;
	const bool bSaved = Saved.Has(Origin);

	TSharedRef<SVerticalBox> Words = SNew(SVerticalBox);
	Row(*Words, Label(Str(Title) + (bHere ? TEXT("  (you are here)") : TEXT("")), 14, Chalk(), true), 0);
	if (I && I->Ok && !I->Motd.empty()) Row(*Words, Label(Str(I->Motd), 11, Dim()), 0);
	Row(*Words, Label(Str(z1::servers::Facts(I) + "   " + A.Host), 11, Dim()), 0);

	TWeakObjectPtr<AZ1OnlineModule> Self(this);
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)[ Words ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)
		[ Button(bHere ? TEXT("Play here") : TEXT("Join"), [Self, A]() { if (Self.IsValid()) Self->Join(A); }) ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			Button(bSaved ? TEXT("Forget") : TEXT("Save"), [Self, Origin, Title]()
			{
				if (!Self.IsValid()) return;
				if (Self->Saved.Has(Origin)) Self->Saved.Remove(Origin);
				else Self->Saved.Add(Origin, Title);
				Self->Keep();
				Self->Refresh();
			}, 12, FSlateColor(Dim()))
		];
}

// only the lists are rebuilt, so what is being typed stays where it is
void AZ1OnlineModule::Refresh()
{
	if (!Lists.IsValid()) return;
	// a button that was just pressed lives in these lists: rebuild on the next tick, not under its feet
	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (!Lists.IsValid()) return;
		Lists->ClearChildren();
		if (!NoteText.IsEmpty()) Row(*Lists, Label(NoteText, 13, Tape()), 6);
		if (!Found.empty()) Row(*Lists, ServerRow(Found, ""));
		Row(*Lists, Label(TEXT("Saved"), 17, Tape(), true), 8);
		if (Saved.List.empty()) Row(*Lists, Label(TEXT("Servers you save show here, so you can find them again."), 12, Dim()));
		for (const z1::servers::Saved& F : Saved.List) Row(*Lists, ServerRow(F.Origin, F.Name));
		Row(*Lists, Label(TEXT("Public list"), 17, Tape(), true), 8);
		if (!ListNote.empty()) Row(*Lists, Label(Str(ListNote), 12, Dim()));
		for (const std::string& Origin : Public) Row(*Lists, ServerRow(Origin, ""));
	}));
}

void AZ1OnlineModule::Join(const z1::servers::Address& Where)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Where.Ok) return;
	const auto It = Known.find(Where.Origin);
	if (It != Known.end() && It->second.Locked && PasswordText.IsEmpty())
	{
		NoteText = TEXT("That server needs a password. Type it above and press Join again.");
		Refresh();
		if (PasswordBox.IsValid()) FSlateApplication::Get().SetKeyboardFocus(PasswordBox);
		return;
	}
	FString Name = NameText.TrimStartAndEnd().Left(20);
	if (Name.IsEmpty()) Name = TEXT("Survivor");
	const FString Url = Str(Where.Ws);
	UZ1NetSubsystem* Net = Game->Net();
	// set outright: an empty one must not leave the last server's password to be sent to this one
	Net->Password = PasswordText;
	Net->Connect(Url, Name);
	// the next start goes to the same place; the password is not written down
	FFileHelper::SaveStringToFile(FString::Printf(TEXT("server=%s\nname=%s\n"), *Url, *Name), *(FPaths::ProjectSavedDir() / TEXT("connection.cfg")),
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	if (UZ1SettingsSubsystem* Settings = GetGameInstance()->GetSubsystem<UZ1SettingsSubsystem>())
	{
		Settings->Set(TEXT("name"), z1::settings::Value(Utf8(Name)));
	}
	AddressText = Str(Where.Host);
	Hide();
	// into the game
	AZ1HUD* H = Hud(GetWorld());
	if (H && H->Menus.IsValid() && H->Menus->Current() != EZ1Screen::None) H->Menus->Show(EZ1Screen::None);
}
