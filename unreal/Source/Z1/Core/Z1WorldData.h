// What a renderer needs from the generated map besides the rules grid. Loaded from Content/Data/world.
// Positions are game vectors (metres, x / y up / z); rotations are game yaws (radians).
#pragma once
#include "CoreMinimal.h"

namespace z1 { class World; }

struct FZ1Car { FString Model; FVector Pos = FVector::ZeroVector; double Rot = 0; };
struct FZ1Prop { FString Model; FVector Pos = FVector::ZeroVector; double Rot = 0; double Scale = 1; };
struct FZ1Rock { FVector Pos = FVector::ZeroVector; double Scale = 1; double Rot = 0; };
/** a road's centre line: kind is street, highway or dirt; points are game x, z */
struct FZ1Road { FString Kind; double Half = 0; TArray<FVector2D> Points; };
/** a tall thing to steer by: kind, where it stands, and the half side of the ground the server keeps you off */
struct FZ1Landmark { FString Kind; FVector Pos = FVector::ZeroVector; double Half = 2; };
struct FZ1Site { FString Id, Name, Kind; FVector Pos = FVector::ZeroVector; double Radius = 0; };

struct FZ1WorldData
{
	TArray<FZ1Car> Cars;       // index == the server's car id
	TArray<FZ1Prop> Props;
	TArray<FZ1Rock> Rocks;
	TArray<FZ1Site> Sites;
	TArray<FZ1Road> Roads;
	TArray<FZ1Landmark> Landmarks;
	FVector2D LakeCentre = FVector2D::ZeroVector;  // game x, z
	double LakeRadius = 0;
	TArray<uint8> Surface;     // one per ground cell (z*MAP_N+x): 0 none, 1 street, 2 highway, 3 dirt, 4 pavement
};

namespace Z1WorldLoader
{
	/** fills Rules and Data from a folder written by tools/unreal-export.mjs; false and a sentence in Error otherwise */
	Z1_API bool Load(const FString& Dir, z1::World& Rules, FZ1WorldData& Data, FString& Error);
}
