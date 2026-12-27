#include "Z1ActionFx.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Z1Constants.h"
#include "Z1PlayerPawn.h"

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

	if (Type == TEXT("tcutfx"))
	{
		// the last blow of a cut throws more
		const bool bThrough = Num(TEXT("of")) > 0 && Num(TEXT("n")) >= Num(TEXT("of"));
		Burst(FVector(Num(TEXT("x")), Num(TEXT("y")), Num(TEXT("z"))), bThrough ? 22 : 9, bThrough ? 1.4 : 1.0);
	}
	else if (Type == TEXT("treehit"))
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

// the same trunk and crown the map draws, hinged at the foot
void AZ1ActionFx::Fell(int32 TreeId, double Dir)
{
	UZ1GameSubsystem* State = GameState();
	const std::vector<z1::Tree>& Trees = State->Rules().Trees;
	if (TreeId < 0 || TreeId >= static_cast<int32>(Trees.size()) || Falling.Num() >= 12) return;
	const z1::Tree& Tree = Trees[TreeId];
	const int32 Kind = FMath::Clamp<int32>(Tree.Kind, 0, 3);
	const double S = Tree.S, Trunk = (Kind == 3 ? 8.0 : (Kind == 2 ? 6.5 : 11.0)) * S;

	FZ1FallingTree Fall;
	Fall.Base = FVector(Tree.X, Tree.Y, Tree.Z);
	Fall.Toward = FVector(FMath::Sin(Dir), 0, FMath::Cos(Dir));
	Fall.Height = Trunk;
	Fall.Pivot = NewObject<USceneComponent>(this);
	Fall.Pivot->SetMobility(EComponentMobility::Movable);
	Fall.Pivot->SetupAttachment(GetRootComponent());
	Fall.Pivot->RegisterComponent();
	Fall.Pivot->SetWorldLocation(Z1Coords::ToUE(Fall.Base));

	auto Part = [this, &Fall](UStaticMesh* Mesh, const FLinearColor& Colour, const FVector& Offset, const FVector& Scale)
	{
		UStaticMeshComponent* Piece = Z1Art::Part(this, Mesh, Colour);
		Piece->AttachToComponent(Fall.Pivot, FAttachmentTransformRules::KeepRelativeTransform);
		Piece->SetRelativeLocation(Offset);
		Piece->SetRelativeScale3D(Scale);
	};
	Part(Z1Art::Cylinder(), FLinearColor(0.07f, 0.04f, 0.02f), FVector(0, 0, Trunk * 50.0), FVector(0.45 * S, 0.45 * S, Trunk));
	if (Kind == 2) Part(Z1Art::Sphere(), FLinearColor(0.055f, 0.115f, 0.022f), FVector(0, 0, (Trunk + 0.8 * S) * 100.0), FVector(6.5 * S, 6.5 * S, 5.0 * S));
	else if (Kind != 3) Part(Z1Art::Cone(), Kind == 0 ? FLinearColor(0.018f, 0.06f, 0.028f) : FLinearColor(0.012f, 0.042f, 0.024f),
		FVector(0, 0, 9.3 * S * 100.0), FVector(4.6 * S, 4.6 * S, 11.5 * S));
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
			if (AZ1PlayerPawn* Pawn = Cast<AZ1PlayerPawn>(State->LocalPlayer.Get())) Pawn->ShakeCamera(FMath::Clamp(1.0 - Far / 18.0, 0.0, 1.0) * 1.6);
		}
		if (U >= 1.3)
		{
			Remove(Tree);
			Falling.RemoveAt(I);
		}
	}
}
