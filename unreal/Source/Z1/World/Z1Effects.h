// What others' violence and the world's violence look like, from the server's messages: other people's tracers, blood,
// explosions, fires, hordes pouring out of a window, a tree shuddering under an axe. Placeholder shapes
// (client/src/render/fx.js has the real look). Your own shot's tracer and your hit marker are drawn by Player.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Z1Protocol.h"
#include "Z1Effects.generated.h"

class FJsonObject;
class UInstancedStaticMeshComponent;
class UPointLightComponent;

UCLASS()
class Z1_API AZ1Effects : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	virtual int32 GetModuleOrder() const override { return 15; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	enum EColour { Tracer, Blood, Flame, Smoke, Chip, ColourCount };

	struct FBit
	{
		FVector Pos, Vel;  // game space
		double Size = 0.05, Grow = 0.0, Gravity = 0.0;
		double Life = 1.0, Age = 0.0;
		double Length = 0.0;  // above 0: a streak along Vel that does not move
		EColour Colour = Chip;
	};
	struct FGlow
	{
		FVector Pos;
		double Radius = 2.0, Left = 1.0, Spawn = 0.0;
		bool bFlames = false;
		UPointLightComponent* Light = nullptr;  // owned by this actor
	};

	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void HandleActors(const z1::ActorSnapshot& Snapshot);
	void Burst(EColour Colour, const FVector& At, int32 Count, double Speed, double Size, double Life, double Gravity, const FVector& Push = FVector::ZeroVector);
	void Glow(const FVector& At, double Radius, double Seconds, double Intensity, bool bFlames);
	void Sound(const TCHAR* Name, const FVector& At) const;

	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Batches;
	TArray<FBit> Bits;
	TArray<FGlow> Glows;
	TMap<int32, FVector> Actors;  // where the others are, for their swings
};
