// Game space <-> Unreal space. The server, the rules and every message use metres with +y up.
// Unreal uses centimetres with +z up: UE.X = game.x, UE.Y = game.z, UE.Z = game.y.
// A "game vector" below is an FVector that holds (x, y up, z) in metres.
// Game yaw is radians, forward = (sin yaw, 0, cos yaw); game pitch is positive looking up.
#pragma once
#include "CoreMinimal.h"

namespace Z1Coords
{
	constexpr double CM = 100.0;

	FORCEINLINE FVector ToUE(double X, double Y, double Z) { return FVector(X * CM, Z * CM, Y * CM); }
	FORCEINLINE FVector ToUE(const FVector& Game) { return ToUE(Game.X, Game.Y, Game.Z); }
	FORCEINLINE FVector ToGame(const FVector& UE) { return FVector(UE.X / CM, UE.Z / CM, UE.Y / CM); }
	/** a direction (not a position): no scaling */
	FORCEINLINE FVector DirToUE(const FVector& Game) { return FVector(Game.X, Game.Z, Game.Y); }
	FORCEINLINE FVector DirToGame(const FVector& UE) { return FVector(UE.X, UE.Z, UE.Y); }
	FORCEINLINE double YawToUE(double GameYaw) { return 90.0 - FMath::RadiansToDegrees(GameYaw); }
	FORCEINLINE double YawToGame(double UEYawDegrees) { return FMath::DegreesToRadians(90.0 - UEYawDegrees); }
	FORCEINLINE FRotator Rot(double GameYaw, double GamePitch = 0.0) { return FRotator(FMath::RadiansToDegrees(GamePitch), YawToUE(GameYaw), 0.0); }
}
