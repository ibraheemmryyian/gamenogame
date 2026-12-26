// What the building task's folders (Building, Vehicles, Loot) share: reading messages, vectors, and the
// "what are you looking at" candidates that decide the E prompt, as findTarget in client/src/player.js does.
#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Building/Rules/Z1Math.h"
#include <string>

namespace Z1Build
{
	FORCEINLINE std::string Std(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
	FORCEINLINE FString Str(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
	FORCEINLINE FString Str(const char* S) { return S ? FString(UTF8_TO_TCHAR(S)) : FString(); }

	FORCEINLINE double JNum(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double Default = 0)
	{
		double V = Default;
		return O.IsValid() && O->TryGetNumberField(Key, V) ? V : Default;
	}
	FORCEINLINE bool JFlag(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		if (!O.IsValid()) return false;
		bool B = false;
		if (O->TryGetBoolField(Key, B)) return B;
		return JNum(O, Key) != 0;
	}
	FORCEINLINE FString JText(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		FString V;
		if (O.IsValid()) O->TryGetStringField(Key, V);
		return V;
	}
	/** "[x, y, z]" as a game vector */
	FORCEINLINE z1::Vec3 Vec(const TArray<TSharedPtr<FJsonValue>>& A)
	{
		return A.Num() >= 3 ? z1::Vec3{A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()} : z1::Vec3{0, 0, 0};
	}
	FORCEINLINE TArray<TSharedPtr<FJsonValue>> JsonVec(const z1::Vec3& V)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		A.Add(MakeShared<FJsonValueNumber>(V.x));
		A.Add(MakeShared<FJsonValueNumber>(V.y));
		A.Add(MakeShared<FJsonValueNumber>(V.z));
		return A;
	}
	FORCEINLINE FVector ToGameVec(const z1::Vec3& V) { return FVector(V.x, V.y, V.z); }
	FORCEINLINE z1::Vec3 ToRules(const FVector& V) { return z1::Vec3{V.X, V.Y, V.Z}; }
	FORCEINLINE TSharedPtr<FJsonObject> WithId(int32 Id)
	{
		TSharedPtr<FJsonObject> B = MakeShared<FJsonObject>();
		B->SetNumberField(TEXT("id"), Id);
		return B;
	}
}

/** where the player looks from: game space, metres */
struct FZ1Aim
{
	FVector Feet = FVector::ZeroVector;
	FVector Eye = FVector::ZeroVector;     // the head
	FVector Camera = FVector::ZeroVector;  // where the crosshair is judged from
	FVector Dir = FVector::ForwardVector;  // unit
	double Yaw = 0;                        // game radians
	int32 Node = 0;
};

/** something E could act on */
struct FZ1Target
{
	FString Key;           // "car:12": a held key starts over when this changes
	FString Text;          // what the prompt says
	FVector Point = FVector::ZeroVector;  // game
	double Score = 0;      // lower is better
	float Hold = 0;        // seconds E is held before it happens
	float Repeat = 0;      // happens again this often while E stays down
	bool bCanAct = true;   // false: a hint only
	bool bSight = true;    // needs a clear line from the eye
	TFunction<void()> Act;

	/** the web client's weighing: how far off the crosshair, and how far away. False when out of reach */
	bool Judge(const FZ1Aim& Aim, const FVector& At, double Reach, double Slack)
	{
		const FVector V = At - Aim.Eye;
		if (FMath::Sqrt(V.X * V.X + V.Z * V.Z) > Reach || FMath::Abs(V.Y) > 2.6) return false;
		const FVector C = At - Aim.Camera;
		const double Along = FVector::DotProduct(C, Aim.Dir);
		if (Along <= 0) return false;
		const double Off = FMath::Sqrt(FMath::Max(0.0, C.SizeSquared() - Along * Along));
		if (Off > Slack) return false;
		Score = Off / Slack + V.Size() * 0.12;
		Point = At;
		return true;
	}
};
