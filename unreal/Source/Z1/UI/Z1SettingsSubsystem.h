// Player settings: kept in GameUserSettings.ini, applied to the window and the renderer.
// The rest of the game reads GetStore() and listens to OnChanged.
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Rules/Z1Prefs.h"
#include "Z1SettingsSubsystem.generated.h"

UCLASS()
class UZ1SettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	const z1::settings::Store& GetStore() const { return Store; }
	void Set(const FString& Key, const z1::settings::Value& V);
	void ResetAll();
	void ResetKeys();
	// put an action on a key; returns the action that lost it, or empty
	FString Rebind(const FString& Action, const FKey& Key);
	FKey KeyFor(const FString& Action) const;
	void Apply() const;

	TMulticastDelegate<void(const FString&)> OnChanged;

	static FKey CodeToKey(const std::string& Code);
	static std::string KeyToCode(const FKey& Key);

private:
	void Save() const;
	void ApplyKeys() const;
	z1::settings::Store Store;
	bool bWindowChosen = false;  // picked in the menu this run, so it beats the command line
};
