// The ground, in 64 m chunks: 1 m triangles near the viewer (the server's height is bilinear on a 4 m grid, so coarse
// triangles would not be where bodies stand), 4 m far away. Seams lie on grid lines, so there are no cracks.
#include "World/Z1WorldActor.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
	enum EGround { Grass, Rock, Sand, Asphalt, Dirt, Pavement, GroundCount };

	const FLinearColor GroundColor[GroundCount] = {
		FLinearColor(0.055f, 0.095f, 0.025f), FLinearColor(0.13f, 0.12f, 0.105f), FLinearColor(0.24f, 0.19f, 0.11f),
		FLinearColor(0.025f, 0.025f, 0.028f), FLinearColor(0.11f, 0.07f, 0.035f), FLinearColor(0.16f, 0.16f, 0.155f)
	};
}

void AZ1WorldActor::BuildChunk(int32 Index, bool bNear)
{
	const UZ1GameSubsystem* Game = GameState();
	const z1::World& Rules = GameState()->Rules();
	const FZ1WorldData& Data = Game->Data();
	const int32 PerSide = z1::MAP_N / 64;
	const int32 X0 = (Index % PerSide) * 64, Z0 = (Index / PerSide) * 64;
	const int32 Step = bNear ? 1 : 4;
	const int32 Quads = 64 / Step;

	UProceduralMeshComponent* Mesh = Chunks[Index];
	if (!Mesh)
	{
		Mesh = NewObject<UProceduralMeshComponent>(this);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->RegisterComponent();
		Chunks[Index] = Mesh;
	}
	Mesh->ClearAllMeshSections();
	ChunkNear[Index] = bNear ? 1 : 0;

	struct FSection
	{
		TArray<FVector> Vertices, Normals;
		TArray<int32> Triangles;
		TArray<FVector2D> UVs;
	};
	FSection Sections[GroundCount];

	auto Vertex = [&Rules](FSection& Section, int32 Cx, int32 Cz)
	{
		const double H = Rules.CellHeight(Cx, Cz);
		const double Dx = (Rules.CellHeight(Cx + 1, Cz) - Rules.CellHeight(Cx - 1, Cz)) * 0.5;
		const double Dz = (Rules.CellHeight(Cx, Cz + 1) - Rules.CellHeight(Cx, Cz - 1)) * 0.5;
		Section.Normals.Add(FVector(-Dx, -Dz, 1.0).GetSafeNormal());
		Section.UVs.Add(FVector2D(Cx / 4.0, Cz / 4.0));
		return Section.Vertices.Add(Z1Coords::ToUE(Cx - z1::MAP_HALF, H, Cz - z1::MAP_HALF));
	};

	for (int32 J = 0; J < Quads; ++J)
	{
		for (int32 I = 0; I < Quads; ++I)
		{
			const int32 Cx = X0 + I * Step, Cz = Z0 + J * Step;
			const int32 Mx = Cx + Step / 2, Mz = Cz + Step / 2;
			const double H = Rules.CellHeight(Cx + Step * 0.5, Cz + Step * 0.5);
			const uint8 Surface = Data.Surface[Mz * z1::MAP_N + Mx];
			EGround Kind = Grass;
			if (Surface == 1 || Surface == 2) Kind = Asphalt;
			else if (Surface == 3) Kind = Dirt;
			else if (Surface == 4) Kind = Pavement;
			else if (H < z1::WATER_Y + 0.6) Kind = Sand;
			else
			{
				const double Rise = FMath::Max(FMath::Abs(Rules.CellHeight(Cx + Step, Cz) - Rules.CellHeight(Cx, Cz)),
					FMath::Abs(Rules.CellHeight(Cx, Cz + Step) - Rules.CellHeight(Cx, Cz)));
				if (Rise / Step > 0.75) Kind = Rock;
			}
			FSection& Section = Sections[Kind];
			const int32 V00 = Vertex(Section, Cx, Cz);
			const int32 V10 = Vertex(Section, Cx + Step, Cz);
			const int32 V01 = Vertex(Section, Cx, Cz + Step);
			const int32 V11 = Vertex(Section, Cx + Step, Cz + Step);
			Section.Triangles.Append({V00, V01, V10, V10, V01, V11});
		}
	}

	const TArray<FLinearColor> NoColors;
	const TArray<FProcMeshTangent> NoTangents;
	int32 Out = 0;
	for (int32 Kind = 0; Kind < GroundCount; ++Kind)
	{
		const FSection& Section = Sections[Kind];
		if (Section.Triangles.Num() == 0) continue;
		Mesh->CreateMeshSection_LinearColor(Out, Section.Vertices, Section.Triangles, Section.Normals, Section.UVs, NoColors, NoTangents, false);
		Mesh->SetMaterial(Out, Z1Art::Color(Mesh, GroundColor[Kind]));
		++Out;
	}
}
