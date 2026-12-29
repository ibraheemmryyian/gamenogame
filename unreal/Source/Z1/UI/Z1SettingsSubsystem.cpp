#include "UI/Z1SettingsSubsystem.h"
#include "Rules/Z1HudData.gen.h"

#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

namespace
{
	const TCHAR* const Z1SettingsSection = TEXT("Z1.Settings");
	const TCHAR* const Z1KeysSection = TEXT("Z1.Keys");

	struct FZ1CodeName { const char* Code; const TCHAR* Key; };
	const FZ1CodeName Z1CodeNames[] = {
		{"ShiftLeft", TEXT("LeftShift")}, {"ShiftRight", TEXT("RightShift")}, {"ControlLeft", TEXT("LeftControl")}, {"AltLeft", TEXT("LeftAlt")},
		{"Space", TEXT("SpaceBar")}, {"Tab", TEXT("Tab")}, {"Enter", TEXT("Enter")}, {"Delete", TEXT("Delete")}, {"Escape", TEXT("Escape")},
		{"Backspace", TEXT("BackSpace")}, {"Digit0", TEXT("Zero")}, {"Digit1", TEXT("One")}, {"Digit2", TEXT("Two")}, {"Digit3", TEXT("Three")},
		{"Digit4", TEXT("Four")}, {"Digit5", TEXT("Five")}, {"Digit6", TEXT("Six")}, {"Digit7", TEXT("Seven")}, {"Digit8", TEXT("Eight")}, {"Digit9", TEXT("Nine")},
	};

	void Z1Console(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name)) Variable->Set(Value, ECVF_SetByGameSetting);
	}
}

FKey UZ1SettingsSubsystem::CodeToKey(const std::string& Code)
{
	if (Code.empty()) return EKeys::Invalid;
	for (const FZ1CodeName& N : Z1CodeNames) if (Code == N.Code) return FKey(FName(N.Key));
	if (Code.rfind("Key", 0) == 0 && Code.size() == 4) return FKey(FName(UTF8_TO_TCHAR(Code.substr(3).c_str())));
	return FKey(FName(UTF8_TO_TCHAR(Code.c_str())));
}

std::string UZ1SettingsSubsystem::KeyToCode(const FKey& Key)
{
	const FString Name = Key.GetFName().ToString();
	for (const FZ1CodeName& N : Z1CodeNames) if (Name == N.Key) return N.Code;
	if (Name.Len() == 1 && FChar::IsAlpha(Name[0])) return std::string("Key") + TCHAR_TO_UTF8(*Name.ToUpper());
	return std::string(TCHAR_TO_UTF8(*Name));
}

void UZ1SettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FString Version;
	const bool bLighterSaved = GConfig->GetString(Z1SettingsSection, TEXT("picture_version"), Version, GGameUserSettingsIni);
	// the preset first, so single values saved after it win
	TArray<FString> Keys;
	Keys.Add(TEXT("quality"));
	for (const auto& Pair : Store.All()) if (Pair.first != "quality") Keys.Add(UTF8_TO_TCHAR(Pair.first.c_str()));
	for (const FString& Key : Keys)
	{
		FString Saved;
		if (!GConfig->GetString(Z1SettingsSection, *Key, Saved, GGameUserSettingsIni)) continue;
		// files saved before the lighter defaults hold the old, heavy values: leave those two behind
		if (!bLighterSaved && (Key == TEXT("render_scale") || Key == TEXT("shadows"))) continue;
		const std::string Id = TCHAR_TO_UTF8(*Key);
		if (z1::settings::Default(Id).IsText) Store.Set(Id, z1::settings::Value(std::string(TCHAR_TO_UTF8(*Saved))));
		else Store.Set(Id, z1::settings::Value(FCString::Atod(*Saved)));
	}
	for (const z1::data::KeyRow& Row : z1::data::Keys)
	{
		FString Code;
		if (GConfig->GetString(Z1KeysSection, UTF8_TO_TCHAR(Row.Action), Code, GGameUserSettingsIni) && !Code.IsEmpty())
		{
			Store.Rebind(Row.Action, TCHAR_TO_UTF8(*Code));
		}
	}
	if (!Store.Changed().empty()) ApplyKeys();
}

// The folders bind the action names in Config/DefaultInput.ini. Move the keyboard key of each to the player's
// choice; gamepad and mouse mappings stay.
void UZ1SettingsSubsystem::ApplyKeys() const
{
	struct FNamed { const char* Id; const TCHAR* Action; const TCHAR* Axis; float Scale; };
	static const FNamed Names[] = {
		{"forward", TEXT("Forward"), TEXT("MoveForward"), 1.f}, {"back", TEXT("Back"), TEXT("MoveForward"), -1.f},
		{"left", TEXT("Left"), TEXT("MoveRight"), -1.f}, {"right", TEXT("Right"), TEXT("MoveRight"), 1.f},
		{"sprint", TEXT("Sprint"), nullptr, 0.f}, {"crouch", TEXT("Crouch"), nullptr, 0.f}, {"jump", TEXT("Jump"), nullptr, 0.f},
		{"interact", TEXT("Interact"), nullptr, 0.f}, {"reload", TEXT("Reload"), nullptr, 0.f}, {"light", TEXT("Light"), nullptr, 0.f},
		{"mode", TEXT("FireMode"), nullptr, 0.f}, {"hands", TEXT("Hands"), nullptr, 0.f}, {"shoulder", TEXT("Shoulder"), nullptr, 0.f},
		{"view", TEXT("View"), nullptr, 0.f}, {"pack", TEXT("Pack"), nullptr, 0.f}, {"build", TEXT("Build"), nullptr, 0.f},
		{"map", TEXT("Map"), nullptr, 0.f}, {"journal", TEXT("Journal"), nullptr, 0.f}, {"drop", TEXT("Drop"), nullptr, 0.f},
		{"chat", TEXT("Chat"), nullptr, 0.f}, {"demolish", TEXT("Demolish"), nullptr, 0.f},
		{"shove", TEXT("Shove"), nullptr, 0.f}, {"mark", TEXT("Mark"), nullptr, 0.f},
		{"fire", TEXT("Fire"), nullptr, 0.f}, {"aim", TEXT("Aim"), nullptr, 0.f},
		{"slot1", TEXT("Slot1"), nullptr, 0.f}, {"slot2", TEXT("Slot2"), nullptr, 0.f}, {"slot3", TEXT("Slot3"), nullptr, 0.f},
		{"slot4", TEXT("Slot4"), nullptr, 0.f}, {"slot5", TEXT("Slot5"), nullptr, 0.f}, {"slot6", TEXT("Slot6"), nullptr, 0.f},
	};
	UInputSettings* Input = UInputSettings::GetInputSettings();
	if (!Input) return;
	auto Keyboard = [](const FKey& Key) { return !Key.IsGamepadKey() && !Key.IsMouseButton(); };
	for (const FNamed& N : Names)
	{
		const FKey Key = KeyFor(UTF8_TO_TCHAR(N.Id));
		TArray<FInputActionKeyMapping> Actions;
		Input->GetActionMappingByName(N.Action, Actions);
		for (const FInputActionKeyMapping& Old : Actions) if (Keyboard(Old.Key)) Input->RemoveActionMapping(Old, false);
		if (Key.IsValid()) Input->AddActionMapping(FInputActionKeyMapping(N.Action, Key), false);
		if (!N.Axis) continue;
		TArray<FInputAxisKeyMapping> Axes;
		Input->GetAxisMappingByName(N.Axis, Axes);
		for (const FInputAxisKeyMapping& Old : Axes) if (Keyboard(Old.Key) && Old.Scale == N.Scale) Input->RemoveAxisMapping(Old, false);
		if (Key.IsValid()) Input->AddAxisMapping(FInputAxisKeyMapping(N.Axis, Key, N.Scale), false);
	}
	Input->ForceRebuildKeymaps();
}

void UZ1SettingsSubsystem::Save() const
{
	for (const auto& Pair : Store.All())
	{
		const FString Value = Pair.second.IsText ? FString(UTF8_TO_TCHAR(Pair.second.Text.c_str())) : FString::SanitizeFloat(Pair.second.Number);
		GConfig->SetString(Z1SettingsSection, UTF8_TO_TCHAR(Pair.first.c_str()), *Value, GGameUserSettingsIni);
	}
	for (const z1::data::KeyRow& Row : z1::data::Keys)
	{
		GConfig->SetString(Z1KeysSection, UTF8_TO_TCHAR(Row.Action), UTF8_TO_TCHAR(Store.KeyFor(Row.Action).c_str()), GGameUserSettingsIni);
	}
	GConfig->SetString(Z1SettingsSection, TEXT("picture_version"), TEXT("2"), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UZ1SettingsSubsystem::Set(const FString& Key, const z1::settings::Value& V)
{
	const std::vector<std::string> Changed = Store.Set(TCHAR_TO_UTF8(*Key), V);
	if (Changed.empty()) return;
	if (Key == TEXT("window")) bWindowChosen = true;
	Apply();
	Save();
	for (const std::string& Name : Changed) OnChanged.Broadcast(UTF8_TO_TCHAR(Name.c_str()));
}

void UZ1SettingsSubsystem::ResetAll()
{
	Store.ResetAll();
	ApplyKeys();
	Apply();
	Save();
	OnChanged.Broadcast(TEXT("all"));
}

void UZ1SettingsSubsystem::ResetKeys()
{
	Store.ResetKeys();
	ApplyKeys();
	Save();
	OnChanged.Broadcast(TEXT("keys"));
}

FString UZ1SettingsSubsystem::Rebind(const FString& Action, const FKey& Key)
{
	const std::string Lost = Store.Rebind(TCHAR_TO_UTF8(*Action), KeyToCode(Key));
	ApplyKeys();
	Save();
	OnChanged.Broadcast(TEXT("keys"));
	return UTF8_TO_TCHAR(Lost.c_str());
}

FKey UZ1SettingsSubsystem::KeyFor(const FString& Action) const
{
	return CodeToKey(Store.KeyFor(TCHAR_TO_UTF8(*Action)));
}

void UZ1SettingsSubsystem::Apply() const
{
	// window settings only in a real game: in the editor they would resize the editor's own window
	UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (User && !GIsEditor)
	{
		User->SetVSyncEnabled(Store.Flag("vsync"));
		User->SetFrameRateLimit(static_cast<float>(Store.Number("fps_cap")));
		// -windowed -resx=... on the command line stands until a window mode is picked in the menu
		int32 Ignored = 0;
		const TCHAR* Line = FCommandLine::Get();
		const bool bFromLine = FParse::Param(Line, TEXT("windowed")) || FParse::Param(Line, TEXT("fullscreen")) || FParse::Value(Line, TEXT("resx="), Ignored);
		if (bFromLine && !bWindowChosen)
		{
			User->ApplyNonResolutionSettings();
		}
		else
		{
			const std::string& Mode = Store.Text("window");
			User->SetFullscreenMode(Mode == "windowed" ? EWindowMode::Windowed : (Mode == "borderless" ? EWindowMode::WindowedFullscreen : EWindowMode::Fullscreen));
			// the engine's own default is 1280x720: a full screen should be the size of the screen
			if (Mode != "windowed") User->SetScreenResolution(User->GetDesktopResolution());
			User->ApplySettings(false);
		}
	}
	const std::string& Shadows = Store.Text("shadows");
	Z1Console(TEXT("r.ScreenPercentage"), static_cast<float>(Store.Number("render_scale") * 100.0));
	Z1Console(TEXT("sg.ShadowQuality"), Shadows == "high" ? 3.f : (Shadows == "medium" ? 2.f : (Shadows == "low" ? 1.f : 0.f)));
	Z1Console(TEXT("r.AmbientOcclusionLevels"), Store.Flag("ssao") ? -1.f : 0.f);
	Z1Console(TEXT("r.BloomQuality"), Store.Flag("glow") ? 5.f : 0.f);
	Z1Console(TEXT("r.MotionBlurQuality"), Store.Flag("motion_blur") ? 3.f : 0.f);
	// 0 none, 1 FXAA, 4 TSR
	Z1Console(TEXT("r.AntiAliasingMethod"), Store.Number("msaa") > 0 ? 4.f : (Store.Flag("fxaa") ? 1.f : 0.f));
	Z1Console(TEXT("r.ViewDistanceScale"), static_cast<float>(Store.Number("view_distance")));
	if (GEngine) GEngine->DisplayGamma = static_cast<float>(2.2 * Store.Number("brightness"));
}
