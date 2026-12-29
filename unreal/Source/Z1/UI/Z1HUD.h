// The heads-up display, laid out and worded like the web build (godot/ui/hud.gd), drawn on the canvas so
// it needs no widget assets. It also owns the menus. Whoever knows the game state fills in the fields.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Fonts/SlateFontInfo.h"
#include "Net/Z1NetSubsystem.h"
#include "Rules/Z1HudModel.h"
#include <set>
#include <string>
#include "Z1HUD.generated.h"

class FJsonObject;
class SZ1Menus;
class UZ1GameSubsystem;

UCLASS()
class AZ1HUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void DrawHUD() override;

	// refreshed every frame from the session (server state, the local player, the folders' prompts)
	z1::hud::You You;
	z1::hud::Inventory Inventory;
	int32 Slot = -1;
	std::string Item;                 // held item id, empty = bare hands
	int32 Ammo = 0, Reserve = 0;
	bool bSuppressed = false, bAim = false, bDrawCrosshair = true;
	float Spread = 0.f;
	FString NetText;
	float AwakeNear = 0.f, AwakeFar = 0.f;
	FString PromptText;
	float PromptHold = -1.f;
	int32 WindowHint = 0;   // see z1::hud::UpstairsWindow

	// events; positions in server metres
	z1::hud::HudModel Model;
	void Heard(const FString& Kind, float Radius, float X, float Z, float MeX, float MeZ, bool bMine);
	void Toast(const FString& Value, const FString& Tone = TEXT(""));
	void Say(const FString& From, const FString& Value);
	void Hurt(float Dx, float Dz, float Damage);
	void HitMark(bool bHead, bool bKill) { Model.HitMark(bHead, bKill); }

	// the next rank, kept on screen; empty shows nothing
	FString GoalTitle;
	TArray<FString> GoalLines;
	// the story, above the rank goal; empty shows nothing. StoryHoldEnd is in world seconds, 0 for no countdown.
	FString StoryTitle;
	TArray<FString> StoryLines;
	double StoryHoldEnd = 0.0;
	// where the story wants you, marked on the compass (server metres)
	FString StoryMark;
	float StoryMarkX = 0.f, StoryMarkZ = 0.f;
	// things of the story that can be pressed, marked in the world (server metres)
	struct FStorySpot { FVector At = FVector::ZeroVector; FString Label; };
	TArray<FStorySpot> StorySpots;

	/** a title card over the middle of the screen for a few seconds: a new rank, a new chapter */
	void ShowCard(const FString& Title, const FString& Line, const FString& Extra = TEXT(""));

	TSharedPtr<SZ1Menus> Menus;
	void TogglePause();
	void OpenChat();

private:
	UZ1GameSubsystem* Session() const;
	void Pull();
	void HandleActors(const z1::ActorSnapshot& Snapshot);
	void HandleLocalSound(const FString& Name, const FVector& GamePos);
	void ToggleFireMode();
	void LoadStructs(const FJsonObject& Welcome);
	void SeeStruct(const FJsonObject& Struct);
	TArray<TPair<int32, FString>> OwnBeds() const;
	void StepTimers(float Dt);
	void DrawNames(float U);
	void DrawStorySpots(float U);
	// other players, smoothed towards where the server last had them
	struct FOther { FVector Target = FVector::ZeroVector, Shown = FVector::ZeroVector; bool bNpc = false; };
	TMap<int32, FOther> Others;
	struct FBed { FString Def; FVector Pos = FVector::ZeroVector; int32 Owner = -1; bool bBuilt = false; };
	TMap<int32, FBed> Structs;
	// reloading and using are timed here from the noise that starts them
	float ReloadLeft = 0.f;
	std::string ReloadItem;
	float UseLeft = 0.f, UseTotal = 0.f;
	std::string UseItem;
	FString UseText;
	FVector UseFrom = FVector::ZeroVector;
	std::set<std::string> SingleShot;      // automatic weapons switched with V
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void HandleToast(const FString& Value, const FString& Tone);
	void HandleStatus(const FString& State, const FString& Detail);
	void HandleZombies(const z1::ZombieSnapshot& Snapshot);
	void HandleSwarm(const z1::SwarmFrame& Frame);
	float NearAwake = 0.f, FarAwake = 0.f, SwarmAwake = 0.f;
	float ServerYaw() const;
	FSlateFontInfo Font(float Pixels, bool bStencil = false) const;
	FVector2D Measure(const FString& Value, const FSlateFontInfo& Info) const;
	void Text(const FString& Value, float X, float Y, float Pixels, const FLinearColor& Color, float Align = 0.f, bool bStencil = false);
	void Rect(float X, float Y, float W, float H, const FLinearColor& Color) { DrawRect(Color, X, Y, W, H); }
	void Backing(float X, float Y, float W, float H, float Alpha);
	float NoiseShow = 0.f;                 // how much of the noise meter is showing
	void DrawCompass(float W, float U);
	void DrawNoise(float W, float H, float U);
	void DrawLeft(float H, float U);
	void DrawBelt(float W, float H, float U);
	void DrawCentre(float W, float H, float U);
	void DrawRoad(float W, float H, float U);
	FString CardTitle, CardExtra;
	TArray<FString> CardLines;
	float CardLeft = 0.f;

};
