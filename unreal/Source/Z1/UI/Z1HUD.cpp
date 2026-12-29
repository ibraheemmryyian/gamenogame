#include "UI/Z1HUD.h"
#include "UI/Z1Menus.h"
#include "UI/Z1SettingsSubsystem.h"
#include "Book/Rules/Z1Book.h"
#include "UI/Rules/Z1HudExtras.h"
#include "UI/Rules/Z1Icons.h"
#include "Z1Constants.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1ModuleActor.h"
#include "Core/Z1PlayerPawnBase.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "Components/InputComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

namespace Z1HudStyle
{
	static FLinearColor Srgb(uint8 R, uint8 G, uint8 B, float A = 1.f) { FLinearColor C = FLinearColor::FromSRGBColor(FColor(R, G, B)); C.A = A; return C; }
	static FLinearColor Chalk(float A = 1.f) { return Srgb(0xe4, 0xe4, 0xd6, A); }
	static FLinearColor Dim(float A = 1.f) { return Srgb(0xb3, 0xb5, 0xa4, A); }
	static FLinearColor Tape(float A = 1.f) { return Srgb(0xc0, 0xaa, 0x70, A); }
	static FLinearColor Red(float A = 1.f) { return Srgb(0xef, 0x7a, 0x63, A); }
	static FLinearColor Warn(float A = 1.f) { return Srgb(0xf0, 0x8a, 0x76, A); }
	static FLinearColor Amber(float A = 1.f) { return Srgb(0xe8, 0xc1, 0x8a, A); }
	static FLinearColor Shade(float A = 0.6f) { return Srgb(12, 14, 10, A); }
	static FString Str(const std::string& S) { return UTF8_TO_TCHAR(S.c_str()); }
}

void AZ1HUD::BeginPlay()
{
	Super::BeginPlay();
	APlayerController* PC = GetOwningPlayerController();
	UZ1SettingsSubsystem* Settings = GetGameInstance() ? GetGameInstance()->GetSubsystem<UZ1SettingsSubsystem>() : nullptr;
	if (Settings) Settings->Apply();

	if (GEngine && GEngine->GameViewport)
	{
		SAssignNew(Menus, SZ1Menus, Settings);
		TWeakObjectPtr<AZ1HUD> Self(this);
		Menus->OnScreen = [Self](EZ1Screen Screen)
		{
			APlayerController* Player = Self.IsValid() ? Self->GetOwningPlayerController() : nullptr;
			if (!Player) return;
			if (Screen == EZ1Screen::None)
			{
				Player->SetShowMouseCursor(false);
				Player->SetInputMode(FInputModeGameOnly());
			}
			else
			{
				Player->SetShowMouseCursor(Screen != EZ1Screen::Chat);
				FInputModeUIOnly Mode;
				Mode.SetWidgetToFocus(Self->Menus);
				Player->SetInputMode(Mode);
			}
		};
		Menus->OnQuit = [Self]()
		{
			if (Self.IsValid()) UKismetSystemLibrary::QuitGame(Self.Get(), Self->GetOwningPlayerController(), EQuitPreference::Quit, false);
		};
		Menus->OnChat = [Self](const FString& Line)
		{
			UZ1GameSubsystem* Game = Self.IsValid() ? Self->Session() : nullptr;
			if (!Game) return;
			const TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
			Body->SetStringField(TEXT("text"), Line);
			if (!Game->Send(TEXT("chat"), Body)) Self->Toast(TEXT("Not connected"), TEXT("bad"));
		};
		Menus->OnRespawn = [Self](const FString& Where)
		{
			UZ1GameSubsystem* Game = Self.IsValid() ? Self->Session() : nullptr;
			if (!Game) return;
			const TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
			// a bed goes by its number, the road by name
			if (Where.IsNumeric()) Body->SetNumberField(TEXT("at"), FCString::Atoi(*Where));
			else Body->SetStringField(TEXT("at"), Where);
			Game->Send(TEXT("respawn"), Body);
		};
		GEngine->GameViewport->AddViewportWidgetContent(Menus.ToSharedRef(), 20);
	}

	if (PC)
	{
		EnableInput(PC);
		if (InputComponent)
		{
			InputComponent->BindAction(TEXT("Pause"), IE_Pressed, this, &AZ1HUD::TogglePause);
			InputComponent->BindAction(TEXT("Chat"), IE_Pressed, this, &AZ1HUD::OpenChat);
			// the player folder acts on V too, so this one must not swallow it
			InputComponent->BindAction(TEXT("FireMode"), IE_Pressed, this, &AZ1HUD::ToggleFireMode).bConsumeInput = false;
		}
	}

	if (UZ1GameSubsystem* Game = Session())
	{
		Game->OnMessage.AddUObject(this, &AZ1HUD::HandleMessage);
		Game->OnToast.AddUObject(this, &AZ1HUD::HandleToast);
		Game->Net()->OnStatus.AddUObject(this, &AZ1HUD::HandleStatus);
		Game->Net()->OnZombies.AddUObject(this, &AZ1HUD::HandleZombies);
		Game->Net()->OnSwarm.AddUObject(this, &AZ1HUD::HandleSwarm);
		Game->Net()->OnActors.AddUObject(this, &AZ1HUD::HandleActors);
		Game->OnLocalSound.AddUObject(this, &AZ1HUD::HandleLocalSound);
		if (Game->Welcome.IsValid()) LoadStructs(*Game->Welcome);
	}
}

UZ1GameSubsystem* AZ1HUD::Session() const { return UZ1GameSubsystem::Get(this); }

// state the server and the player own, read once a frame
void AZ1HUD::Pull()
{
	UZ1GameSubsystem* Game = Session();
	if (!Game) return;
	const FJsonObject& Server = *Game->You;
	auto Read = [&Server](const TCHAR* Key, double& Out) { double V = 0; if (Server.TryGetNumberField(Key, V)) Out = V; };
	Read(TEXT("hp"), You.Hp);
	Read(TEXT("food"), You.Food);
	Read(TEXT("water"), You.Water);
	Read(TEXT("infection"), You.Infection);
	Read(TEXT("bleed"), You.Bleed);
	Read(TEXT("weight"), You.Weight);
	Read(TEXT("stamina"), You.Stamina);
	Read(TEXT("loudness"), You.Loudness);
	double Number = -1;
	Read(TEXT("slot"), Number);
	Slot = static_cast<int32>(Number);
	Number = 0;
	Read(TEXT("reserve"), Number);
	Reserve = static_cast<int32>(Number);
	Number = 0;
	Read(TEXT("ammo"), Number);
	Ammo = static_cast<int32>(Number);

	// inv = [[id, n, meta] or null, ...]
	Inventory.clear();
	bSuppressed = false;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Server.TryGetArrayField(TEXT("inv"), List))
	{
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			z1::hud::Slot Cell;
			if (Value.IsValid() && Value->Type == EJson::Array)
			{
				const TArray<TSharedPtr<FJsonValue>>& Parts = Value->AsArray();
				if (Parts.Num() >= 2)
				{
					Cell.Id = TCHAR_TO_UTF8(*Parts[0]->AsString());
					Cell.Count = static_cast<int>(Parts[1]->AsNumber());
				}
				if (Parts.Num() >= 3 && static_cast<int32>(Inventory.size()) == Slot && Parts[2].IsValid() && Parts[2]->Type == EJson::Object)
				{
					Parts[2]->AsObject()->TryGetBoolField(TEXT("sup"), bSuppressed);
					double Sup = 0;
					if (Parts[2]->AsObject()->TryGetNumberField(TEXT("sup"), Sup)) bSuppressed = Sup != 0;
				}
			}
			Inventory.push_back(Cell);
		}
	}

	// the player folder knows what is actually in your hands; without it, the belt slot says
	Item.clear();
	bAim = false;
	if (Game->LocalPlayer.IsValid())
	{
		Item = TCHAR_TO_UTF8(*Game->LocalPlayer->GetHeldItem());
		bAim = Game->LocalPlayer->IsAiming();
		Spread = Game->LocalPlayer->GetSpread();
		Ammo = Game->LocalPlayer->GetAmmo();
	}
	else if (Slot >= 0 && Slot < static_cast<int32>(Inventory.size())) Item = Inventory[Slot].Id;

	FZ1Prompt Offer;
	const bool bOffer = Game->Prompt(Offer);
	PromptText = bOffer ? Offer.Text : FString();
	PromptHold = bOffer ? Offer.Progress : -1.f;

	// trapped upstairs with something after you: say which window lets you out
	WindowHint = 0;
	if (NearAwake > 0 && Game->LocalPlayer.IsValid() && Game->IsWorldLoaded())
	{
		const FVector Feet = Game->LocalPlayer->GetGamePos();
		WindowHint = z1::hud::UpstairsWindow(Game->Rules(), Feet.X, Feet.Y, Feet.Z, Game->LocalPlayer->GetGameYaw());
	}
	AwakeNear = NearAwake;
	AwakeFar = FarAwake + SwarmAwake;
}

void AZ1HUD::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	UZ1GameSubsystem* Game = Session();
	if (!Game) return;
	auto Number = [&Message](const TCHAR* Key, double Fallback) { double V = Fallback; Message->TryGetNumberField(Key, V); return V; };
	auto String = [&Message](const TCHAR* Key) { FString V; Message->TryGetStringField(Key, V); return V; };
	if (Type == TEXT("sound"))
	{
		const FVector Me = Game->ViewerGamePos();
		Heard(String(TEXT("k")), Number(TEXT("r"), 0), Number(TEXT("x"), 0), Number(TEXT("z"), 0), Me.X, Me.Z, static_cast<int32>(Number(TEXT("by"), -2)) == Game->MyId);
	}
	else if (Type == TEXT("chat")) Say(String(TEXT("from")), String(TEXT("text")));
	else if (Type == TEXT("hurt")) Hurt(Number(TEXT("dx"), 0), Number(TEXT("dz"), 0), Number(TEXT("dmg"), 0));
	else if (Type == TEXT("dead") && Menus.IsValid())
	{
		ReloadLeft = UseLeft = 0.f;
		Menus->ShowDeath(Number(TEXT("days"), 0), String(TEXT("by")), static_cast<int32>(Number(TEXT("kills"), 0)), OwnBeds());
	}
	else if (Type == TEXT("welcome")) { Others.Reset(); ReloadLeft = UseLeft = 0.f; LoadStructs(*Message); }
	else if (Type == TEXT("struct")) SeeStruct(*Message);
	else if (Type == TEXT("structGone")) Structs.Remove(static_cast<int32>(Number(TEXT("id"), -1)));
	else if (Type == TEXT("actorGone")) Others.Remove(static_cast<int32>(Number(TEXT("id"), -1)));
	else if (Type == TEXT("error")) Toast(Message->HasField(TEXT("text")) ? String(TEXT("text")) : FString(TEXT("The server refused that")), TEXT("bad"));
	else if (Type == TEXT("spawned") && Menus.IsValid() && Menus->Current() == EZ1Screen::Death) Menus->Show(EZ1Screen::None);
}

void AZ1HUD::HandleToast(const FString& Value, const FString& Tone) { Toast(Value, Tone == TEXT("warn") ? FString(TEXT("bad")) : Tone); }

void AZ1HUD::HandleStatus(const FString& State, const FString& Detail)
{
	if (State == TEXT("joined")) { NetText.Reset(); Toast(TEXT("Connected")); }
	else if (State == TEXT("lost")) { NetText = TEXT("Offline"); Toast(TEXT("Connection lost, trying again"), TEXT("bad")); }
	else if (State == TEXT("refused"))
	{
		NetText = TEXT("Offline");
		if (Menus.IsValid()) Menus->ShowNotice(TEXT("The server said no"), Detail);
	}
	else NetText = TEXT("Connecting");
}

void AZ1HUD::HandleActors(const z1::ActorSnapshot& Snapshot)
{
	TSet<int32> Here;
	for (const z1::ActorRec& R : Snapshot.List)
	{
		Here.Add(R.Id);
		const FVector At(R.X, R.Y, R.Z);
		FOther* Found = Others.Find(R.Id);
		if (!Found) { Found = &Others.Add(R.Id); Found->Shown = At; }
		Found->Target = At;
		Found->bNpc = (R.Flags & z1::Af::NPC) != 0;
	}
	for (auto It = Others.CreateIterator(); It; ++It) if (!Here.Contains(It.Key())) It.RemoveCurrent();
}

void AZ1HUD::HandleLocalSound(const FString& Name, const FVector& GamePos)
{
	UZ1GameSubsystem* Game = Session();
	if (!Game || Item.empty()) return;
	const std::string Sound = TCHAR_TO_UTF8(*Name);
	const TSharedPtr<FJsonObject> Row = Game->Item(FString(UTF8_TO_TCHAR(Item.c_str())));
	if (!Row.IsValid()) return;
	double Seconds = 0;
	if (Sound == "reload" && Row->TryGetNumberField(TEXT("reload"), Seconds))
	{
		ReloadLeft = static_cast<float>(Seconds);
		ReloadItem = Item;
		return;
	}
	const z1::data::ItemRow* Known = z1::hud::FindItem(Item);
	if (!Known || !z1::hud::StartsUse(Sound, Known->Kind)) return;
	Seconds = 1.2;
	Row->TryGetNumberField(TEXT("use"), Seconds);
	UseLeft = UseTotal = static_cast<float>(Seconds);
	UseItem = Item;
	UseFrom = GamePos;
	UseText = UTF8_TO_TCHAR(z1::hud::UseLabel(Known->Kind, Known->Name).c_str());
}

// walking off or changing hands stops it
void AZ1HUD::StepTimers(float Dt)
{
	ReloadLeft = Item == ReloadItem ? FMath::Max(0.f, ReloadLeft - Dt) : 0.f;
	UseLeft = Item == UseItem ? FMath::Max(0.f, UseLeft - Dt) : 0.f;
	const UZ1GameSubsystem* Game = Session();
	if (UseLeft > 0 && Game && FVector::Dist(Game->ViewerGamePos(), UseFrom) > 0.6) UseLeft = 0.f;
	for (auto& Pair : Others) Pair.Value.Shown = FMath::Lerp(Pair.Value.Shown, Pair.Value.Target, FMath::Min(1.f, Dt * 12.f));
}

void AZ1HUD::ToggleFireMode()
{
	const UZ1GameSubsystem* Game = Session();
	if (!Game || Item.empty() || (Menus.IsValid() && Menus->Current() != EZ1Screen::None)) return;
	const TSharedPtr<FJsonObject> Row = Game->Item(FString(UTF8_TO_TCHAR(Item.c_str())));
	if (!Row.IsValid() || !Row->HasField(TEXT("auto"))) return;
	if (!SingleShot.erase(Item)) SingleShot.insert(Item);
}

void AZ1HUD::LoadStructs(const FJsonObject& Welcome)
{
	Structs.Reset();
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Welcome.TryGetArrayField(TEXT("structs"), List)) return;
	for (const TSharedPtr<FJsonValue>& Value : *List)
		if (Value.IsValid() && Value->Type == EJson::Object) SeeStruct(*Value->AsObject());
}

void AZ1HUD::SeeStruct(const FJsonObject& Struct)
{
	auto Number = [&Struct](const TCHAR* Key, double Fallback) { double V = Fallback; Struct.TryGetNumberField(Key, V); return V; };
	FBed Bed;
	Struct.TryGetStringField(TEXT("def"), Bed.Def);
	Bed.Pos = FVector(Number(TEXT("x"), 0), Number(TEXT("y"), 0), Number(TEXT("z"), 0));
	Bed.Owner = static_cast<int32>(Number(TEXT("owner"), -1));
	Bed.bBuilt = Number(TEXT("done"), 0) >= Number(TEXT("need"), 0);
	Structs.Add(static_cast<int32>(Number(TEXT("id"), -1)), Bed);
}

// up to six places of your own to wake up in, nearest first
TArray<TPair<int32, FString>> AZ1HUD::OwnBeds() const
{
	TArray<TPair<int32, FString>> Out;
	const UZ1GameSubsystem* Game = Session();
	const TSharedPtr<FJsonObject>* Section = nullptr;
	const TSharedPtr<FJsonObject>* Defs = nullptr;
	if (!Game || !Game->Tables.IsValid() || !Game->Tables->TryGetObjectField(TEXT("buildables"), Section)
		|| !(*Section)->TryGetObjectField(TEXT("BUILDABLES"), Defs)) return Out;
	const FVector Me = Game->ViewerGamePos();
	TArray<TPair<double, TPair<int32, FString>>> Found;
	for (const auto& Pair : Structs)
	{
		const FBed& Bed = Pair.Value;
		const TSharedPtr<FJsonObject>* Def = nullptr;
		if (!Bed.bBuilt || Bed.Owner != Game->MyId || !(*Defs)->TryGetObjectField(Bed.Def, Def) || !(*Def)->HasField(TEXT("spawn"))) continue;
		FString Name = Bed.Def;
		(*Def)->TryGetStringField(TEXT("name"), Name);
		const double Distance = FVector::Dist2D(FVector(Me.X, Me.Z, 0), FVector(Bed.Pos.X, Bed.Pos.Z, 0));
		const std::string Label = z1::hud::WakeLabel(TCHAR_TO_UTF8(*Name), Distance, z1::hud::BearingTo(Me.X, Me.Z, Bed.Pos.X, Bed.Pos.Z));
		Found.Emplace(Distance, TPair<int32, FString>(Pair.Key, UTF8_TO_TCHAR(Label.c_str())));
	}
	Found.Sort([](const TPair<double, TPair<int32, FString>>& A, const TPair<double, TPair<int32, FString>>& B) { return A.Key < B.Key; });
	for (int32 I = 0; I < Found.Num() && I < 6; ++I) Out.Add(Found[I].Value);
	return Out;
}

// names over other players you can actually see
void AZ1HUD::DrawNames(float U)
{
	UZ1GameSubsystem* Game = Session();
	const APlayerController* PC = GetOwningPlayerController();
	if (!Game || !PC || !PC->PlayerCameraManager || !Game->IsWorldLoaded()) return;
	const FVector Eye = Z1Coords::ToGame(PC->PlayerCameraManager->GetCameraLocation());
	const TSharedPtr<FJsonObject>* Progress = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Stages = nullptr;
	if (Game->Tables.IsValid() && Game->Tables->TryGetObjectField(TEXT("progress"), Progress)) (*Progress)->TryGetArrayField(TEXT("STAGES"), Stages);
	int32 Drawn = 0;
	for (const auto& Pair : Others)
	{
		const TSharedPtr<FJsonObject>* Card = Game->Cards.Find(Pair.Key);
		if (Pair.Value.bNpc || !Card || !Card->IsValid() || Drawn >= 12) continue;
		bool bNpc = false;
		FString Name;
		(*Card)->TryGetBoolField(TEXT("npc"), bNpc);
		if (bNpc || !(*Card)->TryGetStringField(TEXT("name"), Name) || Name.IsEmpty()) continue;
		const FVector At = Pair.Value.Shown;
		const float Distance = static_cast<float>(FVector::Dist(Eye, At + FVector(0, 2.05, 0)));
		if (Distance > 45) continue;
		if (Game->Rules().Raycast(Eye.X, Eye.Y, Eye.Z, At.X, At.Y + 1.7, At.Z) < 0.98) continue;
		FVector2D Screen;
		if (!PC->ProjectWorldLocationToScreen(Z1Coords::ToUE(At.X, At.Y + 2.05, At.Z), Screen, true)) continue;
		double Rank = 0;
		if ((*Card)->TryGetNumberField(TEXT("rank"), Rank) && Rank > 0 && Stages && Stages->IsValidIndex(static_cast<int32>(Rank)))
		{
			const TSharedPtr<FJsonObject>* Stage = nullptr;
			FString Title;
			if ((*Stages)[static_cast<int32>(Rank)]->TryGetObject(Stage) && (*Stage)->TryGetStringField(TEXT("rank"), Title)) Name += TEXT(", ") + Title;
		}
		Text(Name, static_cast<float>(Screen.X), static_cast<float>(Screen.Y) - U * 1.2f, U * 0.9f,
			Z1HudStyle::Chalk(z1::hud::TagAlpha(Distance)), 0.5f);
		++Drawn;
	}
}

// how many are awake out there: what the threat word is made of
void AZ1HUD::HandleZombies(const z1::ZombieSnapshot& Snapshot)
{
	if (!Snapshot.Full) return;
	const UZ1GameSubsystem* Game = Session();
	if (!Game) return;
	const FVector Me = Game->ViewerGamePos();
	NearAwake = FarAwake = 0;
	for (const z1::ZombieRec& R : Snapshot.List)
	{
		if (R.State < 2 || R.State == 9) continue;
		if (FMath::Square(R.X - Me.X) + FMath::Square(R.Z - Me.Z) < 60.0 * 60.0) ++NearAwake;
		else ++FarAwake;
	}
}

void AZ1HUD::HandleSwarm(const z1::SwarmFrame& Frame)
{
	SwarmAwake = 0;
	for (const z1::SwarmCell& Cell : Frame.Cells) SwarmAwake += Cell.Awake;
}

void AZ1HUD::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Menus.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Menus.ToSharedRef());
	Menus.Reset();
	Super::EndPlay(Reason);
}

void AZ1HUD::TogglePause()
{
	if (Menus.IsValid()) Menus->Show(Menus->Current() == EZ1Screen::None ? EZ1Screen::Pause : EZ1Screen::None);
}

void AZ1HUD::OpenChat()
{
	if (Menus.IsValid() && Menus->Current() == EZ1Screen::None) Menus->Show(EZ1Screen::Chat);
}

float AZ1HUD::ServerYaw() const
{
	const APlayerController* PC = GetOwningPlayerController();
	const UZ1GameSubsystem* Game = Session();
	if (Game && Game->LocalPlayer.IsValid()) return static_cast<float>(Game->LocalPlayer->GetGameYaw());
	return PC ? static_cast<float>(Z1Coords::YawToGame(PC->GetControlRotation().Yaw)) : 0.f;
}

void AZ1HUD::Heard(const FString& Kind, float Radius, float X, float Z, float MeX, float MeZ, bool bMine)
{
	z1::hud::HeardSound M;
	M.Kind = TCHAR_TO_UTF8(*Kind);
	M.Radius = Radius; M.X = X; M.Z = Z;
	Model.Heard(M, MeX, MeZ, bMine);
}

void AZ1HUD::Toast(const FString& Value, const FString& Tone) { Model.Toast(TCHAR_TO_UTF8(*Value), TCHAR_TO_UTF8(*Tone)); }
void AZ1HUD::Say(const FString& From, const FString& Value) { Model.Say(TCHAR_TO_UTF8(*From), TCHAR_TO_UTF8(*Value)); }
void AZ1HUD::Hurt(float Dx, float Dz, float Damage) { Model.Hurt(ServerYaw(), Dx, Dz, Damage); }

// The canvas only draws a Slate font that names a UFont asset: FCoreStyle's default has none, and every
// word on the HUD silently vanished. The engine's own Roboto is always there.
FSlateFontInfo AZ1HUD::Font(float Pixels, bool bStencil) const
{
	const UFont* Roboto = GEngine ? GEngine->GetMediumFont() : nullptr;
	const int32 Points = FMath::Max(7, FMath::RoundToInt(Pixels * 0.75f));
	return FSlateFontInfo(Roboto, Points, FName(bStencil ? TEXT("Bold") : TEXT("Regular")));
}

// a soft dark patch behind words and meters, so they read over sky and snow alike
void AZ1HUD::Backing(float X, float Y, float W, float H, float Alpha)
{
	if (Alpha <= 0.01f) return;
	const float Edge = FMath::Min(10.f, H * 0.25f);
	Rect(X, Y + Edge, W, H - 2 * Edge, Z1HudStyle::Shade(Alpha));
	Rect(X + Edge * 0.4f, Y + Edge * 0.4f, W - Edge * 0.8f, Edge * 0.6f, Z1HudStyle::Shade(Alpha));
	Rect(X + Edge * 0.4f, Y + H - Edge, W - Edge * 0.8f, Edge * 0.6f, Z1HudStyle::Shade(Alpha));
}

FVector2D AZ1HUD::Measure(const FString& Value, const FSlateFontInfo& Info) const
{
	if (!FSlateApplication::IsInitialized()) return FVector2D::ZeroVector;
	return FVector2D(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Value, Info));
}

// Align: 0 = X is the left edge, 0.5 = centre, 1 = right edge
void AZ1HUD::Text(const FString& Value, float X, float Y, float Pixels, const FLinearColor& Color, float Align, bool bStencil)
{
	if (Value.IsEmpty() || !Canvas) return;
	const FSlateFontInfo Info = Font(Pixels, bStencil);
	const float Left = Align > 0 ? X - Measure(Value, Info).X * Align : X;
	FCanvasTextItem Glyphs(FVector2D(Left, Y), FText::FromString(Value), Info, Color);
	Glyphs.EnableShadow(Z1HudStyle::Shade(0.9f * Color.A));
	Canvas->DrawItem(Glyphs);
}

void AZ1HUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float U = FMath::Clamp(W * 0.005f + H * 0.0078f, 13.f, 27.f);
	Pull();
	Model.Step(GetWorld()->GetDeltaSeconds(), ServerYaw(), static_cast<float>(You.Loudness));
	StepTimers(GetWorld()->GetDeltaSeconds());

	// low health closes in from the edges; being hit flashes
	const float Blood = FMath::Max(0.f, 1.f - static_cast<float>(You.Hp) / 62.f) * 0.5f + Model.Flash * 0.4f;
	if (Blood > 0.01f)
	{
		for (int32 I = 0; I < 4; ++I)
		{
			const float D = U * 2.f * (I + 1);
			const FLinearColor C = Z1HudStyle::Srgb(110, 12, 8, Blood * (0.45f - I * 0.09f));
			Rect(0, D - U * 2, W, U * 2, C); Rect(0, H - D, W, U * 2, C);
			Rect(D - U * 2, D, U * 2, H - 2 * D, C); Rect(W - D, D, U * 2, H - 2 * D, C);
		}
	}
	DrawNames(U);
	DrawStorySpots(U);
	DrawCompass(W, U);
	DrawNoise(W, H, U);
	DrawLeft(H, U);
	DrawBelt(W, H, U);
	DrawCentre(W, H, U);
	DrawRoad(W, H, U);

	float Y = U * 1.7f;
	for (const z1::hud::Line& T : Model.Toasts)
	{
		const float Alpha = FMath::Clamp(static_cast<float>(6.0 - (Model.Time - T.Born)), 0.f, 1.f);
		Rect(U * 1.7f, Y, 3, U * 1.2f, T.Bad ? Z1HudStyle::Red(Alpha) : (T.Good ? Z1HudStyle::Tape(Alpha) : Z1HudStyle::Dim(Alpha)));
		Text(Z1HudStyle::Str(T.Text), U * 2.4f, Y, U, Z1HudStyle::Chalk(Alpha));
		Y += U * 1.7f;
	}
	Text(NetText, W - U * 1.7f, U * 1.7f, U * 0.9f, Z1HudStyle::Dim(), 1.f);
}

// a small gold mark over each thing of the story that can be pressed, once you are near it
void AZ1HUD::DrawStorySpots(float U)
{
	using namespace Z1HudStyle;
	UZ1GameSubsystem* Game = Session();
	const APlayerController* PC = GetOwningPlayerController();
	if (!Game || !PC || !PC->PlayerCameraManager || !Game->IsWorldLoaded() || (Menus.IsValid() && Menus->Current() != EZ1Screen::None)) return;
	const FVector Eye = Z1Coords::ToGame(PC->PlayerCameraManager->GetCameraLocation());
	for (const FStorySpot& Spot : StorySpots)
	{
		const float Distance = static_cast<float>(FVector::Dist(Eye, Spot.At));
		FVector2D Screen;
		if (Distance > 40 || !PC->ProjectWorldLocationToScreen(Z1Coords::ToUE(Spot.At.X, Spot.At.Y + 1.2, Spot.At.Z), Screen, true)) continue;
		const float X = static_cast<float>(Screen.X), Y = static_cast<float>(Screen.Y), S = U * 0.4f;
		const float Alpha = FMath::Clamp((40.f - Distance) / 10.f, 0.f, 1.f);
		DrawLine(X, Y - S, X + S, Y, Tape(Alpha), 3); DrawLine(X + S, Y, X, Y + S, Tape(Alpha), 3);
		DrawLine(X, Y + S, X - S, Y, Tape(Alpha), 3); DrawLine(X - S, Y, X, Y - S, Tape(Alpha), 3);
		if (Distance < 14) Text(Spot.Label, X, Y - U * 1.8f, U * 0.85f, Chalk(Alpha), 0.5f);
	}
}

void AZ1HUD::ShowCard(const FString& Title, const FString& Line, const FString& Extra)
{
	CardTitle = Title;
	// broken by words so a long line stays between the rules
	CardLines.Reset();
	TArray<FString> Words;
	Line.ParseIntoArray(Words, TEXT(" "));
	FString Row;
	for (const FString& Word : Words)
	{
		if (!Row.IsEmpty() && Row.Len() + Word.Len() > 62) { CardLines.Add(Row); Row.Reset(); }
		Row += (Row.IsEmpty() ? TEXT("") : TEXT(" ")) + Word;
	}
	if (!Row.IsEmpty()) CardLines.Add(Row);
	CardExtra = Extra;
	CardLeft = 9.f;
}

// the goal under the net status at the top right, and the card for a new rank
void AZ1HUD::DrawRoad(float W, float H, float U)
{
	using namespace Z1HudStyle;
	// not over the pause, death or chat screens
	if (Menus.IsValid() && Menus->Current() != EZ1Screen::None) return;
	const float Right = W - U * 1.7f;
	float Top = U * 3.4f;
	if (!StoryTitle.IsEmpty())
	{
		Text(StoryTitle, Right, Top, U * 1.05f, Chalk(), 1.f, true);
		for (const FString& Line : StoryLines)
		{
			Top += U * 1.25f;
			Text(Line, Right, Top, U * 0.85f, Chalk(0.85f), 1.f);
		}
		const double Left = StoryHoldEnd - GetWorld()->GetTimeSeconds();
		if (StoryHoldEnd > 0 && Left > -1)
		{
			Top += U * 1.4f;
			Text(Str(z1::book::Countdown(Left)), Right, Top, U * 2.2f, Left < 60 ? Warn() : Amber(), 1.f, true);
			Top += U * 1.4f;
		}
		Top += U * 2.f;
	}
	if (!GoalTitle.IsEmpty())
	{
		float Y = Top;
		Text(GoalTitle, Right, Y, U * 0.95f, Tape(0.95f), 1.f, true);
		for (const FString& Line : GoalLines)
		{
			Y += U * 1.25f;
			Text(Line, Right, Y, U * 0.85f, Chalk(0.8f), 1.f);
		}
	}
	if (CardLeft > 0.f)
	{
		// fades in over half a second and out over the last second and a half
		const float Alpha = FMath::Clamp(FMath::Min((9.f - CardLeft) * 2.f, CardLeft / 1.5f), 0.f, 1.f);
		CardLeft -= GetWorld()->GetDeltaSeconds();
		const float Y = H * 0.24f;
		Rect(W * 0.3f, Y - U * 0.6f, W * 0.4f, 2.f, Tape(Alpha));
		Text(CardTitle, W / 2, Y, U * 2.4f, Chalk(Alpha), 0.5f, true);
		float Below = Y + U * 3.f;
		for (const FString& Line : CardLines)
		{
			Text(Line, W / 2, Below, U, Chalk(Alpha * 0.9f), 0.5f);
			Below += U * 1.35f;
		}
		Text(CardExtra, W / 2, Below + U * 0.2f, U * 0.85f, Dim(Alpha), 0.5f);
		Rect(W * 0.3f, Below + U * 1.7f, W * 0.4f, 2.f, Tape(Alpha));
	}
}

void AZ1HUD::DrawCompass(float W, float U)
{
	using namespace Z1HudStyle;
	const float Width = FMath::Min(W * 0.44f, U * 36), Left = (W - Width) / 2, Y = U * 3.4f, Span = 150;
	auto At = [&](double Degrees) { return Left + Width / 2 + static_cast<float>(z1::hud::Turn(Model.Compass.Heading, Degrees)) / Span * Width; };
	auto Edge = [&](float X) { return FMath::Clamp(FMath::Min(X - Left, Left + Width - X) / (Width * 0.16f), 0.f, 1.f); };
	Backing(Left - U * 0.5f, U * 1.3f, Width + U, U * 2.4f, 0.35f);
	const TCHAR* const Halves[] = {TEXT("NE"), TEXT("SE"), TEXT("SW"), TEXT("NW")};
	for (int32 I = 0; I < 4; ++I)
	{
		const float X = At(45 + I * 90);
		if (X >= Left && X <= Left + Width) Text(Halves[I], X, Y - U * 1.0f, U * 0.8f, Dim(Edge(X)), 0.5f);
	}
	for (int32 D = 0; D < 360; D += 15)
	{
		if (D % 90 == 0) continue;
		const float X = At(D);
		if (X < Left || X > Left + Width) continue;
		const float Tick = (D % 45 == 0 ? 0.5f : 0.3f) * U;
		Rect(X, Y - Tick, 1.5f, Tick, Chalk(Edge(X) * 0.85f));
	}
	const TCHAR* const Points[] = {TEXT("N"), TEXT("E"), TEXT("S"), TEXT("W")};
	for (int32 I = 0; I < 4; ++I)
	{
		const float X = At(I * 90);
		if (X >= Left && X <= Left + Width) Text(Points[I], X, Y - U * 1.2f, U * 1.25f, Chalk(Edge(X)), 0.5f, true);
	}
	const float Mid = Left + Width / 2, Top = U * 1.5f;
	DrawLine(Mid - U * 0.3f, Top, Mid, Top + U * 0.45f, Chalk(), 2);
	DrawLine(Mid, Top + U * 0.45f, Mid + U * 0.3f, Top, Chalk(), 2);

	const UZ1GameSubsystem* Game = Session();
	if (!StoryMark.IsEmpty() && Game)
	{
		const FVector Me = Game->ViewerGamePos();
		const float X = FMath::Clamp(At(z1::hud::BearingTo(Me.X, Me.Z, StoryMarkX, StoryMarkZ)), Left + Width * 0.03f, Left + Width * 0.97f);
		const float S = U * 0.4f, Mark = Y - U * 0.1f;
		DrawLine(X, Mark - S, X + S, Mark, Tape(), 3); DrawLine(X + S, Mark, X, Mark + S, Tape(), 3);
		DrawLine(X, Mark + S, X - S, Mark, Tape(), 3); DrawLine(X - S, Mark, X, Mark - S, Tape(), 3);
		const float Away = static_cast<float>(FVector2D(StoryMarkX - Me.X, StoryMarkZ - Me.Z).Size());
		Text(FString::Printf(TEXT("%s  %d m"), *StoryMark, FMath::RoundToInt(Away)), X, Y - U * 2.9f, U * 0.8f, Tape(), 0.5f);
	}

	TArray<FVector2D> Used;   // label centre and width, so names don't pile up
	for (auto It = Model.Compass.Marks.rbegin(); It != Model.Compass.Marks.rend(); ++It)
	{
		const z1::hud::CompassMark& M = *It;
		const float Age = static_cast<float>(Model.Compass.Time - M.Born);
		const float Alpha = FMath::Min(1.f, (static_cast<float>(z1::hud::CompassModel::Life(M)) - Age) / 2.f);
		const float X = FMath::Clamp(At(M.Degrees), Left + Width * 0.06f, Left + Width * 0.94f);
		const float S = (0.25f + 0.45f * FMath::Exp(-Age * 5)) * U;
		const FLinearColor Color = M.Strong ? Red(Alpha) : Chalk(Alpha);
		DrawLine(X - S, Y + U * 0.3f, X, Y + U * 0.3f + S, Color, 2.4f);
		DrawLine(X, Y + U * 0.3f + S, X + S, Y + U * 0.3f, Color, 2.4f);
		const FString Name = Str(M.Label + ", " + z1::hud::Roughly(M.Distance));
		const float Size = static_cast<float>(Measure(Name, Font(U * 0.8f)).X);
		bool bClash = false;
		for (const FVector2D& E : Used) if (FMath::Abs(E.X - X) < (E.Y + Size) / 2 + 8) { bClash = true; break; }
		if (bClash) continue;
		Used.Emplace(X, Size);
		Text(Name, X, Y + U * 1.2f, U * 0.8f, Color, 0.5f);
	}
}

void AZ1HUD::DrawNoise(float W, float H, float U)
{
	using namespace Z1HudStyle;
	const float Width = FMath::Min(W * 0.34f, U * 32), Mid = W / 2, Half = Width / 2 - 4;
	const float Base = H - U * 4.8f, Height = U * 1.7f;
	const double Phase = Model.Strip.Time;

	// the meter is only there while you are making noise, and fades away after
	const bool bNoisy = Model.Loud >= 1 || Model.Strip.PulseCount() > 0;
	NoiseShow = FMath::FInterpTo(NoiseShow, bNoisy ? 1.f : 0.f, GetWorld()->GetDeltaSeconds(), bNoisy ? 14.f : 3.f);
	if (NoiseShow > 0.02f)
	{
		const float A0 = NoiseShow;
		const int32 Shown = Model.Loud < 1 ? 0 : FMath::RoundToInt(Model.Loud);
		const FLinearColor LineColor = Shown >= 100 ? Red(A0) : Chalk(0.9f * A0);
		Backing(Mid - Half - U, Base - Height - U * 2.6f, Width + U * 2 - 8, Height * 2 + U * 4.0f, 0.4f * A0);
		Text(FString::Printf(TEXT("Your noise carries %d m"), Shown), Mid, Base - Height - U * 2.2f, U * 1.1f, Shown >= 100 ? Warn(A0) : Chalk(A0), 0.5f, true);
		// metre marks
		for (const int32 M : {10, 50, 150, 400})
		{
			for (const float Side : {-1.f, 1.f})
			{
				const float X = Mid + Side * static_cast<float>(z1::hud::StripPos(M)) * Half;
				Rect(X, Base + Height * 0.75f, 1, 5, Chalk(0.45f * A0));
				Text(FString::Printf(TEXT("%d m"), M), X, Base + Height * 0.75f + 6, U * 0.7f, Dim(0.8f * A0), 0.5f);
			}
		}
		FVector2D Last(Mid - Half, Base);
		for (float X = -Half; X <= Half; X += 3.f)
		{
			const float Uu = FMath::Abs(X) / Half, Amp = Model.Strip.Amplitude(Uu), K = Uu * 145;
			const float Wobble = FMath::Sin(K + 1.7f * FMath::Sin(K * 0.37f)) * 0.62f + FMath::Sin(K * 2.31f + 4) * 0.38f;
			const FVector2D Point(Mid + X, Base + Wobble * FMath::Sin(static_cast<float>(Phase * 26) - Uu * 60) * Amp * Height);
			if (X > -Half) DrawLine(Last.X, Last.Y, Point.X, Point.Y, LineColor, 2.f);
			Last = Point;
		}
	}

	const z1::hud::Threat T = z1::hud::ThreatLevel(AwakeNear, AwakeFar, 0.0);
	const FLinearColor ThreatColor = T.Index == 2 ? Warn() : (T.Index == 1 ? Amber() : Chalk(0.85f));
	const FString Word = FString::Printf(TEXT("%s out there"), UTF8_TO_TCHAR(T.Word));
	const float WordWidth = static_cast<float>(Measure(Word, Font(U)).X);
	Backing(Mid - WordWidth / 2 - U * 0.8f, H - U * 2.5f, WordWidth + U * 1.6f, U * 1.6f, 0.4f);
	Text(Word, Mid, H - U * 2.35f, U, ThreatColor, 0.5f);
	if (You.Stamina < 99)
	{
		const float Full = Width * 0.5f, Y = H - U * 2.9f;
		Rect(Mid - Full / 2, Y, Full, 4, Shade(0.6f));
		Rect(Mid - Full / 2, Y, Full * static_cast<float>(FMath::Clamp(You.Stamina / 100.0, 0.0, 1.0)), 4, You.Stamina < 20 ? Red() : Chalk());
	}
}

void AZ1HUD::DrawLeft(float H, float U)
{
	using namespace Z1HudStyle;
	const std::vector<z1::hud::Vital> Vitals = z1::hud::Vitals(You);
	float Y = H - U * 1.7f - Vitals.size() * U * 1.7f;
	float ChatY = Y - U * 1.6f;
	for (const z1::hud::Vital& V : Vitals)
	{
		const FLinearColor Color = V.Severity == 3 ? Warn() : (V.Severity == 2 ? Amber() : Chalk());
		Text(Str(V.Text), U * 1.7f, Y, U * 1.25f, Color);
		if (V.Value >= 0)
		{
			Rect(U * 8.6f, Y + U * 0.6f, U * 7, 4, Chalk(0.22f));
			Rect(U * 8.6f, Y + U * 0.6f, U * 7 * static_cast<float>(FMath::Clamp(V.Value, 0.0, 1.0)), 4, Color);
		}
		Text(Str(V.Help), U * 16.4f, Y + U * 0.2f, U * 0.85f, Dim());
		Y += U * 1.7f;
	}
	const bool bTyping = Menus.IsValid() && Menus->Current() == EZ1Screen::Chat;
	for (auto It = Model.Chat.rbegin(); It != Model.Chat.rend(); ++It)
	{
		if (!bTyping && Model.Time - It->Born > 14) continue;
		const FString Line = It->From.empty() ? Str(It->Text) : FString::Printf(TEXT("%s  %s"), *Str(It->From), *Str(It->Text));
		Text(Line, U * 1.7f, ChatY, U * 0.9f, It->From.empty() ? Dim() : Chalk());
		ChatY -= U * 1.2f;
	}
}

void AZ1HUD::DrawBelt(float W, float H, float U)
{
	using namespace Z1HudStyle;
	const float Cell = U * 3.8f, Gap = 5.f, Right = W - U * 1.7f, Top = H - U * 1.7f - Cell;
	for (int32 I = 0; I < 6; ++I)
	{
		const float X = Right - (6 - I) * (Cell + Gap) + Gap;
		const bool bHeld = I == Slot, bFull = I < static_cast<int32>(Inventory.size()) && !Inventory[I].Empty();
		Rect(X, Top, Cell, Cell, bHeld ? Srgb(62, 70, 52, 0.85f) : Shade(bFull ? 0.62f : 0.4f));
		const FLinearColor Frame = bHeld ? Tape() : Chalk(bFull ? 0.35f : 0.15f);
		const float Line = bHeld ? 2.5f : 1.f;
		Rect(X, Top, Cell, Line, Frame); Rect(X, Top + Cell - Line, Cell, Line, Frame);
		Rect(X, Top, Line, Cell, Frame); Rect(X + Cell - Line, Top, Line, Cell, Frame);
		Text(FString::FromInt(I + 1), X + U * 0.25f, Top + U * 0.1f, U * 0.72f, bHeld ? Tape() : Dim(bFull ? 1.f : 0.6f));
		if (!bFull) continue;
		const z1::data::ItemRow* Row = z1::hud::FindItem(Inventory[I].Id);
		const float Size = Cell * 0.56f, Ix = X + (Cell - Size) / 2, Iy = Top + Cell * 0.1f;
		for (const z1::hud::Stroke& S : z1::hud::Icon(Inventory[I].Id, Row ? Row->Kind : ""))
			DrawLine(Ix + S.X0 * Size, Iy + S.Y0 * Size, Ix + S.X1 * Size, Iy + S.Y1 * Size, Chalk(bHeld ? 1.f : 0.8f), FMath::Max(1.f, S.Width * Size));
		// the last word of the name is the one that tells things apart: "Pistol", "Beans"
		FString Name = UTF8_TO_TCHAR(Row ? Row->Name : Inventory[I].Id.c_str());
		if (static_cast<float>(Measure(Name, Font(U * 0.68f)).X) > Cell - 6)
		{
			int32 Space = INDEX_NONE;
			if (Name.FindLastChar(TEXT(' '), Space)) Name.RightChopInline(Space + 1);
		}
		Text(Name, X + Cell / 2, Top + Cell - U * 1.05f, U * 0.68f, Chalk(), 0.5f);
		if (Inventory[I].Count > 1) Text(FString::Printf(TEXT("x%d"), Inventory[I].Count), X + Cell - U * 0.25f, Top + U * 0.1f, U * 0.75f, Chalk(), 1.f);
	}
	const z1::data::ItemRow* Held = Item.empty() ? nullptr : z1::hud::FindItem(Item);
	FString Name = Held ? FString(UTF8_TO_TCHAR(Held->Name)) : FString(TEXT("Bare hands"));
	if (Held && bSuppressed) Name += TEXT(", suppressed");
	float Y = Top - U * 1.4f;
	if (Held && std::string(Held->Kind) == "weapon")
	{
		Y -= U * 2.6f;
		if (ReloadLeft > 0) Text(TEXT("Reloading"), Right, Y + U * 2.f, U * 1.28f, Dim(), 1.f);
		else
		{
			Text(FString::FromInt(Reserve), Right, Y + U * 2.f, U * 1.28f, Dim(), 1.f);
			Text(FString::FromInt(Ammo), Right - U * 3.f, Y + U * 0.9f, U * 2.5f, Ammo == 0 ? Warn() : Chalk(), 1.f, true);
		}
		const TSharedPtr<FJsonObject> Gun = Session() ? Session()->Item(FString(UTF8_TO_TCHAR(Item.c_str()))) : nullptr;
		if (Gun.IsValid() && Gun->HasField(TEXT("auto")))
			Text(SingleShot.count(Item) ? TEXT("Single shots") : TEXT("Automatic"), Right, Y - U * 1.4f, U * 0.88f, Dim(), 1.f);
	}
	Text(Name, Right, Y - U * 0.2f, U, Chalk(), 1.f);
}

void AZ1HUD::DrawCentre(float W, float H, float U)
{
	using namespace Z1HudStyle;
	const float Cx = W / 2, Cy = H / 2;
	const bool bGun = !Item.empty() && z1::hud::FindItem(Item) && std::string(z1::hud::FindItem(Item)->Kind) == "weapon";
	if (bDrawCrosshair)
	{
		const APlayerController* PC = GetOwningPlayerController();
		const float Fov = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.f;
		const float PxPerRad = Cx / FMath::Tan(FMath::DegreesToRadians(Fov / 2));
		const float Gap = bGun ? 3.f + Spread * PxPerRad : 6.f;
		if (bGun && !bAim)
		{
			Rect(Cx - Gap - 7, Cy - 1, 7, 2, Chalk(0.85f)); Rect(Cx + Gap, Cy - 1, 7, 2, Chalk(0.85f));
			Rect(Cx - 1, Cy - Gap - 7, 2, 7, Chalk(0.85f)); Rect(Cx - 1, Cy + Gap, 2, 7, Chalk(0.85f));
		}
		Rect(Cx - 1, Cy - 1, 2, 2, Chalk(0.9f));
	}
	if (Model.HitTime >= 0)
	{
		const float Alpha = 1.f - Model.HitTime / 0.35f, In = 6, Out = Model.HitKill ? 18.f : 13.f;
		const FLinearColor C = Model.HitKill || Model.HitHead ? Red(Alpha) : Chalk(Alpha);
		for (const float Sx : {-1.f, 1.f}) for (const float Sy : {-1.f, 1.f}) DrawLine(Cx + Sx * In, Cy + Sy * In, Cx + Sx * Out, Cy + Sy * Out, C, 2.5f);
	}
	for (const auto& Arc : Model.Arcs)
	{
		const float Mid = FMath::DegreesToRadians(static_cast<float>(Arc.first)), Radius = U * 5;
		const FLinearColor C = Red(FMath::Min(1.f, static_cast<float>(Arc.second)));
		for (int32 I = -4; I < 4; ++I)
		{
			const float A = Mid + I * 0.09f, B = Mid + (I + 1) * 0.09f;
			DrawLine(Cx + FMath::Sin(A) * Radius, Cy - FMath::Cos(A) * Radius, Cx + FMath::Sin(B) * Radius, Cy - FMath::Cos(B) * Radius, C, 5);
		}
	}
	const float Y = H * 0.58f;
	if (UseLeft > 0)
	{
		Text(UseText, Cx, Y, U * 1.28f, Chalk(), 0.5f);
		Rect(Cx - U * 5.5f, Y + U * 1.9f, U * 11 * (1.f - UseLeft / FMath::Max(0.1f, UseTotal)), 4, Tape());
		Text(TEXT("Walking off stops it"), Cx, Y + U * 2.4f, U, Dim(), 0.5f);
	}
	else if (!PromptText.IsEmpty())
	{
		const z1::hud::PromptParts Parts = z1::hud::SplitPrompt(TCHAR_TO_UTF8(*PromptText));
		const FString Words = UTF8_TO_TCHAR(Parts.Text.c_str());
		if (Parts.Cap)
		{
			const float Size = static_cast<float>(Measure(Words, Font(U * 1.28f)).X);
			const float CapWidth = U * 1.6f;
			Rect(Cx - Size / 2 - CapWidth - 8, Y, CapWidth, U * 1.5f, Chalk());
			Text(TEXT("E"), Cx - Size / 2 - CapWidth / 2 - 8, Y + U * 0.15f, U, Shade(1.f), 0.5f);
		}
		Text(Words, Cx, Y, U * 1.28f, Chalk(), 0.5f);
		if (PromptHold > 0) Rect(Cx - U * 5.5f, Y + U * 1.9f, U * 11 * FMath::Min(1.f, PromptHold), 4, Tape());
	}
	else if (WindowHint == 2)
	{
		Text(TEXT("Jump to climb out"), Cx, Y, U * 1.28f, Chalk(), 0.5f);
		Text(TEXT("Crouch first to hang and drop: less hurt, less noise"), Cx, Y + U * 1.9f, U, Dim(), 0.5f);
	}
	else if (WindowHint == 1) Text(TEXT("Break the glass to get out this way"), Cx, Y, U * 1.28f, Chalk(), 0.5f);
}
