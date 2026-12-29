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
#include "Rules/Z1Fell.h"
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
	Game.OnWorldReset.AddUObject(this, &AZ1ActionFx::ForgetTrees);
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
		const double Left = Num(TEXT("left"), 1.0), Dir = Num(TEXT("dir"), 0.0);
		// the server answers before our own axe has arrived
		const bool bMine = static_cast<int32>(Num(TEXT("by"), -1)) == State->MyId;
		if (bMine && GetWorld()->GetTimeSeconds() < State->LocalImpactAt) Late.Add({ State->LocalImpactAt, Id, Left, Dir });
		else Blow(Id, Left, Dir);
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
USceneComponent* AZ1ActionFx::Stand(int32 TreeId, double& OutHeight)
{
	UZ1GameSubsystem* State = GameState();
	const std::vector<z1::Tree>& Trees = State->Rules().Trees;
	if (TreeId < 0 || TreeId >= static_cast<int32>(Trees.size())) return nullptr;
	const z1::Tree& Tree = Trees[TreeId];
	const int32 Kind = FMath::Clamp<int32>(Tree.Kind, 0, 3);
	static const double Heights[4] = {15.0, 16.5, 12.0, 9.0}; // as Graphics/Z1DressingModule scales them
	const TArray<UStaticMesh*> Imported = Z1SlotTrees(Kind);
	const int32 Shapes = Imported.Num() > 0 ? Imported.Num() : (Kind == 3 ? 2 : 3);
	const uint32 Variant = (static_cast<uint32>(Tree.Id) * 2654435761u >> 16) % static_cast<uint32>(Shapes);
	UStaticMesh* Mesh = Imported.Num() > 0 ? Imported[Variant] : Z1Shapes::Tree(static_cast<z1::models::TreeKind>(Kind), static_cast<int32>(Variant));
	if (!Mesh) return nullptr;

	OutHeight = Heights[Kind] * Tree.S;
	USceneComponent* Pivot = NewObject<USceneComponent>(this);
	Pivot->SetMobility(EComponentMobility::Movable);
	Pivot->SetupAttachment(GetRootComponent());
	Pivot->RegisterComponent();
	Pivot->SetWorldLocation(Z1Coords::ToUE(FVector(Tree.X, Tree.Y, Tree.Z)));

	// an imported tree keeps its own materials; our shapes need theirs painted
	UStaticMeshComponent* Trunk = NewObject<UStaticMeshComponent>(this);
	Trunk->SetMobility(EComponentMobility::Movable);
	Trunk->SetStaticMesh(Mesh);
	Trunk->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Trunk->SetupAttachment(Pivot);
	Trunk->RegisterComponent();
	if (Imported.Num() == 0)
	{
		const FLinearColor Crown[3] = {FLinearColor(0.040f, 0.095f, 0.040f), FLinearColor(0.022f, 0.068f, 0.036f), FLinearColor(0.075f, 0.140f, 0.028f)};
		Trunk->SetMaterial(0, Z1Art::Color(Trunk, FLinearColor(0.07f, 0.042f, 0.024f)));
		if (Kind < 3) Trunk->SetMaterial(1, Z1Art::Color(Trunk, Crown[Kind]));
	}
	const double Scale = OutHeight * Z1Coords::CM / FMath::Max(1.0, static_cast<double>(Mesh->GetBoundingBox().Max.Z));
	Trunk->SetRelativeRotation(FRotator(0.0, Z1Coords::YawToUE(Tree.Rot), 0.0));
	Trunk->SetRelativeScale3D(FVector(Scale));
	return Pivot;
}

void AZ1ActionFx::Blow(int32 TreeId, double Left, double Dir)
{
	UZ1GameSubsystem* State = GameState();
	const std::vector<z1::Tree>& Trees = State->Rules().Trees;
	if (TreeId < 0 || TreeId >= static_cast<int32>(Trees.size()) || Trees[TreeId].Felled) return;
	const z1::Tree& Tree = Trees[TreeId];

	int32 Index = Cut.IndexOfByPredicate([TreeId](const FZ1CutTree& One) { return One.Id == TreeId; });
	if (Index == INDEX_NONE)
	{
		if (Cut.Num() >= 8) Release(0);
		double Height = 0;
		USceneComponent* Pivot = Stand(TreeId, Height);
		if (!Pivot) return;
		State->OnTreeHeld.Broadcast(TreeId, true);
		Index = Cut.AddDefaulted();
		FZ1CutTree& New = Cut[Index];
		New.Id = TreeId;
		New.Pivot = Pivot;
		New.Base = FVector(Tree.X, Tree.Y, Tree.Z);
		New.Height = Height;
		New.Trunk = z1::player::TRUNK_RADIUS * Tree.S;
		auto Piece = [this, Pivot](const FLinearColor& Colour)
		{
			UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
			Part->SetMobility(EComponentMobility::Movable);
			Part->SetStaticMesh(Z1Art::Cube());
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetupAttachment(Pivot);
			Part->RegisterComponent();
			Part->SetMaterial(0, Z1Art::Color(Part, Colour));
			return Part;
		};
		New.Mouth = Piece(FLinearColor(0.035f, 0.02f, 0.01f));
		New.Upper = Piece(FLinearColor(0.55f, 0.38f, 0.19f));
		New.Lower = Piece(FLinearColor(0.55f, 0.38f, 0.19f));
	}
	FZ1CutTree& Now = Cut[Index];
	const double Before = Now.Left;
	Now.Left = Left;
	Now.Toward = FVector(FMath::Sin(Dir), 0, FMath::Cos(Dir));
	Now.Age = 0;
	Now.Idle = 0;
	DrawCut(Now);
	// chips fly from the mouth of the cut, back the way the axe came
	Burst(Now.Base + FVector(0, 1.05, 0) - Now.Toward * (Now.Trunk + 0.04), 10, 1.0);
	if (z1::player::TreeCreaks(Before, Left)) State->OnLocalSound.Broadcast(TEXT("door"), Now.Base + FVector(0, 2.0, 0)); // the creak of timber
}

// the mouth of the cut faces whoever made it: away from the way the tree will go
void AZ1ActionFx::DrawCut(FZ1CutTree& Tree)
{
	if (!Tree.Mouth || !Tree.Upper || !Tree.Lower) return;
	const FVector Out = -Z1Coords::DirToUE(Tree.Toward);
	const double Face = FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X));
	const double High = z1::player::NotchHeight(Tree.Left), Wide = Tree.Trunk * 1.5;
	const FVector Middle = Out * (Tree.Trunk - 0.02) * Z1Coords::CM + FVector::UpVector * 105.0;
	Tree.Mouth->SetRelativeLocationAndRotation(Middle, FRotator(0.0, Face, 0.0));
	Tree.Mouth->SetRelativeScale3D(FVector(0.05, Wide, High));
	const FVector Edge = FVector::UpVector * (High * 0.5 * Z1Coords::CM) + Out * 1.5;
	Tree.Upper->SetRelativeLocationAndRotation(Middle + Edge, FRotator(24.0, Face, 0.0));
	Tree.Upper->SetRelativeScale3D(FVector(0.09, Wide, 0.02));
	Tree.Lower->SetRelativeLocationAndRotation(Middle - FVector::UpVector * (High * Z1Coords::CM) + Edge, FRotator(-24.0, Face, 0.0));
	Tree.Lower->SetRelativeScale3D(FVector(0.09, Wide, 0.02));
}

/** left alone: give it back to the map (which keeps it felled if it has been) */
void AZ1ActionFx::Release(int32 Index)
{
	if (!Cut.IsValidIndex(Index)) return;
	if (UZ1GameSubsystem* State = GameState()) State->OnTreeHeld.Broadcast(Cut[Index].Id, false);
	if (USceneComponent* Pivot = Cut[Index].Pivot)
	{
		TArray<USceneComponent*> Below;
		Pivot->GetChildrenComponents(true, Below);
		for (USceneComponent* Part : Below) Part->DestroyComponent();
		Pivot->DestroyComponent();
	}
	Cut.RemoveAt(Index);
}

void AZ1ActionFx::ForgetTrees()
{
	Late.Reset();
	while (Cut.Num() > 0) Release(Cut.Num() - 1);
	for (FZ1FallingTree& Tree : Falling) Remove(Tree);
	Falling.Reset();
}

void AZ1ActionFx::Fell(int32 TreeId, double Dir)
{
	UZ1GameSubsystem* State = GameState();
	const std::vector<z1::Tree>& Trees = State->Rules().Trees;
	if (TreeId < 0 || TreeId >= static_cast<int32>(Trees.size()) || Falling.Num() >= 12) return;
	const z1::Tree& Tree = Trees[TreeId];
	Late.RemoveAll([TreeId](const FZ1LateBlow& One) { return One.Tree == TreeId; });

	FZ1FallingTree Fall;
	Fall.Base = FVector(Tree.X, Tree.Y, Tree.Z);
	Fall.Toward = FVector(FMath::Sin(Dir), 0, FMath::Cos(Dir));
	const int32 Index = Cut.IndexOfByPredicate([TreeId](const FZ1CutTree& One) { return One.Id == TreeId; });
	if (Index != INDEX_NONE)
	{
		// it goes from where it already stood leaning, cut and all
		Fall.Pivot = Cut[Index].Pivot;
		Fall.Height = Cut[Index].Height;
		Fall.From = z1::player::TreeLean(FMath::Min(Cut[Index].Left, 0.15));
		Cut.RemoveAt(Index);
	}
	else Fall.Pivot = Stand(TreeId, Fall.Height);
	if (!Fall.Pivot) return;
	State->OnLocalSound.Broadcast(TEXT("door"), Fall.Base + FVector(0, 1.5, 0)); // the last of the wood giving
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

	for (int32 I = 0; I < Late.Num(); )
	{
		if (GetWorld()->GetTimeSeconds() < Late[I].At) { ++I; continue; }
		const FZ1LateBlow Now = Late[I];
		Late.RemoveAt(I);
		Blow(Now.Tree, Now.Left, Now.Dir);
	}
	for (int32 I = Cut.Num() - 1; I >= 0; --I)
	{
		FZ1CutTree& Tree = Cut[I];
		Tree.Age += Delta;
		Tree.Idle += Delta;
		if (Tree.Idle > 120.0) { Release(I); continue; }
		const double Angle = z1::player::TreeLean(Tree.Left) + z1::player::TreeShudder(Tree.Age, Tree.Left);
		const FVector Hinge = FVector::CrossProduct(FVector::UpVector, Z1Coords::DirToUE(Tree.Toward)).GetSafeNormal();
		if (Tree.Pivot) Tree.Pivot->SetWorldRotation(FQuat(Hinge, FMath::DegreesToRadians(Angle)));
	}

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
		const double U = Tree.Age / z1::TREE_FALL_SECONDS;
		const double Angle = z1::player::TreeFallAngle(U, Tree.From);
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
