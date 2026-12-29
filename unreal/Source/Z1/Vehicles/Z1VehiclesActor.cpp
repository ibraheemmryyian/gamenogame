#include "Vehicles/Z1VehiclesActor.h"
#include "Art/Z1ModelArt.h"
#include "Core/Z1Art.h"
#include "Core/Z1Shapes.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Z1Rng.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

using namespace Z1Build;

void AZ1VehiclesActor::InitModule(UZ1GameSubsystem& Game)
{
	if (!Game.IsWorldLoaded()) return;
	for (const std::array<double, 3>& P : z1::cars::Paint())
	{
		Bodies.Add(Z1Art::Instances(this, Z1Shapes::CarBody(), FLinearColor(static_cast<float>(P[0] * 0.5), static_cast<float>(P[1] * 0.5), static_cast<float>(P[2] * 0.5))));
	}
	Glass = Z1Art::Instances(this, Z1Shapes::CarCab(), FLinearColor(0.02f, 0.03f, 0.035f));
	Wheels = Z1Art::Instances(this, Z1Art::Cylinder(), FLinearColor(0.008f, 0.008f, 0.008f));

	const TArray<FZ1Car>& Parked = Game.Data().Cars;
	z1::World& W = Game.Rules();
	for (int32 I = 0; I < Parked.Num(); I++)
	{
		z1::cars::Car C;
		C.id = I;
		C.model = Std(Parked[I].Model);
		C.x = Parked[I].Pos.X;
		C.y = Parked[I].Pos.Y;
		C.z = Parked[I].Pos.Z;
		C.rot = Parked[I].Rot;
		Cars.push_back(C);

		const z1::cars::Spec& S = z1::cars::SpecOf(C.model);
		const z1::cars::Pose Pose = z1::cars::PoseOf([&W](double X, double Z) { return W.HeightAt(X, Z); }, C.x, C.z, C.rot, z1::cars::SizeOf(S));
		const FVector Right = Z1Coords::DirToUE(ToGameVec(Pose.right)), Up = Z1Coords::DirToUE(ToGameVec(Pose.up)), Forward = Z1Coords::DirToUE(ToGameVec(Pose.forward));
		const FQuat Turned = FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat();
		const FVector Ground = Z1Coords::ToUE(C.x, Pose.y, C.z);
		auto At = [&](double Side, double Rise, double Ahead) { return Ground + (Right * Side + Up * Rise + Forward * Ahead) * 100.0; };
		// the model is named as the slot is, car_sedan and so on, and already has the table's size.
		// car_sedan_02 and _03 are other cars of the same kind, shared out among the parked ones
		const FString Kind = UTF8_TO_TCHAR(C.model.c_str());
		TArray<UStaticMesh*> Looks;
		if (UStaticMesh* First = Z1Models3D::Find(TEXT("Vehicles"), Kind)) Looks.Add(First);
		for (int32 Other = 2; Other <= 3; ++Other)
		{
			if (UStaticMesh* Next = Z1Models3D::Find(TEXT("Vehicles"), FString::Printf(TEXT("%s_%02d"), *Kind, Other))) Looks.Add(Next);
		}
		if (Looks.Num())
		{
			UStaticMesh* Mesh = Looks[z1::Hash32(static_cast<uint32>(I), 23) % Looks.Num()];
			TObjectPtr<UInstancedStaticMeshComponent>& Copies = Models.FindOrAdd(Mesh);
			if (!Copies) Copies = Z1Models3D::Instances(this, Mesh, true);
			Copies->AddInstance(FTransform(Turned, Ground), true);
			continue;
		}
		const double Wide = S.halfWidth * 2, Length = S.length, Height = S.height, Axle = S.wheelRadius;

		// the paint is picked by the generator; the exported map keeps only the model, so take a steady one per car
		UInstancedStaticMeshComponent* Body = Bodies.Num() ? Bodies[z1::Hash32(static_cast<uint32>(I), 17) % Bodies.Num()].Get() : Glass.Get();
		const double Low = Axle * 0.8, Belt = Height * 0.58;
		Body->AddInstance(FTransform(Turned, At(0, (Low + Belt) / 2, 0), FVector(Length, Wide, Belt - Low)));
		const bool bVan = C.model == "car_van", bPickup = C.model == "car_pickup";
		const double CabLength = bVan ? Length * 0.7 : bPickup ? Length * 0.32 : Length * 0.48;
		const double CabAt = bVan ? -Length * 0.08 : bPickup ? Length * 0.05 : -Length * 0.06;
		Glass->AddInstance(FTransform(Turned, At(0, (Belt + Height * 0.93) / 2, CabAt), FVector(CabLength, Wide * 0.9, Height * 0.93 - Belt)));
		Body->AddInstance(FTransform(Turned, At(0, Height * 0.95, CabAt - CabLength * 0.07), FVector(CabLength * 0.64, Wide * 0.77, Height * 0.07)));
		const FQuat OnSide = FRotationMatrix::MakeFromZX(Right, Forward).ToQuat();
		for (const double Side : {-1.0, 1.0})
		{
			for (const double End : {-1.0, 1.0})
			{
				Wheels->AddInstance(FTransform(OnSide, At(Side * (Wide / 2 - 0.12), Axle, End * Length * 0.31), FVector(Axle * 2, Axle * 2, 0.24)));
			}
		}
	}
}

void AZ1VehiclesActor::Gather(const FZ1Aim& A, TArray<FZ1Target>& Out) const
{
	TWeakObjectPtr<UZ1GameSubsystem> Weak = GameState();
	for (const z1::cars::Car& C : Cars)
	{
		if (FMath::Abs(C.x - A.Feet.X) >= 4 || FMath::Abs(C.z - A.Feet.Z) >= 4) continue;
		FZ1Target T;
		if (!T.Judge(A, FVector(C.x, C.y + 0.9, C.z), z1::cars::PromptReach, z1::cars::PromptSlack)) continue;
		const int32 Id = C.id;
		T.Key = FString::Printf(TEXT("car:%d"), Id);
		T.Text = TEXT("Search the abandoned car. The alarm may still have power");
		T.Hold = static_cast<float>(z1::cars::HoldSeconds);
		T.Act = [Weak, Id]()
		{
			if (!Weak.IsValid()) return;
			TSharedPtr<FJsonObject> Body = WithId(Id);
			Body->SetStringField(TEXT("kind"), TEXT("car"));
			Weak->Send(TEXT("interact"), Body);
		};
		Out.Add(MoveTemp(T));
	}
}
