// Joining a server: the "Servers" button on the title and pause screens, the server screen (address, saved,
// public list, password), and the password prompt when a server says no. Rules/Z1Servers.h has the rules.
#pragma once

#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Rules/Z1Servers.h"
#include <map>
#include <string>
#include <vector>
#include "Z1OnlineModule.generated.h"

class SEditableTextBox;
class SVerticalBox;
class SZ1Panel;
class SWidget;

UCLASS()
class AZ1OnlineModule : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	virtual int32 GetModuleOrder() const override { return 85; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	void Show(const FString& Note = FString());
	void Hide();

private:
	void HandleStatus(const FString& State, const FString& Detail);
	void ShowButton(bool bShow);
	void FetchHere();
	void Refresh();
	void Find();
	void Join(const z1::servers::Address& Where);
	void Check(const std::string& Origin);
	void FetchList(const std::string& Registry);
	TSharedRef<SWidget> ServerRow(const std::string& Origin, const std::string& Name);
	void LoadSaved();
	void Keep() const;
	FString CurrentName() const;

	z1::servers::Favourites Saved;
	std::map<std::string, z1::servers::Info> Known;   // by origin
	std::vector<std::string> Public;                  // origins on the public list
	std::string Found, ListNote;
	FString NameText, AddressText, PasswordText, NoteText, PendingRefusal, HereLine;
	TSharedPtr<SZ1Panel> Panel;
	TSharedPtr<SWidget> ServersButton;
	TSharedPtr<SVerticalBox> Lists;
	TSharedPtr<SEditableTextBox> PasswordBox;
	bool bWired = false;
};
