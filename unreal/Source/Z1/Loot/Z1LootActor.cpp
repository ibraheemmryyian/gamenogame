#include "Loot/Z1LootActor.h"
#include "Art/Z1ModelArt.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "Engine/StaticMesh.h"
#include "Loot/Z1PackWidget.h"
#include "Loot/Rules/Z1LootRules.h"
#include "Building/Z1BuildingActor.h"
#include "Core/Z1Art.h"
#include "Core/Z1Shapes.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"

using namespace Z1Build;

namespace
{
	AZ1BuildingActor* Builder(UWorld* World)
	{
		if (!World) return nullptr;
		for (TActorIterator<AZ1BuildingActor> It(World); It; ++It) return *It;
		return nullptr;
	}

	z1::loot::Inventory ReadInventory(const TArray<TSharedPtr<FJsonValue>>& List)
	{
		z1::loot::Inventory Inv(List.Num());
		for (int32 I = 0; I < List.Num(); I++)
		{
			const TArray<TSharedPtr<FJsonValue>>* Stack = nullptr;
			if (!List[I].IsValid() || List[I]->Type != EJson::Array || !List[I]->TryGetArray(Stack) || Stack->Num() < 2) continue;
			z1::loot::Stack& S = Inv[I];
			S.id = Std((*Stack)[0]->AsString());
			S.n = static_cast<int>((*Stack)[1]->AsNumber());
			if (Stack->Num() < 3 || (*Stack)[2]->Type != EJson::Object) continue;
			const TSharedPtr<FJsonObject> M = (*Stack)[2]->AsObject();
			S.hasMeta = true;
			double V = 0;
			if (M->TryGetNumberField(TEXT("mag"), V)) S.meta.mag = static_cast<int>(V);
			if (M->TryGetNumberField(TEXT("cond"), V)) S.meta.cond = V;
			S.meta.sup = JFlag(M, TEXT("sup"));
			S.meta.ext = JFlag(M, TEXT("ext"));
			S.meta.r = Std(JText(M, TEXT("r")));
		}
		return Inv;
	}

	std::vector<std::string> ReadWords(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		std::vector<std::string> Out;
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (O.IsValid() && O->TryGetArrayField(Key, List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List) Out.push_back(Std(V->AsString()));
		}
		return Out;
	}

	TAutoConsoleVariable<float> CVarZ1LootGlint(TEXT("z1.LootGlint"), 1.f, TEXT("Strength of the light over the find you look at. 0 turns it off."));
}

void AZ1LootActor::InitModule(UZ1GameSubsystem& Game)
{
	const FLinearColor Tiers[4] = {FLinearColor(0.35f, 0.33f, 0.28f), FLinearColor(0.15f, 0.4f, 0.2f), FLinearColor(0.1f, 0.25f, 0.6f), FLinearColor(0.75f, 0.5f, 0.05f)};
	for (const FLinearColor& C : Tiers) Finds.Add(Z1Art::Instances(this, Z1Shapes::SoftBox(), C, false, false));
	Corpses = Z1Art::Instances(this, Z1Shapes::Lying(), FLinearColor(0.09f, 0.05f, 0.045f));
	Z1Characters::Load(TEXT("Characters"), TEXT("survivor_"), 5, CorpseArt);
	Glint = NewObject<UPointLightComponent>(this);
	Glint->SetMobility(EComponentMobility::Movable);
	Glint->SetupAttachment(GetRootComponent());
	Glint->IntensityUnits = ELightUnits::Candelas;
	Glint->RegisterComponent();
	Glint->SetCastShadows(false);
	Glint->SetLightColor(FLinearColor(1.f, 0.88f, 0.68f));
	Glint->SetAttenuationRadius(80.f); // the find and a hand's breadth round it, no more
	Glint->SetVisibility(false);
	Game.OnMessage.AddUObject(this, &AZ1LootActor::HandleMessage);
}

void AZ1LootActor::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Widget.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
	Widget.Reset();
	Super::EndPlay(Reason);
}

void AZ1LootActor::SetLoot(const TSharedPtr<FJsonObject>& M)
{
	FItem I;
	I.Item = JText(M, TEXT("item"));
	I.N = static_cast<int32>(JNum(M, TEXT("n"), 1));
	I.At = FVector(JNum(M, TEXT("x")), JNum(M, TEXT("y")), JNum(M, TEXT("z")));
	I.bOwned = !JText(M, TEXT("own")).IsEmpty();
	Items.Add(static_cast<int32>(JNum(M, TEXT("id"))), I);
	bDirtyWorld = true;
}

void AZ1LootActor::SetCorpse(const TSharedPtr<FJsonObject>& M)
{
	FBody B;
	B.At = FVector(JNum(M, TEXT("x")), JNum(M, TEXT("y")), JNum(M, TEXT("z")));
	B.Name = JText(M, TEXT("name"));
	B.Yaw = JNum(M, TEXT("yaw"));
	const int32 Id = static_cast<int32>(JNum(M, TEXT("id")));
	Bodies.Add(Id, B);
	bDirtyWorld = true;
}

void AZ1LootActor::ReadYou()
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->You.IsValid()) return;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Game->You->TryGetArrayField(TEXT("inv"), List)) Pack.Inv = ReadInventory(*List);
	bDirtyScreen = true;
}

void AZ1LootActor::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& M)
{
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Type == TEXT("welcome"))
	{
		Items.Reset();
		Bodies.Reset();
		Close();
		if (M->TryGetArrayField(TEXT("loot"), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List) SetLoot(V->AsObject());
		}
		if (M->TryGetArrayField(TEXT("corpses"), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List) SetCorpse(V->AsObject());
		}
		ReadYou();
		bDirtyWorld = true;
	}
	else if (Type == TEXT("you") || Type == TEXT("spawned")) ReadYou();
	else if (Type == TEXT("loot")) SetLoot(M);
	else if (Type == TEXT("lootGone")) { Items.Remove(static_cast<int32>(JNum(M, TEXT("id")))); bDirtyWorld = true; }
	else if (Type == TEXT("corpse")) SetCorpse(M);
	else if (Type == TEXT("corpseGone")) { Bodies.Remove(static_cast<int32>(JNum(M, TEXT("id")))); bDirtyWorld = true; }
	else if (Type == TEXT("dead")) Close();
}

void AZ1LootActor::Gather(const FZ1Aim& A, TArray<FZ1Target>& Out)
{
	TWeakObjectPtr<UZ1GameSubsystem> Game = GameState();
	auto Ask = [Game](const TCHAR* Kind, int32 Id)
	{
		if (!Game.IsValid()) return;
		TSharedPtr<FJsonObject> Body = WithId(Id);
		Body->SetStringField(TEXT("kind"), Kind);
		Game->Send(TEXT("interact"), Body);
	};
	double Nearest = TNumericLimits<double>::Max();
	for (const auto& Pair : Items)
	{
		const FItem& I = Pair.Value;
		if (FMath::Abs(I.At.X - A.Feet.X) >= 3 || FMath::Abs(I.At.Z - A.Feet.Z) >= 3) continue;
		FZ1Target T;
		if (!T.Judge(A, I.At + FVector(0, 0.1, 0), 2.4, 0.55)) continue;
		const int32 Id = Pair.Key;
		const z1::loot::ItemDef* Def = z1::loot::FindItem(Std(I.Item));
		const FString Name = (Def ? Str(Def->name) : I.Item) + (I.N > 1 ? FString::Printf(TEXT(" x%d"), I.N) : FString());
		T.Key = FString::Printf(TEXT("loot:%d"), Id);
		T.Text = I.bOwned ? FString::Printf(TEXT("Steal %s. This belongs to Haven"), *Name) : FString::Printf(TEXT("Take %s"), *Name);
		T.Hold = I.bOwned ? 0.6f : 0.25f;
		T.Act = [Ask, Id]() { Ask(TEXT("loot"), Id); };
		// only what can be seen from here glints: the light casts no shadow and would show through a wall
		if (T.Score < Nearest && Game.IsValid() && Game->Rules().Raycast(A.Eye.X, A.Eye.Y, A.Eye.Z, T.Point.X, T.Point.Y, T.Point.Z) >= 0.9)
		{
			Nearest = T.Score;
			GlintAt = I.At;
			GlintSeen = GetWorld()->GetTimeSeconds();
		}
		Out.Add(MoveTemp(T));
	}
	for (const auto& Pair : Bodies)
	{
		const FBody& B = Pair.Value;
		if (FMath::Abs(B.At.X - A.Feet.X) >= 3 || FMath::Abs(B.At.Z - A.Feet.Z) >= 3) continue;
		FZ1Target T;
		if (!T.Judge(A, B.At + FVector(0, 0.25, 0), 2.4, 0.8)) continue;
		const int32 Id = Pair.Key;
		T.Key = FString::Printf(TEXT("corpse:%d"), Id);
		T.Text = B.Name.IsEmpty() ? FString(TEXT("Search the body")) : TEXT("Search the body of ") + B.Name;
		T.Hold = 0.6f;
		T.Act = [Ask, Id]() { Ask(TEXT("corpse"), Id); };
		Out.Add(MoveTemp(T));
	}
}

void AZ1LootActor::Redraw()
{
	for (UInstancedStaticMeshComponent* C : Finds) C->ClearInstances();
	Corpses->ClearInstances();
	for (const auto& Pair : Models) Pair.Value->ClearInstances();
	for (const auto& Pair : Items)
	{
		if (UStaticMesh* Mesh = Z1Models3D::Item(Pair.Value.Item))
		{
			TObjectPtr<UInstancedStaticMeshComponent>& Copies = Models.FindOrAdd(Mesh);
			if (!Copies) Copies = Z1Models3D::Instances(this, Mesh, false);
			const FTransform At = Z1Models3D::OnGround(*Mesh, Z1Coords::ToUE(Pair.Value.At), static_cast<double>(Pair.Key * 47 % 360));
			Copies->AddInstance(At, true);
			continue;
		}
		const int32 Tier = FMath::Clamp(z1::loot::TierOf(Std(Pair.Value.Item)), 0, Finds.Num() - 1);
		Finds[Tier]->AddInstance(Z1Art::Box(Pair.Value.At + FVector(0, 0.08, 0), FVector(0.28, 0.14, 0.2), static_cast<double>(Pair.Key * 47 % 360)));
	}
	int32 Shown = 0;
	for (const auto& Pair : Bodies)
	{
		if (CorpseArt.Num() == 0)
		{
			Corpses->AddInstance(Z1Art::Box(Pair.Value.At + FVector(0, 0.14, 0), FVector(1.7, 0.28, 0.55), Z1Coords::YawToUE(Pair.Value.Yaw)));
			continue;
		}
		if (Shown == CorpseViews.Num()) CorpseViews.AddDefaulted();
		FZ1CharacterBody& Body = CorpseViews[Shown++];
		Z1Characters::Wear(this, Body, CorpseArt, FMath::Abs(Pair.Key) % CorpseArt.Num());
		Z1Characters::Pose(Body, CorpseArt, "dead", 1.f);
		Body.Component->SetVisibility(true);
		Body.Component->SetWorldLocationAndRotation(Z1Coords::ToUE(Pair.Value.At),
			FRotator(0.0, Z1Coords::YawToUE(Pair.Value.Yaw) + Z1Characters::MeshYaw(), 0.0));
	}
	for (int32 I = Shown; I < CorpseViews.Num(); ++I)
	{
		if (CorpseViews[I].Component) CorpseViews[I].Component->SetVisibility(false);
	}
}

void AZ1LootActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Corpses) return;
	if (!bKeysBound) BindKeys();
	if (bDirtyWorld) { bDirtyWorld = false; Redraw(); }
	Shine(DeltaSeconds);
	if (Widget.IsValid() && bDirtyScreen)
	{
		bDirtyScreen = false;
		Widget->Rebuild();
	}
}

void AZ1LootActor::Shine(const float DeltaSeconds)
{
	if (!Glint) return;
	const double Now = GetWorld()->GetTimeSeconds();
	const float Wanted = GlintSeen >= 0.0 && Now - GlintSeen < 0.25 && !Widget.IsValid() ? 1.f : 0.f;
	GlintStrength = FMath::FInterpTo(GlintStrength, Wanted, DeltaSeconds, 8.f);
	const float Scale = CVarZ1LootGlint.GetValueOnGameThread();
	const bool bLit = GlintStrength > 0.02f && Scale > 0.f;
	Glint->SetVisibility(bLit);
	if (!bLit) return;
	// it breathes a little, so it reads as a catch of light on the thing and not as a marker
	Glint->SetIntensity(Scale * GlintStrength * static_cast<float>(0.7 + 0.12 * FMath::Sin(Now * 2.6)));
	Glint->SetWorldLocation(Z1Coords::ToUE(GlintAt.X, GlintAt.Y + 0.28, GlintAt.Z));
}

void AZ1LootActor::BindKeys()
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC) return;
	EnableInput(PC);
	if (!InputComponent) return;
	bKeysBound = true;
	InputComponent->BindAction(TEXT("Build"), IE_Pressed, this, &AZ1LootActor::OnBuildKey).bConsumeInput = false;
}

void AZ1LootActor::OnBuildKey() { Open(); }

void AZ1LootActor::Open()
{
	bDirtyScreen = true;
	if (Widget.IsValid() || !GEngine || !GEngine->GameViewport) return;
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC) return;
	ReadYou();
	Widget = SNew(SZ1Pack, this);
	GEngine->GameViewport->AddViewportWidgetContent(Widget.ToSharedRef(), 20);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Widget);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
}

void AZ1LootActor::Close()
{
	if (!Widget.IsValid()) return;
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
	Widget.Reset();
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
	}
}

void AZ1LootActor::Plan(const FString& Def)
{
	Close();
	if (AZ1BuildingActor* Build = Builder(GetWorld())) Build->StartPlan(Def);
}
