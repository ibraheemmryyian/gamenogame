// The WebSocket link to the game server: the same messages as client/src/net.js (docs/plans/2026-12-25-contracts.md).
// Binary snapshots are delivered here. JSON messages: listen to UZ1GameSubsystem::OnMessage instead, which runs
// after the session state and the map have been updated.
#pragma once
#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Z1Protocol.h"
#include "Z1NetSubsystem.generated.h"

class FJsonObject;
class IWebSocket;

DECLARE_MULTICAST_DELEGATE_TwoParams(FZ1OnNetStatus, const FString& /*State: connecting, joined, lost, refused*/, const FString& /*Detail*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FZ1OnNetJson, const FString& /*Type*/, const TSharedPtr<FJsonObject>& /*Message*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FZ1OnZombies, const z1::ZombieSnapshot&);
DECLARE_MULTICAST_DELEGATE_OneParam(FZ1OnActors, const z1::ActorSnapshot&);
DECLARE_MULTICAST_DELEGATE_OneParam(FZ1OnSwarm, const z1::SwarmFrame&);

UCLASS()
class Z1_API UZ1NetSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** empty arguments keep the current values (from the command line: -server= -name= -password=) */
	void Connect(const FString& InUrl = FString(), const FString& InName = FString(), const FString& InPassword = FString());
	void Close();
	/** false when not joined. Body may be null; "t" is added. */
	bool Send(const FString& Type, const TSharedPtr<FJsonObject>& Body = nullptr);
	bool IsJoined() const { return bJoined; }

	FZ1OnNetStatus OnStatus;
	FZ1OnNetJson OnJson;
	FZ1OnZombies OnZombies;
	FZ1OnActors OnActors;
	FZ1OnSwarm OnSwarm;

	FString Url = TEXT("ws://localhost:3000/ws");
	FString PlayerName = TEXT("Survivor");
	FString Password;

private:
	void Dial();
	void Drop();
	void HandleConnected();
	void HandleError(const FString& Error);
	void HandleClosed(int32 Code, const FString& Reason, bool bClean);
	void HandleText(const FString& Text);
	void HandleRaw(const void* Data, SIZE_T Size, SIZE_T BytesRemaining);
	void Lost(int32 Code, const FString& Reason);
	bool SendObject(const TSharedRef<FJsonObject>& Object);
	FString TokenKey() const;
	FString LoadToken() const;
	void SaveToken(const FString& Token) const;

	TSharedPtr<IWebSocket> Socket;
	TArray<uint8> Incoming;
	FTSTicker::FDelegateHandle Retry;
	bool bJoined = false;
	bool bWanted = false;
	int32 Attempt = 0;
};
