#include "Z1ActionFx.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Core/Z1Shapes.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Z1Constants.h"

namespace
{
	/** the imported trees, if any: the same slots and order as the map's own (Graphics/Z1Graphics SlotMeshes) */
	TArray<UStaticMesh*> Z1SlotTrees(int32 Kind)
	{
		static const TCHAR* const Names[4] = {TEXT("SM_tree_pine"), TEXT("SM_tree_fir"), TEXT("SM_tree_broadleaf"), TEXT("SM_tree_dead")};
		TArray<UStaticMesh*> Found;
		for (const TCHAR* Root : {TEXT("/Game/Z1/Art/Trees/"), TEXT("/Game/Z1/Open/Trees/")})
		{
			for (int32 Variant = 0; Variant <= 10; ++Variant)
			{
				const FString Asset = Variant == 0 ? FString(Names[Kind]) : FString::Printf(TEXT("%s_%02d"), Names[Kind], Variant);
				const FString Package = FString(Root) + Asset;
				if (!FPackageName::DoesPackageExist(Package)) continue;
				if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + Asset))) Found.Add(Mesh);
			}
			if (Found.Num() > 0) break;
		}
		return Found;
	}
}

void AZ1ActionFx::InitModule(UZ1GameSubsystem& Game)
{
	ChipMesh = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.45f, 0.29f, 0.13f), false, false);
	Game.OnMessage.AddUObject(this, &AZ1ActionFx::HandleMessage);
}

void AZ1ActionFx::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	UZ1GameSubsystem* State = GameState();
	if (!State || !State->IsWorldLoaded() || !Message.IsValid()) return;
	auto Num = [&Message](const TCHAR* Name, double Default = 0)
	{
		double Value = Default;
		return Message->TryGetNumberField(Name, Value) ? Value : Default;
	};

	if (Type == TEXT("treehit"))
	{
		const int32 Id = static_cast<int32>(Num(TEXT("id"), -1));
		const std::vector<z1::Tree>& Trees = State->Rules().Trees;
		if (Id < 0 || Id >= static_cast<int32>(Trees.size())) return;
		const z1::Tree& Tree = Trees[Id];
		// on the side of the trunk that faces us, where an axe would be
		FVector Toward = State->ViewerGamePos() - FVector(Tree.X, Tree.Y, Tree.Z);
		Toward.Y = 0;
		Toward = Toward.GetSafeNormal();
		Burst(FVector(Tree.X, Tree.Y + 1.1, Tree.Z) + Toward * 0.25 * Tree.S, 10, 1.0);
	}
	else if (Type == TEXT("felled")) Fell(static_cast<int32>(Num(TEXT("id"), -1)), Num(TEXT("dir")));
}

void AZ1ActionFx::Burst(const FVector& GamePos, int32 Count, double Force)
{
	const FVector At = Z1Coords::ToUE(GamePos);
	for (int32 I = 0; I < Count && Chips.Num() < 200; ++I)
	{
		FChip Chip;
		Chip.At = At + FMath::VRand() * 6.0;
		Chip.Speed = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(0.2f, 1.6f)) * 190.0 * Force;
		Chip.Spin = FVector(FMath::FRandRange(-700.f, 700.f), FMath::FRandRange(-700.f, 700.f), FMath::FRandRange(-700.f, 700.f));
		Chip.Age = 0;
		Chip.Life = FMath::FRandRange(0.45f, 0.9f);
		Chip.Size = FMath::FRandRange(0.015f, 0.05f);
		Chips.Add(Chip);
	}
}

// the same tree the map draws (imported or our own shape, the same variant and size), hinged at the foot
void AZ1ActionFx::Fell(int32 TreeId, double Dir)
{
	UZ1GameSubsystem* State = GameState();
	const std::vector<z1::Tree>& Trees = State->Rules().Trees;
	if (TreeId < 0 || TreeId >= static_cast<int32>(Trees.size()) || Falling.Num() >= 12) return;
	const z1::Tree& Tree = Trees[TreeId];
	const int32 Kind = FMath::Clamp<int32>(Tree.Kind, 0, 3);
	static const double Heights[4] = {15.0, 16.5, 12.0, 9.0}; // as Graphics/Z1DressingModule scales them
	const TArray<UStaticMesh*> Imported = Z1SlotTrees(Kind);
	const int32 Shapes = Imported.Num() > 0 ? Imported.Num() : (Kind == 3 ? 2 : 3);
	const uint32 Variant = (static_cast<uint32>(Tree.Id) * 2654435761u >> 16) % static_cast<uint32>(Shapes);
	UStaticMesh* Mesh = Imported.Num() > 0 ? Imported[Variant] : Z1Shapes::Tree(static_cast<z1::models::TreeKind>(Kind), static_cast<int32>(Variant));
	if (!Mesh) return;

	FZ1FallingTree Fall;
	Fall.Base = FVector(Tree.X, Tree.Y, Tree.Z);
	Fall.Toward = FVector(FMath::Sin(Dir), 0, FMath::Cos(Dir));
	Fall.Height = Heights[Kind] * Tree.S;
	Fall.Pivot = NewObject<USceneComponent>(this);
	Fall.Pivot->SetMobility(EComponentMobility::Movable);
	Fall.Pivot->SetupAttachment(GetRootComponent());
	Fall.Pivot->RegisterComponent();
	Fall.Pivot->SetWorldLocation(Z1Coords::ToUE(Fall.Base));

	// an imported tree keeps its own materials; our shapes need theirs painted
	UStaticMeshComponent* Falls = NewObject<UStaticMeshComponent>(this);
	Falls->SetMobility(EComponentMobility::Movable);
	Falls->SetStaticMesh(Mesh);
	Falls->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Falls->SetupAttachment(Fall.Pivot);
	Falls->RegisterComponent();
	if (Imported.Num() == 0)
	{
		const FLinearColor Crown[3] = {FLinearColor(0.040f, 0.095f, 0.040f), FLinearColor(0.022f, 0.068f, 0.036f), FLinearColor(0.075f, 0.140f, 0.028f)};
		Falls->SetMaterial(0, Z1Art::Color(Falls, FLinearColor(0.07f, 0.042f, 0.024f)));
		if (Kind < 3) Falls->SetMaterial(1, Z1Art::Color(Falls, Crown[Kind]));
	}
	const double Scale = Fall.Height * Z1Coords::CM / FMath::Max(1.0, static_cast<double>(Mesh->GetBoundingBox().Max.Z));
	Falls->SetRelativeRotation(FRotator(0.0, Z1Coords::YawToUE(Tree.Rot), 0.0));
	Falls->SetRelativeScale3D(FVector(Scale));
	Falling.Add(Fall);
}

void AZ1ActionFx::Remove(FZ1FallingTree& Tree)
{
	if (!Tree.Pivot) return;
	TArray<USceneComponent*> Below;
	Tree.Pivot->GetChildrenComponents(true, Below);
	for (USceneComponent* Part : Below) Part->DestroyComponent();
	Tree.Pivot->DestroyComponent();
	Tree.Pivot = nullptr;
}

void AZ1ActionFx::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UZ1GameSubsystem* State = GameState();
	if (!State || !ChipMesh) return;
	const double Delta = FMath::Min(static_cast<double>(DeltaSeconds), 0.1);

	ChipMesh->ClearInstances();
	for (int32 I = Chips.Num() - 1; I >= 0; --I)
	{
		FChip& Chip = Chips[I];
		Chip.Age += Delta;
		if (Chip.Age >= Chip.Life) { Chips.RemoveAtSwap(I); continue; }
		Chip.Speed.Z -= 980.0 * Delta;
		Chip.At += Chip.Speed * Delta;
		const FRotator Turn(Chip.Spin.X * Chip.Age, Chip.Spin.Y * Chip.Age, Chip.Spin.Z * Chip.Age);
		ChipMesh->AddInstance(FTransform(Turn, Chip.At, FVector(Chip.Size * 2.2, Chip.Size, Chip.Size * 0.5)), true);
	}

	for (int32 I = Falling.Num() - 1; I >= 0; --I)
	{
		FZ1FallingTree& Tree = Falling[I];
		Tree.Age += Delta;
		// slow to start, then all at once, with one small bounce off the ground
		const double U = Tree.Age / z1::TREE_FALL_SECONDS;
		double Angle = 90.0 * FMath::Min(U * U, 1.0);
		if (U > 1.0 && U < 1.25) Angle = 90.0 - 4.0 * FMath::Sin((U - 1.0) / 0.25 * PI);
		const FVector Way = Z1Coords::DirToUE(Tree.Toward);
		const FVector Hinge = FVector::CrossProduct(FVector::UpVector, Way).GetSafeNormal();
		if (Tree.Pivot) Tree.Pivot->SetWorldRotation(FQuat(Hinge, FMath::DegreesToRadians(Angle)));
		if (!Tree.bLanded && U >= 1.0)
		{
			Tree.bLanded = true;
			const FVector Crown = Tree.Base + Tree.Toward * (Tree.Height * 0.7);
			State->OnLocalSound.Broadcast(TEXT("body_fall"), Crown);
			Burst(Crown + FVector(0, 0.2, 0), 30, 1.3);
			const double Far = FVector::Dist(State->ViewerGamePos(), Crown);
			if (State->LocalPlayer.IsValid()) State->LocalPlayer->AddShake(FMath::Clamp(1.0 - Far / 18.0, 0.0, 1.0) * 1.2);
		}
		if (U >= 1.3)
		{
			Remove(Tree);
			Falling.RemoveAt(I);
		}
	}
}
