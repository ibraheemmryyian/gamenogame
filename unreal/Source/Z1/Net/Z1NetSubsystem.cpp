#include "Net/Z1NetSubsystem.h"
#include "Z1.h"
#include "Dom/JsonObject.h"
#include "IWebSocket.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "WebSocketsModule.h"

void UZ1NetSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FModuleManager::Get().LoadModuleChecked<FWebSocketsModule>(TEXT("WebSockets"));
	FParse::Value(FCommandLine::Get(), TEXT("server="), Url);
	FParse::Value(FCommandLine::Get(), TEXT("name="), PlayerName);
	FParse::Value(FCommandLine::Get(), TEXT("password="), Password);
}

void UZ1NetSubsystem::Deinitialize()
{
	Close();
	Super::Deinitialize();
}

void UZ1NetSubsystem::Connect(const FString& InUrl, const FString& InName, const FString& InPassword)
{
	if (!InUrl.IsEmpty()) Url = InUrl;
	if (!InName.IsEmpty()) PlayerName = InName;
	if (!InPassword.IsEmpty()) Password = InPassword;
	Close();
	bWanted = true;
	Attempt = 0;
	Dial();
}

void UZ1NetSubsystem::Close()
{
	bWanted = false;
	if (Retry.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(Retry); Retry.Reset(); }
	Drop();
}

void UZ1NetSubsystem::Drop()
{
	bJoined = false;
	Incoming.Reset();
	if (!Socket.IsValid()) return;
	Socket->OnConnected().RemoveAll(this);
	Socket->OnConnectionError().RemoveAll(this);
	Socket->OnClosed().RemoveAll(this);
	Socket->OnMessage().RemoveAll(this);
	Socket->OnRawMessage().RemoveAll(this);
	Socket->Close();
	Socket.Reset();
}

void UZ1NetSubsystem::Dial()
{
	Drop();
	OnStatus.Broadcast(TEXT("connecting"), Url);
	Socket = FWebSocketsModule::Get().CreateWebSocket(Url, FString());
	Socket->OnConnected().AddUObject(this, &UZ1NetSubsystem::HandleConnected);
	Socket->OnConnectionError().AddUObject(this, &UZ1NetSubsystem::HandleError);
	Socket->OnClosed().AddUObject(this, &UZ1NetSubsystem::HandleClosed);
	Socket->OnMessage().AddUObject(this, &UZ1NetSubsystem::HandleText);
	Socket->OnRawMessage().AddUObject(this, &UZ1NetSubsystem::HandleRaw);
	Socket->Connect();
}

void UZ1NetSubsystem::HandleConnected()
{
	const TSharedRef<FJsonObject> Join = MakeShared<FJsonObject>();
	Join->SetStringField(TEXT("t"), TEXT("join"));
	Join->SetStringField(TEXT("name"), PlayerName);
	const FString Token = LoadToken();
	if (!Token.IsEmpty()) Join->SetStringField(TEXT("token"), Token);
	if (!Password.IsEmpty()) Join->SetStringField(TEXT("password"), Password);
	SendObject(Join);
}

void UZ1NetSubsystem::HandleError(const FString& Error)
{
	Lost(-1, Error);
}

void UZ1NetSubsystem::HandleClosed(int32 Code, const FString& Reason, bool bClean)
{
	Lost(Code, Reason);
}

void UZ1NetSubsystem::Lost(int32 Code, const FString& Reason)
{
	bJoined = false;
	if (!bWanted) return;
	// the server said no for a reason that retrying won't fix
	if (Code == 4003 || Code == 4004 || Code == 4005)
	{
		bWanted = false;
		OnStatus.Broadcast(TEXT("refused"), Reason);
		return;
	}
	const float Delay = FMath::Min(8.0f, 0.7f * FMath::Pow(2.0f, static_cast<float>(FMath::Min(Attempt, 6))));
	++Attempt;
	OnStatus.Broadcast(TEXT("lost"), Reason);
	if (Retry.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(Retry);
	Retry = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		Retry.Reset();
		if (bWanted) Dial();
		return false;
	}), Delay);
}

bool UZ1NetSubsystem::SendObject(const TSharedRef<FJsonObject>& Object)
{
	if (!Socket.IsValid() || !Socket->IsConnected()) return false;
	FString Out;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
	FJsonSerializer::Serialize(Object, Writer);
	Socket->Send(Out);
	return true;
}

bool UZ1NetSubsystem::Send(const FString& Type, const TSharedPtr<FJsonObject>& Body)
{
	if (!bJoined) return false;
	const TSharedRef<FJsonObject> Message = MakeShared<FJsonObject>();
	if (Body.IsValid()) Message->Values = Body->Values;
	Message->SetStringField(TEXT("t"), Type);
	return SendObject(Message);
}

void UZ1NetSubsystem::HandleText(const FString& Text)
{
	TSharedPtr<FJsonObject> Message;
	FString Type;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Message) || !Message.IsValid() || !Message->TryGetStringField(TEXT("t"), Type))
	{
		UE_LOG(LogZ1, Warning, TEXT("bad JSON from the server: %s"), *Text.Left(200));
		return;
	}
	if (Type == TEXT("welcome"))
	{
		bJoined = true;
		Attempt = 0;
		FString Token;
		if (Message->TryGetStringField(TEXT("token"), Token)) SaveToken(Token);
		OnStatus.Broadcast(TEXT("joined"), Url);
	}
	OnJson.Broadcast(Type, Message);
}

void UZ1NetSubsystem::HandleRaw(const void* Data, SIZE_T Size, SIZE_T BytesRemaining)
{
	// this fires for text frames too; those are handled by HandleText
	Incoming.Append(static_cast<const uint8*>(Data), static_cast<int32>(Size));
	if (BytesRemaining > 0) return;
	const uint8* Bytes = Incoming.GetData();
	const size_t Len = static_cast<size_t>(Incoming.Num());
	if (Len > 0 && Bytes[0] == z1::BIN_ZOMBIES)
	{
		z1::ZombieSnapshot Snap;
		if (z1::DecodeZombies(Bytes, Len, Snap)) OnZombies.Broadcast(Snap);
	}
	else if (Len > 0 && Bytes[0] == z1::BIN_ACTORS)
	{
		z1::ActorSnapshot Snap;
		if (z1::DecodeActors(Bytes, Len, Snap)) OnActors.Broadcast(Snap);
	}
	else if (Len > 0 && Bytes[0] == z1::BIN_SWARM)
	{
		z1::SwarmFrame Frame;
		if (z1::DecodeSwarm(Bytes, Len, Frame)) OnSwarm.Broadcast(Frame);
	}
	Incoming.Reset();
}

// tokens are kept per server host and name, so one server's token is never sent to another
FString UZ1NetSubsystem::TokenKey() const
{
	FString Host = Url;
	int32 At = Host.Find(TEXT("://"));
	if (At != INDEX_NONE) Host.RightChopInline(At + 3);
	if (Host.FindChar(TEXT('/'), At)) Host.LeftInline(At);
	return Host + TEXT("|") + PlayerName;
}

FString UZ1NetSubsystem::LoadToken() const
{
	FString Text, Token;
	TSharedPtr<FJsonObject> All;
	if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectSavedDir() / TEXT("z1_tokens.json")))
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), All) && All.IsValid())
	{
		All->TryGetStringField(TokenKey(), Token);
	}
	return Token;
}

void UZ1NetSubsystem::SaveToken(const FString& Token) const
{
	const FString File = FPaths::ProjectSavedDir() / TEXT("z1_tokens.json");
	FString Text;
	TSharedPtr<FJsonObject> All;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), All) || !All.IsValid())
	{
		All = MakeShared<FJsonObject>();
	}
	All->SetStringField(TokenKey(), Token);
	FString Out;
	FJsonSerializer::Serialize(All.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
	FFileHelper::SaveStringToFile(Out, *File);
}
