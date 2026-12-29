// Buildings are drawn from the rules grid's edges, so what you see is what the server collides with.
// Outer walls, doors, windows and the roof are always there; inner walls, floors and stairs only near the viewer.
#include "World/Z1WorldActor.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"

namespace
{
	FLinearColor WallColor(const std::string& Type, uint32 Seed)
	{
		FLinearColor Base(0.32f, 0.27f, 0.2f);
		if (Type == "hospital") Base = FLinearColor(0.45f, 0.47f, 0.45f);
		else if (Type == "tower") Base = FLinearColor(0.1f, 0.13f, 0.17f);
		else if (Type == "highrise") Base = FLinearColor(0.28f, 0.2f, 0.15f);
		else if (Type == "office") Base = FLinearColor(0.22f, 0.24f, 0.26f);
		else if (Type == "apartment") Base = FLinearColor(0.3f, 0.14f, 0.09f);
		else if (Type == "cabin" || Type == "barn") Base = FLinearColor(0.14f, 0.075f, 0.035f);
		else if (Type == "warehouse" || Type == "barracks") Base = FLinearColor(0.14f, 0.16f, 0.13f);
		return Base * (0.85f + 0.3f * ((Seed >> 8 & 255) / 255.0f));
	}

	double RoofPitch(const std::string& Type)  // shared/timber-world.js ROOF_PITCH
	{
		if (Type == "house") return 0.62;
		if (Type == "cabin") return 0.7;
		if (Type == "barn") return 0.75;
		if (Type == "barracks") return 0.22;
		if (Type == "warehouse") return 0.2;
		return 0.0;
	}
}

void AZ1WorldActor::BuildBuilding(int32 Index, bool bDetail)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game) return;
	const z1::World& Rules = Game->Rules();
	const z1::Building& B = Rules.Buildings[Index];
	FZ1BuildingView& View = BuildingViews[Index];
	if (!View.Walls)
	{
		const FLinearColor Wall = WallColor(B.Type, B.Seed);
		View.Walls = Z1Art::Instances(this, Z1Art::Cube(), Wall);
		View.Floors = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.12f, 0.11f, 0.1f));
		View.Glass = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.05f, 0.12f, 0.16f));
		View.Doors = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.09f, 0.045f, 0.02f));
		View.Frames = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.34f, 0.34f, 0.33f));
	}
	View.bDetail = bDetail;
	View.Walls->ClearInstances();
	View.Floors->ClearInstances();
	View.Glass->ClearInstances();
	View.Doors->ClearInstances();
	View.Frames->ClearInstances();

	const double X0 = B.Cx - z1::MAP_HALF, Z0 = B.Cz - z1::MAP_HALF;
	// from the street or a room, only the storeys next to the viewer's can be seen into (City/ paints the others' windows)
	const int32 Below = B.OwnShell ? View.Storey - 3 : 0, Above = B.OwnShell ? View.Storey + 4 : B.Floors;

	// --- walls: runs of the same edge kind along each grid line are one piece
	for (int32 F = 0; F < B.Floors; ++F)
	{
		const double Y = B.BaseY + F * z1::FLOOR_H;
		for (int32 Axis = 0; Axis < 2; ++Axis)  // 0: walls running along x, 1: along z
		{
			const int32 Lines = Axis == 0 ? B.D : B.W;
			const int32 Length = Axis == 0 ? B.W : B.D;
			for (int32 Line = 0; Line <= Lines; ++Line)
			{
				const bool bOuter = Line == 0 || Line == Lines;
				if (bOuter ? B.OwnShell : !bDetail || F < Below || F > Above) continue;
				auto KindAt = [&](int32 Along) -> uint8
				{
					const int32 Across = Line < Lines ? Line : Lines - 1;
					const int32 Dir = Axis == 0 ? (Line < Lines ? 0 : 2) : (Line < Lines ? 3 : 1);
					const int32 Node = Axis == 0 ? Rules.BNode(B, F, Along, Across) : Rules.BNode(B, F, Across, Along);
					return Rules.EdgeKind(Node, Dir);
				};
				int32 Start = 0;
				while (Start < Length)
				{
					const uint8 Kind = KindAt(Start);
					int32 End = Start + 1;
					const bool bJoins = Kind == z1::Edge::WALL || Kind == z1::Edge::RAIL;
					while (bJoins && End < Length && KindAt(End) == Kind) ++End;
					const double Len = End - Start, Mid = Start + Len * 0.5;
					const double X = Axis == 0 ? X0 + Mid : X0 + Line;
					const double Z = Axis == 0 ? Z0 + Line : Z0 + Mid;
					auto Piece = [&](UInstancedStaticMeshComponent* Component, double From, double To, double Thick)
					{
						const FVector Size = Axis == 0 ? FVector(Len, To - From, Thick) : FVector(Thick, To - From, Len);
						Component->AddInstance(Z1Art::Box(FVector(X, Y + (From + To) * 0.5, Z), Size), true);
					};
					switch (Kind)
					{
					case z1::Edge::WALL:
						Piece(View.Walls, 0.0, z1::FLOOR_H, z1::WALL_T);
						break;
					case z1::Edge::RAIL:
						if (!B.OwnStairs) Piece(View.Doors, 0.0, z1::RAIL_H, 0.08);
						break;
					case z1::Edge::WINDOW:
					case z1::Edge::WINDOW_BROKEN:
						Piece(View.Walls, 0.0, z1::SILL_H, z1::WALL_T);
						Piece(View.Walls, z1::WIN_TOP, z1::FLOOR_H, z1::WALL_T);
						if (Kind == z1::Edge::WINDOW) Piece(View.Glass, z1::SILL_H, z1::WIN_TOP, 0.04);
						// a stone sill and lintel that stand proud of the wall, and the frame's uprights
						Piece(View.Frames, z1::SILL_H - 0.08, z1::SILL_H, z1::WALL_T + 0.1);
						Piece(View.Frames, z1::WIN_TOP, z1::WIN_TOP + 0.08, z1::WALL_T + 0.04);
						if (Kind == z1::Edge::WINDOW)
						{
							for (const double Off : {-0.47, 0.0, 0.47})
							{
								const FVector At(X + (Axis == 0 ? Off : 0.0), Y + (z1::SILL_H + z1::WIN_TOP) * 0.5, Z + (Axis == 0 ? 0.0 : Off));
								const FVector Size(Axis == 0 ? 0.06 : 0.08, z1::WIN_TOP - z1::SILL_H, Axis == 0 ? 0.08 : 0.06);
								View.Frames->AddInstance(Z1Art::Box(At, Size), true);
							}
						}
						break;
					case z1::Edge::DOOR:
					case z1::Edge::DOOR_OPEN:
					case z1::Edge::DOORWAY:
						Piece(View.Walls, z1::DOOR_H, z1::FLOOR_H, z1::WALL_T);
						if (Kind == z1::Edge::DOOR) Piece(View.Doors, 0.0, z1::DOOR_H, 0.08);
						break;
					default:  // open, or a player's structure (building/ draws those)
						break;
					}
					Start = End;
				}
			}
		}
	}

	// --- the foundation and ground floor, then the upper floors with their stairwell holes
	View.Floors->AddInstance(Z1Art::Box(FVector(X0 + B.W * 0.5, B.BaseY - 0.8, Z0 + B.D * 0.5), FVector(B.W, 1.58, B.D)), true);
	for (int32 F = 0; bDetail && F < B.Floors; ++F)
	{
		if (F < Below || F > Above) continue;
		const double Y = B.BaseY + F * z1::FLOOR_H;
		for (int32 Z = 0; Z < B.D; ++Z)
		{
			int32 Start = -1;
			for (int32 X = 0; X <= B.W; ++X)
			{
				const int32 Node = X < B.W ? Rules.BNode(B, F, X, Z) : -1;
				const bool bSlab = Node >= 0 && F > 0 && !(Rules.Flags[Node] & z1::Nf::HOLE);
				if (bSlab && Start < 0) Start = X;
				if (!bSlab && Start >= 0)
				{
					View.Floors->AddInstance(Z1Art::Box(FVector(X0 + (Start + X) * 0.5, Y - 0.1, Z0 + Z + 0.5), FVector(X - Start, 0.2, 1.0)), true);
					Start = -1;
				}
				if (Node >= 0 && Rules.Ramp[Node] && !B.OwnStairs)
				{
					const double Top = Rules.NodeY(Node, Rules.WorldX(Node), Rules.WorldZ(Node));
					View.Floors->AddInstance(Z1Art::Box(FVector(X0 + X + 0.5, Top - 0.15, Z0 + Z + 0.5), FVector(1.0, 0.3, 1.0)), true);
				}
			}
		}
	}

	// --- roof
	if (B.OwnShell) return;
	const double Top = B.BaseY + B.Floors * z1::FLOOR_H;
	const double Pitch = RoofPitch(B.Type);
	View.Floors->AddInstance(Z1Art::Box(FVector(X0 + B.W * 0.5, Top - 0.1, Z0 + B.D * 0.5), FVector(B.W + 0.2, 0.2, B.D + 0.2)), true);
	if (Pitch > 0.0)
	{
		const bool bAlongX = B.W >= B.D;
		const double Run = (bAlongX ? B.D : B.W) * 0.5;
		const double Slope = Run * FMath::Sqrt(1.0 + Pitch * Pitch);
		const double Angle = FMath::RadiansToDegrees(FMath::Atan(Pitch));
		for (const double Side : {-1.0, 1.0})
		{
			const FVector Centre(X0 + B.W * 0.5 + (bAlongX ? 0.0 : Side * Run * 0.5), Top + Pitch * Run * 0.5, Z0 + B.D * 0.5 + (bAlongX ? Side * Run * 0.5 : 0.0));
			// falling away from the ridge: roll tips the +Y side, pitch the +X side (UE Y is game z)
			const FRotator Tilt = bAlongX ? FRotator(0.0, 0.0, Side * Angle) : FRotator(-Side * Angle, 0.0, 0.0);
			const FVector Scale = bAlongX ? FVector(B.W + 0.6, Slope, 0.12) : FVector(Slope, B.D + 0.6, 0.12);
			View.Doors->AddInstance(FTransform(Tilt, Z1Coords::ToUE(Centre), Scale), true);
		}
	}
}
