// The abandoned cars: placeholder bodies resting on the ground, and searching them. Nobody drives.
#pragma once
#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Building/Z1BuildCommon.h"
#include "Vehicles/Rules/Z1Cars.h"
#include <vector>
#include "Z1VehiclesActor.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;

UCLASS()
class AZ1VehiclesActor : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	virtual int32 GetModuleOrder() const override { return 30; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	/** cars you could search, for the E prompt */
	void Gather(const FZ1Aim& Aim, TArray<FZ1Target>& Out) const;

private:
	std::vector<z1::cars::Car> Cars;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Bodies;  // one per paint colour
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Glass;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Wheels;
	// real cars, when imported: one set of copies per model, in place of the three sets above
	UPROPERTY() TMap<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>> Models;
};
