// The local player. Movement, the two cameras and the weapons are the plain C++ in Rules/ (checked against the
// web client); this pawn feeds it the keys and the server's messages, sends what it decides, and draws
// placeholders. Keys are the web game's (Config/DefaultInput.ini).
#pragma once
#include "CoreMinimal.h"
#include "Art/Z1CharacterArt.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Rules/Z1Gesture.h"
#include "Rules/Z1Feel.h"
#include "Rules/Z1Play.h"
#include "Rules/Z1ViewPose.h"
#include "Z1SurvivorPose.h"
#include "Z1PlayerPawn.generated.h"

class SZ1HitMarker;
class UCameraComponent;
class UInputComponent;
class USceneComponent;
class USpotLightComponent;
class UStaticMeshComponent;
class UZ1BodyComponent;
class UZ1GameSubsystem;
class UZ1HeldItemComponent;
class APlayerController;
class FJsonObject;

UCLASS()
class AZ1PlayerPawn : public AZ1PlayerPawnBase
{
	GENERATED_BODY()

public:
	AZ1PlayerPawn();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;

	virtual FVector GetGamePos() const override;
	virtual void SetGamePos(const FVector& GamePos) override;
	virtual double GetGameYaw() const override;
	virtual double GetGamePitch() const override;
	virtual FString GetHeldItem() const override;
	virtual bool IsAiming() const override;
	virtual void SetCarried(double Slow, bool bHandsBusy, double Load) override;
	virtual void SetDragging(bool bNow) override { bDragging = bNow; }
	virtual void AddShake(double Amount) override;
	virtual int32 GetAmmo() const override;
	virtual bool GetViewRay(FVector& OutStart, FVector& OutDir) const override;
	virtual bool GetCarryFrame(FTransform& Out) const override;
	virtual float GetSpread() const override;

	/** filled by AZ1PlayerActors: the people and zombies a shot or a blow can land on, in game space */
	TFunction<void(std::vector<z1::player::Target>&)> BodiesProvider;
	/** also from AZ1PlayerActors: the server time of the bodies it is drawing, 0 before the first snapshot */
	TFunction<double()> ViewTimeProvider;

	UPROPERTY(EditAnywhere, Category = "Z1") float Fov = 70.f; // vertical, as on the web
	UPROPERTY(EditAnywhere, Category = "Z1") float Sensitivity = 1.f;

private:
	UPROPERTY(VisibleAnywhere, Category = "Z1") TObjectPtr<UCameraComponent> Camera;
	/** the placeholder third-person body */
	UPROPERTY() TObjectPtr<UZ1BodyComponent> Body;
	UPROPERTY() TObjectPtr<UZ1HeldItemComponent> BodyItem;
	/** first person: hands drawn from the camera, at half size and half distance so walls never cut through them */
	UPROPERTY() TObjectPtr<USceneComponent> Hands;
	UPROPERTY() TObjectPtr<USceneComponent> Grip;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ArmRight;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ArmLeft;
	UPROPERTY() TObjectPtr<UZ1HeldItemComponent> ViewItem;

	/** the flashlight */
	UPROPERTY(VisibleAnywhere, Category = "Z1") TObjectPtr<USpotLightComponent> Torch;

	TUniquePtr<z1::player::IWorld> World;
	TUniquePtr<z1::player::Play> Play;
	z1::player::ViewModelRules View;
	z1::player::Feel Feeling;
	z1::player::FeelOut Felt;
	double LastYaw = 0;
	double LastLag = 0;
	void UpdateFeel(double DeltaSeconds);
	TSharedPtr<SZ1HitMarker> Marker;
	double HitAt = -9;
	bool bHitStrong = false;
	bool bHitLegs = false;
	bool bHitPlaced = false;
	FVector HitPoint = FVector::ZeroVector;
	bool bJoinedOnce = false;
	bool bFirePressed = false;
	float MoveForward = 0.f;
	float MoveRight = 0.f;

	// the work animations (Rules/Z1Gesture.h), started by what we send the server
	z1::player::GesturePlayer Gesture;
	z1::player::GesturePlayer BodySwing; // the third person figure's own melee swing (first person has Z1ViewPose's)
	double LastReload = -1;          // 0..1 through the reload last frame, for its knocks
	int32 ChopTree = -1;             // the tree the axe is going into
	bool bDragging = false;          // a sled's rope is in our hands
	double LastFeet = 0, Rising = 0; // how fast the feet are going up, smoothed: a climbing log
	bool bHasFeet = false;
	std::vector<z1::player::Target> Around; // bodies near enough to be hit, as of this frame
	/** how near the edge our blow lands on a standing thing (z1::player::GlanceOf) */
	double Glance(double X, double Y, double Z, double Height, double Radius) const;
	// yourself in third person as an imported survivor, when there are any
	UPROPERTY() TArray<FZ1CharacterArt> SurvivorArt;
	UPROPERTY() FZ1CharacterBody Survivor;
	UPROPERTY() FZ1PosedBody Posed;
	float SurvivorPhase = 0.f;
	/** 0..1 through the reload in hand, below 0 when not reloading */
	double ReloadT() const;
	void DrawSurvivor(const z1::player::RigInput& In, const z1::player::Rig& Rig, double DeltaSeconds);
	double GestureStartedAt = -9;    // world seconds
	double CraftUntil = 0;           // world seconds: the longest the recipe can take
	double WorkUntil = 0;            // world seconds: butchering or searching a find, as long as the server said
	double BodyUntil = 0;            // world seconds: bandaging, seen in third person
	FString CraftSound;              // what each knock of this recipe sounds like, or empty
	double CrouchSmooth = 0;
	double CarryYaw = 0;             // the load swings round a moment after you do

	// the player's choices, as the settings screen saves them ([Z1.Settings] in GameUserSettings.ini)
	float AimSensitivity = 0.7f;
	bool bInvert = false;
	bool bToggleCrouch = true;
	bool bToggleAim = false;
	bool bAimLatched = false;
	FString SavedView;       // applied when they change, so T and Q still work in between
	FString SavedShoulder;
	float SettingsAge = 0.f;
	void ReadSettings();

	UZ1GameSubsystem* Game() const;
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	z1::player::YouMsg ReadYou(const FJsonObject& You) const;
	/** the game's yaw and pitch live in the controller's rotation, so mouse and gamepad both turn us */
	void ReadLook();
	void WriteLook();
	void Draw(double DeltaSeconds);
	void StandCamera();
	void DrawHands(double DeltaSeconds, const FString& Item);
	void Drain();
	void HandleSent(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void StartGesture(z1::player::GestureKind Kind, double Seconds = 0);
	void UpdateGesture(double DeltaSeconds);
	/** the body, the hands and the camera's share of the current gesture */
	void DrawBody(const FString& Item, double DeltaSeconds);
	/** what the hand shows while a gesture has it: the tool for the job, nothing, or your own item */
	FString GestureItem(const FString& Item) const;
	void Sound(const TCHAR* Name, const FVector& GamePos);
	static void Reach(UStaticMeshComponent* Arm, const FVector& From, const FVector& To);

	void AxisForward(float Value) { MoveForward = Value; }
	void AxisRight(float Value) { MoveRight = Value; }
	void AxisTurn(float Value);
	void AxisLookUp(float Value);
	void OnFire() { bFirePressed = true; }
	void OnJump();
	void OnCrouch();
	void OnCrouchUp();
	void OnAim() { if (bToggleAim) bAimLatched = !bAimLatched; }
	void OnView();
	void OnShoulder();
	void OnReload();
	void OnShove();
	static bool ActionHeld(const APlayerController& PC, const TCHAR* Action);
	void OnFireMode();
	void OnLight();
	void OnEmptyHands();
	void OnSlotNext();
	void OnSlotPrev();
	void OnSlot1();
	void OnSlot2();
	void OnSlot3();
	void OnSlot4();
	void OnSlot5();
	void OnSlot6();
	void OnInteractDown();
	void OnInteractUp();
};
