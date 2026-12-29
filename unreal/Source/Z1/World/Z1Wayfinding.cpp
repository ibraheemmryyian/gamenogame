// Finding your way in the big map: finger posts where the roads part (worked out in Rules/Z1Signs), and at each of the
// places out in the country something tall enough to steer by. The landmarks' footprints are blocked by the server
// (shared/places.js); the posts are thin and nobody bumps into them.
#include "World/Z1WorldActor.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "World/Rules/Z1Signs.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"

namespace
{
	const FLinearColor PostWood(0.07f, 0.045f, 0.025f);
	const FLinearColor BoardPaint(0.55f, 0.52f, 0.42f);
	const FLinearColor Steel(0.16f, 0.17f, 0.18f);
	const FLinearColor Rust(0.14f, 0.05f, 0.02f);
	const FLinearColor Brick(0.2f, 0.07f, 0.045f);
	const FLinearColor Whitewash(0.6f, 0.58f, 0.52f);
	const FLinearColor Signal(0.5f, 0.015f, 0.01f);
	const FLinearColor Crane(0.55f, 0.3f, 0.01f);
}

void AZ1WorldActor::BuildSigns()
{
	const FZ1WorldData& Data = GameState()->Data();
	const z1::World& Rules = GameState()->Rules();
	std::vector<z1::signs::Place> Places;
	for (const FZ1Site& Site : Data.Sites)
	{
		const bool bCountry = Site.Kind == TEXT("village") || Site.Kind == TEXT("airfield") || Site.Kind == TEXT("works") || Site.Kind == TEXT("orchard")
			|| Site.Kind == TEXT("motel") || Site.Kind == TEXT("landing") || Site.Kind == TEXT("quarry") || Site.Kind == TEXT("station");
		if (!bCountry && Site.Id != TEXT("haven")) continue;
		z1::signs::Place Place;
		Place.Name = TCHAR_TO_UTF8(*Site.Name);
		Place.X = Site.Pos.X; Place.Z = Site.Pos.Z; Place.R = Site.Radius;
		Places.push_back(Place);
	}
	const double City[4] = {-175.0, -255.0, 245.0, 165.0};  // shared/worldgen.js CITY, with its ring road
	const std::vector<z1::signs::Post> Posts = z1::signs::Build(RoadLines(), Places, City);

	UInstancedStaticMeshComponent* Poles = Z1Art::Instances(this, Z1Art::Cylinder(), PostWood, true);
	UInstancedStaticMeshComponent* Boards = Z1Art::Instances(this, Z1Art::Cube(), BoardPaint, true);
	Poles->SetCullDistances(30000, 35000);
	Boards->SetCullDistances(30000, 35000);
	for (const z1::signs::Post& Post : Posts)
	{
		const double Ground = Rules.HeightAt(Post.X, Post.Z);
		double Top = 3.1;
		for (const z1::signs::Arm& Arm : Post.Arms)
		{
			const double Tall = 0.12 + 0.22 * static_cast<double>(Arm.Lines.size());
			const FVector Along = Z1Coords::DirToUE(FVector(Arm.Dx, 0.0, Arm.Dz));
			const double Yaw = Along.Rotation().Yaw;
			const FVector Middle(Post.X + Arm.Dx * 1.25, Ground + Top - Tall * 0.5, Post.Z + Arm.Dz * 1.25);
			// a finger pointing along the way, readable from both its sides
			Boards->AddInstance(Z1Art::Box(Middle, FVector(2.4, Tall, 0.06), Yaw), true);

			FString Words;
			for (const std::string& Line : Arm.Lines)
			{
				if (!Words.IsEmpty()) Words += TEXT("<br>");
				Words += UTF8_TO_TCHAR(Line.c_str());
			}
			for (const double Side : {90.0, -90.0})
			{
				const FRotator Facing(0.0, Yaw + Side, 0.0);
				UTextRenderComponent* Text = NewObject<UTextRenderComponent>(this);
				Text->SetupAttachment(RootComponent);
				Text->RegisterComponent();
				Text->SetWorldLocationAndRotation(Z1Coords::ToUE(Middle) + Facing.Vector() * 4.0, Facing);
				Text->SetHorizontalAlignment(EHTA_Center);
				Text->SetVerticalAlignment(EVRTA_TextCenter);
				Text->SetWorldSize(17.0f);
				Text->SetTextRenderColor(FColor(20, 16, 10));
				Text->SetText(FText::FromString(Words));
				Text->SetCullDistance(9000.0f);
			}
			Top -= Tall + 0.06;
		}
		Poles->AddInstance(Z1Art::Box(FVector(Post.X, Ground + 1.6, Post.Z), FVector(0.14, 3.2, 0.14)), true);
	}
}

void AZ1WorldActor::BuildLandmarks()
{
	const FZ1WorldData& Data = GameState()->Data();
	// one set of each colour for the whole map: a handful of draws, never culled, since they are for seeing far off
	auto Set = [this](UStaticMesh* Mesh, const FLinearColor& Colour) { return Z1Art::Instances(this, Mesh, Colour, false); };
	UInstancedStaticMeshComponent* Frame = Set(Z1Art::Cube(), Steel);
	UInstancedStaticMeshComponent* Old = Set(Z1Art::Cube(), Rust);
	UInstancedStaticMeshComponent* Red = Set(Z1Art::Cube(), Signal);
	UInstancedStaticMeshComponent* Jib = Set(Z1Art::Cube(), Crane);
	UInstancedStaticMeshComponent* Tanks = Set(Z1Art::Cylinder(), Rust);
	UInstancedStaticMeshComponent* Stacks = Set(Z1Art::Cylinder(), Brick);
	UInstancedStaticMeshComponent* White = Set(Z1Art::Cylinder(), Whitewash);
	UInstancedStaticMeshComponent* Balls = Set(Z1Art::Sphere(), Signal);
	UInstancedStaticMeshComponent* Dishes = Set(Z1Art::Sphere(), Whitewash);

	for (const FZ1Landmark& Mark : Data.Landmarks)
	{
		const FVector Foot = Mark.Pos;
		auto Put = [&Foot](UInstancedStaticMeshComponent* Into, double X, double Y, double Z, double W, double H, double D)
		{
			Into->AddInstance(Z1Art::Box(Foot + FVector(X, Y, Z), FVector(W, H, D)), true);
		};
		// four legs and a cross-brace every Step metres
		auto Lattice = [&Put](UInstancedStaticMeshComponent* Into, double Spread, double Height, double Leg, double Step)
		{
			for (const double X : {-Spread, Spread})
				for (const double Z : {-Spread, Spread}) Put(Into, X, Height * 0.5, Z, Leg, Height, Leg);
			for (double Y = Step; Y < Height; Y += Step)
			{
				for (const double S : {-Spread, Spread})
				{
					Put(Into, 0.0, Y, S, 2.0 * Spread, Leg * 0.6, Leg * 0.6);
					Put(Into, S, Y, 0.0, Leg * 0.6, Leg * 0.6, 2.0 * Spread);
				}
			}
		};

		if (Mark.Kind == TEXT("water_tower"))
		{
			Lattice(Old, 2.4, 14.0, 0.35, 4.5);
			Put(Tanks, 0.0, 16.5, 0.0, 6.4, 5.0, 6.4);
			Put(Stacks, 0.0, 19.4, 0.0, 3.0, 0.8, 3.0);
		}
		else if (Mark.Kind == TEXT("radio_mast"))
		{
			Lattice(Frame, 1.1, 42.0, 0.3, 3.5);
			for (double Y = 8.0; Y < 42.0; Y += 16.0) Put(Red, 0.0, Y, 0.0, 2.5, 1.2, 2.5);
			Put(Frame, 0.0, 46.0, 0.0, 0.2, 8.0, 0.2);
			Put(Balls, 0.0, 50.4, 0.0, 1.0, 1.0, 1.0);
		}
		else if (Mark.Kind == TEXT("radar_mast"))
		{
			Lattice(Frame, 1.6, 18.0, 0.35, 4.0);
			Put(Frame, 0.0, 18.2, 0.0, 4.4, 0.4, 4.4);
			Put(Dishes, 0.0, 20.8, 0.0, 5.0, 5.0, 5.0);
		}
		else if (Mark.Kind == TEXT("chimney"))
		{
			Put(Stacks, 0.0, 17.0, 0.0, 3.4, 34.0, 3.4);
			Put(Tanks, 0.0, 34.4, 0.0, 3.9, 0.8, 3.9);
			Put(White, 0.0, 30.0, 0.0, 3.55, 1.4, 3.55);
		}
		else if (Mark.Kind == TEXT("wind_pump"))
		{
			Lattice(Frame, 1.3, 15.0, 0.22, 3.0);
			for (int32 Blade = 0; Blade < 8; ++Blade)
			{
				const double Angle = Blade * UE_DOUBLE_PI / 4.0;
				Put(Dishes, FMath::Cos(Angle) * 1.9, 15.6 + FMath::Sin(Angle) * 1.9, 1.7, 1.1, 1.1, 0.12);
			}
			Put(Old, 0.0, 15.6, 0.3, 0.5, 0.5, 2.6);
			Put(Red, 0.0, 15.6, -2.4, 0.1, 1.4, 2.0);
		}
		else if (Mark.Kind == TEXT("motel_sign"))
		{
			Put(Frame, 0.0, 6.0, 0.0, 0.5, 12.0, 0.5);
			Put(Red, 0.0, 13.4, 0.0, 6.0, 3.0, 0.5);
			for (const double Side : {90.0, -90.0})
			{
				const FRotator Facing(0.0, Side, 0.0);
				UTextRenderComponent* Text = NewObject<UTextRenderComponent>(this);
				Text->SetupAttachment(RootComponent);
				Text->RegisterComponent();
				Text->SetWorldLocationAndRotation(Z1Coords::ToUE(Foot + FVector(0.0, 13.4, 0.0)) + Facing.Vector() * 30.0, Facing);
				Text->SetHorizontalAlignment(EHTA_Center);
				Text->SetVerticalAlignment(EVRTA_TextCenter);
				Text->SetWorldSize(190.0f);
				Text->SetTextRenderColor(FColor(245, 235, 200));
				Text->SetText(FText::FromString(TEXT("MOTEL")));
			}
		}
		else if (Mark.Kind == TEXT("beacon"))
		{
			Put(White, 0.0, 8.0, 0.0, 3.6, 16.0, 3.6);
			Put(Tanks, 0.0, 6.0, 0.0, 3.75, 2.4, 3.75);
			Put(Frame, 0.0, 16.2, 0.0, 4.4, 0.3, 4.4);
			Put(Balls, 0.0, 17.6, 0.0, 2.4, 2.4, 2.4);
		}
		else if (Mark.Kind == TEXT("crane"))
		{
			Lattice(Jib, 0.9, 24.0, 0.3, 3.0);
			Put(Jib, 9.0, 24.6, 0.0, 26.0, 0.8, 0.8);
			Put(Frame, -3.5, 23.6, 0.0, 2.6, 1.6, 1.8);
			Put(Frame, 19.0, 19.0, 0.0, 0.08, 11.0, 0.08);
			Put(Old, 19.0, 13.0, 0.0, 1.2, 1.0, 1.2);
		}
	}
}
