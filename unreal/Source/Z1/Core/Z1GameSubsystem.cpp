#include "Core/Z1GameSubsystem.h"
#include "Z1.h"
#include "Core/Z1Coords.h"
#include "Core/Z1ModuleActor.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Net/Z1NetSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

void UZ1GameSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UZ1NetSubsystem>();
	You = MakeShared<FJsonObject>();
	Net()->OnJson.AddUObject(this, &UZ1GameSubsystem::HandleJson);

	const FString DataDir = FPaths::ProjectContentDir() / TEXT("Data");
	FString Error;
	bWorldLoaded = Z1WorldLoader::Load(DataDir / TEXT("world"), RulesWorld, WorldData, Error);
	if (!bWorldLoaded) UE_LOG(LogZ1, Error, TEXT("%s"), *Error);

	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(DataDir / TEXT("shared.json")))
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Tables) || !Tables.IsValid())
	{
		UE_LOG(LogZ1, Error, TEXT("shared.json is missing in %s. Run: node tools/unreal-export.mjs"), *DataDir);
		Tables = MakeShared<FJsonObject>();
	}
}

UZ1GameSubsystem* UZ1GameSubsystem::Get(const UObject* Context)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(Context, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
	return Instance ? Instance->GetSubsystem<UZ1GameSubsystem>() : nullptr;
}

UZ1NetSubsystem* UZ1GameSubsystem::Net() const
{
	return GetGameInstance()->GetSubsystem<UZ1NetSubsystem>();
}

TSharedPtr<FJsonObject> UZ1GameSubsystem::Item(const FString& Id) const
{
	const TSharedPtr<FJsonObject>* Items = nullptr;
	const TSharedPtr<FJsonObject>* List = nullptr;
	const TSharedPtr<FJsonObject>* One = nullptr;
	if (Tables->TryGetObjectField(TEXT("items"), Items) && (*Items)->TryGetObjectField(TEXT("ITEMS"), List) && (*List)->TryGetObjectField(Id, One)) return *One;
	return nullptr;
}

FString UZ1GameSubsystem::HeldItem(uint8 Held) const
{
	const TArray<TSharedPtr<FJsonValue>>* Order = nullptr;
	if (Held == 0 || !Tables->TryGetArrayField(TEXT("itemOrder"), Order) || Held > Order->Num()) return FString();
	return (*Order)[Held - 1]->AsString();
}

bool UZ1GameSubsystem::Send(const FString& Type, const TSharedPtr<FJsonObject>& Body)
{
	const bool bSent = Net()->Send(Type, Body);
	if (bSent && Type != TEXT("state")) OnSent.Broadcast(Type, Body);
	return bSent;
}

void UZ1GameSubsystem::SetEdge(int32 Node, int32 Dir, uint8 Kind)
{
	if (!bWorldLoaded) return;
	RulesWorld.SetEdge(Node, Dir, Kind);
	OnEdgeChanged.Broadcast(Node, Dir);
}

void UZ1GameSubsystem::Merge(const TSharedPtr<FJsonObject>& Into, const TSharedPtr<FJsonObject>& From)
{
	// "*Pair.Key" works whether the key is an FString (5.7 and older) or a shared string (5.8)
	for (const auto& Pair : From->Values) Into->SetField(FString(*Pair.Key), Pair.Value);
}

void UZ1GameSubsystem::HandleJson(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	double Value = 0;
	const TSharedPtr<FJsonObject>* Object = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;

	auto ReadTime = [this, &Message, &Value]()
	{
		if (Message->TryGetNumberField(TEXT("hour"), Value)) Hour = Value;
		if (Message->TryGetNumberField(TEXT("day"), Value)) Day = static_cast<int32>(Value);
		if (Message->TryGetNumberField(TEXT("time"), Value)) ServerTime = Value;
	};

	if (Type == TEXT("welcome"))
	{
		Welcome = Message;
		if (Message->TryGetNumberField(TEXT("id"), Value)) MyId = static_cast<int32>(Value);
		You = MakeShared<FJsonObject>();
		if (Message->TryGetObjectField(TEXT("you"), Object)) Merge(You, *Object);
		ReadTime();
		if (bWorldLoaded)
		{
			if (Message->TryGetNumberField(TEXT("seed"), Value) && static_cast<uint32>(Value) != RulesWorld.Seed)
			{
				UE_LOG(LogZ1, Error, TEXT("Server world seed %u differs from the exported world %u: run node tools/unreal-export.mjs %u"),
					static_cast<uint32>(Value), RulesWorld.Seed, static_cast<uint32>(Value));
			}
			RulesWorld.Reset();
			if (Message->TryGetArrayField(TEXT("doors"), List))
			{
				for (const TSharedPtr<FJsonValue>& Door : *List)
				{
					const TArray<TSharedPtr<FJsonValue>>& D = Door->AsArray();
					if (D.Num() == 3) RulesWorld.SetEdge(static_cast<int32>(D[0]->AsNumber()), static_cast<int32>(D[1]->AsNumber()), static_cast<uint8>(D[2]->AsNumber()));
				}
			}
			if (Message->TryGetArrayField(TEXT("felled"), List))
			{
				for (const TSharedPtr<FJsonValue>& Id : *List) RulesWorld.FellTree(static_cast<int32>(Id->AsNumber()));
			}
		}
		Cards.Reset();
		if (Message->TryGetArrayField(TEXT("actors"), List))
		{
			for (const TSharedPtr<FJsonValue>& Actor : *List)
			{
				const TSharedPtr<FJsonObject> Card = Actor->AsObject();
				if (Card.IsValid() && Card->TryGetNumberField(TEXT("id"), Value)) Cards.Add(static_cast<int32>(Value), Card);
			}
		}
		OnWorldReset.Broadcast();
		OnJoined.Broadcast();
		OnYouChanged.Broadcast();
		OnTimeChanged.Broadcast();
	}
	else if (Type == TEXT("you"))
	{
		Merge(You, Message);
		OnYouChanged.Broadcast();
	}
	else if (Type == TEXT("spawned"))
	{
		if (Message->TryGetObjectField(TEXT("you"), Object)) Merge(You, *Object);
		OnYouChanged.Broadcast();
	}
	else if (Type == TEXT("time"))
	{
		ReadTime();
		OnTimeChanged.Broadcast();
	}
	else if (Type == TEXT("edge"))
	{
		double Node = 0, Dir = 0, Kind = 0;
		if (Message->TryGetNumberField(TEXT("node"), Node) && Message->TryGetNumberField(TEXT("dir"), Dir) && Message->TryGetNumberField(TEXT("kind"), Kind))
		{
			SetEdge(static_cast<int32>(Node), static_cast<int32>(Dir), static_cast<uint8>(Kind));
		}
	}
	else if (Type == TEXT("felled"))
	{
		if (Message->TryGetNumberField(TEXT("id"), Value) && bWorldLoaded && RulesWorld.FellTree(static_cast<int32>(Value))) OnTreeFelled.Broadcast(static_cast<int32>(Value));
	}
	else if (Type == TEXT("actor"))
	{
		if (Message->TryGetNumberField(TEXT("id"), Value)) Cards.Add(static_cast<int32>(Value), Message);
	}
	else if (Type == TEXT("actorGone"))
	{
		if (Message->TryGetNumberField(TEXT("id"), Value)) Cards.Remove(static_cast<int32>(Value));
	}
	else if (Type == TEXT("toast"))
	{
		FString Text, Tone;
		Message->TryGetStringField(TEXT("text"), Text);
		Message->TryGetStringField(TEXT("tone"), Tone);
		OnToast.Broadcast(Text, Tone);
	}
	OnMessage.Broadcast(Type, Message);
}

FVector UZ1GameSubsystem::ViewerGamePos() const
{
	if (ViewerOverride.IsSet()) return ViewerOverride.GetValue();
	if (LocalPlayer.IsValid()) return LocalPlayer->GetGamePos();
	UWorld* World = GetGameInstance()->GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (Controller && Controller->PlayerCameraManager) return Z1Coords::ToGame(Controller->PlayerCameraManager->GetCameraLocation());
	return FVector::ZeroVector;
}

void UZ1GameSubsystem::RegisterModule(AZ1ModuleActor* Module)
{
	Modules.Add(Module);
}

bool UZ1GameSubsystem::Interact(bool bPressed)
{
	for (const TWeakObjectPtr<AZ1ModuleActor>& Module : Modules)
	{
		if (Module.IsValid() && Module->HandleInteract(bPressed)) return true;
	}
	return false;
}

bool UZ1GameSubsystem::Melee(const FString& ItemId)
{
	for (const TWeakObjectPtr<AZ1ModuleActor>& Module : Modules)
	{
		if (Module.IsValid() && Module->HandleMelee(ItemId)) return true;
	}
	return false;
}

bool UZ1GameSubsystem::Prompt(FZ1Prompt& Out) const
{
	for (const TWeakObjectPtr<AZ1ModuleActor>& Module : Modules)
	{
		if (Module.IsValid() && Module->GetPrompt(Out)) return true;
	}
	return false;
}
