// What makes a street read as a street: kerbs and trees along the pavement, read from the map's surface grid (the
// lane markings are on the road ribbons, World/Rules/Z1Roads; the dashes here are only for a map without road lines). Looks only: nothing here collides, so the server's rules are unchanged.
#include "Graphics/Z1DressingModule.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
	constexpr int32 WidestRoad = 16;   // metres across; anything wider both ways is a junction
	constexpr int32 DashEvery = 7;     // metres from the start of one dash to the next
	constexpr int32 DashLong = 3;
	constexpr int32 TreeEvery = 11;    // metres of pavement between street trees
	constexpr double StreetTreeHeight = 6.0;
}

void AZ1DressingModule::BuildStreets()
{
	const z1::World& Rules = GameState()->Rules();
	const TArray<uint8>& Surface = GameState()->Data().Surface;
	const bool bRibbons = GameState()->Data().Roads.Num() > 0;
	if (Surface.Num() < z1::MAP_N * z1::MAP_N) return;

	auto At = [&Surface](int32 X, int32 Z) -> uint8
	{
		return X < 0 || Z < 0 || X >= z1::MAP_N || Z >= z1::MAP_N ? 0 : Surface[Z * z1::MAP_N + X];
	};
	auto Road = [&At](int32 X, int32 Z) { const uint8 S = At(X, Z); return S == 1 || S == 2; };
	// a point of the map in cells (0 .. MAP_N) as a game position on the ground
	auto Ground = [&Rules](double Cx, double Cz, double Above)
	{
		const double X = Cx - z1::MAP_HALF, Z = Cz - z1::MAP_HALF;
		return FVector(X, Rules.HeightAt(X, Z) + Above, Z);
	};

	UInstancedStaticMeshComponent* Paint = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.28f, 0.19f, 0.03f), true, false);
	UInstancedStaticMeshComponent* Kerbs = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.27f, 0.265f, 0.25f), true, false);
	TArray<FTransform> PaintAt, KerbAt, TreeAt[3];
	const FZ1Variants& Trees = TreeArt[2];  // broadleaf

	for (int32 Z = 0; Z < z1::MAP_N; ++Z)
	{
		for (int32 X = 0; X < z1::MAP_N; ++X)
		{
			const uint8 Here = At(X, Z);
			if (Here == 1 || Here == 2)
			{
				if (bRibbons) continue;
				// how far the asphalt goes each way: narrow one way and long the other is a straight piece of road
				int32 West = 0, East = 0, North = 0, South = 0;
				while (West <= WidestRoad && Road(X - West - 1, Z)) ++West;
				while (East <= WidestRoad && Road(X + East + 1, Z)) ++East;
				while (North <= WidestRoad && Road(X, Z - North - 1)) ++North;
				while (South <= WidestRoad && Road(X, Z + South + 1)) ++South;
				const int32 Across = West + East + 1, Along = North + South + 1;
				// one dash piece per metre, on the middle of the road
				if (Across <= WidestRoad && Along > WidestRoad && West == (Across - 1) / 2 && Z % DashEvery < DashLong)
				{
					PaintAt.Add(Z1Art::Box(Ground(X - West + Across * 0.5, Z + 0.5, 0.012), FVector(0.14, 0.02, 1.0)));
				}
				else if (Along <= WidestRoad && Across > WidestRoad && North == (Along - 1) / 2 && X % DashEvery < DashLong)
				{
					PaintAt.Add(Z1Art::Box(Ground(X + 0.5, Z - North + Along * 0.5, 0.012), FVector(1.0, 0.02, 0.14)));
				}
				continue;
			}
			if (Here != 4) continue;  // pavement

			const bool bKerbs = !Rules.Dressed(X, Z);  // City/ lays its own
			const bool bSides[4] = {Road(X - 1, Z), Road(X + 1, Z), Road(X, Z - 1), Road(X, Z + 1)};
			if (bKerbs && bSides[0]) KerbAt.Add(Z1Art::Box(Ground(X + 0.08, Z + 0.5, 0.05), FVector(0.16, 0.12, 1.0)));
			if (bKerbs && bSides[1]) KerbAt.Add(Z1Art::Box(Ground(X + 0.92, Z + 0.5, 0.05), FVector(0.16, 0.12, 1.0)));
			if (bKerbs && bSides[2]) KerbAt.Add(Z1Art::Box(Ground(X + 0.5, Z + 0.08, 0.05), FVector(1.0, 0.12, 0.16)));
			if (bKerbs && bSides[3]) KerbAt.Add(Z1Art::Box(Ground(X + 0.5, Z + 0.92, 0.05), FVector(1.0, 0.12, 0.16)));

			// a tree one step in from the kerb, evenly spaced along it
			const bool bAlongZ = bSides[0] || bSides[1], bAlongX = bSides[2] || bSides[3];
			if (bAlongZ == bAlongX || Trees.Meshes.Num() == 0 || (bAlongZ ? Z : X) % TreeEvery != 0) continue;
			const int32 Tx = X + (bSides[0] ? 1 : bSides[1] ? -1 : 0), Tz = Z + (bSides[2] ? 1 : bSides[3] ? -1 : 0);
			if (At(Tx, Tz) != 4 || Rules.BOf[Rules.GroundCell(Tx + 0.5 - z1::MAP_HALF, Tz + 0.5 - z1::MAP_HALF)] >= 0) continue;
			const uint32 Seed = static_cast<uint32>(Tx * 73856093) ^ static_cast<uint32>(Tz * 19349663);
			if (Seed % 7 == 0) continue;  // gaps, so the row is not too neat
			const int32 Variant = static_cast<int32>((Seed >> 8) % static_cast<uint32>(FMath::Min(3, Trees.Meshes.Num())));
			const double Scale = StreetTreeHeight * (0.85 + 0.3 * ((Seed >> 16) % 100) / 100.0) * Z1Coords::CM
				/ FMath::Max(1.0, static_cast<double>(Trees.Meshes[Variant]->GetBoundingBox().Max.Z));
			TreeAt[Variant].Add(FTransform(FRotator(0.0, Seed % 360, 0.0), Z1Coords::ToUE(Ground(Tx + 0.5, Tz + 0.5, 0.0)), FVector(Scale)));
		}
	}

	if (PaintAt.Num() > 0) Paint->AddInstances(PaintAt, false, true, false);
	if (KerbAt.Num() > 0) Kerbs->AddInstances(KerbAt, false, true, false);
	for (int32 V = 0; V < 3; ++V)
	{
		if (TreeAt[V].Num() > 0) NewInstances(Trees, V, true)->AddInstances(TreeAt[V], false, true, false);
	}
}
