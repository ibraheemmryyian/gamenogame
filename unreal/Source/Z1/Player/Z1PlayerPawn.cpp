#include "Z1PlayerPawn.h"
#include "Rules/Z1Fell.h"
#include "Art/Rules/Z1ArtClips.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Z1Art.h"
#include "Core/Z1Shapes.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Scene.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "GameFramework/InputSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Rules/Z1RulesWorld.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Weapons/Z1CombatFx.h"
#include "Weapons/Z1HeldItemComponent.h"
#include "Z1BodyComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Weapons/Z1HitMarker.h"

namespace
{
	/** the loops a recipe can show */
	bool Z1Crafting(z1::player::GestureKind Kind)
	{
		return Kind == z1::player::GestureKind::Craft || Kind == z1::player::GestureKind::Hew || Kind == z1::player::GestureKind::Forge;
	}

	/** camera space of the web client (x right, y up, z towards you, metres) to the camera component's (cm) */
	FVector Z1FromViewSpace(const z1::player::Vec3& V) { return FVector(-V.z, V.x, V.y) * 100.0; }
	/** the web client's x-up, y-left, z-roll rotation in YXZ order; mirroring into Unreal's axes flips each angle */
	FQuat Z1FromViewRotation(const z1::player::Vec3& R)
	{
		return FQuat(FVector::UpVector, -R.y) * FQuat(FVector::RightVector, -R.x) * FQuat(FVector::ForwardVector, R.z);
	}
	FVector Z1Game(const z1::player::Vec3& V) { return FVector(V.x, V.y, V.z); }
}

AZ1PlayerPawn::AZ1PlayerPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Feet"));
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
	Camera->bUsePawnControlRotation = false;

	Body = CreateDefaultSubobject<UZ1BodyComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	BodyItem = CreateDefaultSubobject<UZ1HeldItemComponent>(TEXT("BodyItem"));
	BodyItem->SetupAttachment(Body);

	Hands = CreateDefaultSubobject<USceneComponent>(TEXT("Hands"));
	Hands->SetupAttachment(Camera);
	Hands->SetRelativeScale3D(FVector(0.5));
	Grip = CreateDefaultSubobject<USceneComponent>(TEXT("Grip"));
	Grip->SetupAttachment(Hands);
	ViewItem = CreateDefaultSubobject<UZ1HeldItemComponent>(TEXT("ViewItem"));
	ViewItem->SetupAttachment(Grip);
	ViewItem->bHideStock = true;
	ViewItem->bCastShadows = false;

	Torch = CreateDefaultSubobject<USpotLightComponent>(TEXT("Torch"));
	Torch->SetupAttachment(RootComponent);
	Torch->SetUsingAbsoluteLocation(true);
	Torch->SetUsingAbsoluteRotation(true);
	Torch->Mobility = EComponentMobility::Movable;
	Torch->IntensityUnits = ELightUnits::Candelas;
	Torch->Intensity = 300.f;
	Torch->AttenuationRadius = 4600.f;
	Torch->OuterConeAngle = 26.4f;
	Torch->InnerConeAngle = 12.f;
	Torch->LightColor = FColor(255, 240, 216);
	Torch->SetVisibility(false);

	ArmRight = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ArmRight"));
	ArmRight->SetupAttachment(Hands);
	ArmLeft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ArmLeft"));
	ArmLeft->SetupAttachment(Hands);
	for (UStaticMeshComponent* Part : { ArmRight.Get(), ArmLeft.Get() }) Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

UZ1GameSubsystem* AZ1PlayerPawn::Game() const { return UZ1GameSubsystem::Get(this); }

void AZ1PlayerPawn::BeginPlay()
{
	Super::BeginPlay(); // registers this as Game.LocalPlayer

	Body->Build(FLinearColor(0.05f, 0.07f, 0.04f));
	Z1Characters::Load(TEXT("Characters"), TEXT("survivor_"), 8, SurvivorArt);
	ArmRight->SetStaticMesh(Z1Shapes::Arm());
	ArmLeft->SetStaticMesh(Z1Shapes::Arm());
	ArmRight->SetCastShadow(false);
	ArmLeft->SetCastShadow(false);
	ArmRight->SetMaterial(0, Z1Art::Color(ArmRight, FLinearColor(0.035f, 0.036f, 0.028f)));
	ArmLeft->SetMaterial(0, Z1Art::Color(ArmLeft, FLinearColor(0.035f, 0.036f, 0.028f)));

	UZ1GameSubsystem* State = Game();
	StandCamera();
	if (!State || !State->IsWorldLoaded()) // the subsystem has already logged why: without the map there is nothing to walk on
	{
		if (State) State->OnToast.Broadcast(TEXT("The map did not load. Run: node tools/unreal-export.mjs"), TEXT("warn"));
		return;
	}

	World = MakeUnique<z1::player::RulesWorld>(State->Rules());
	Play = MakeUnique<z1::player::Play>(World.Get());
	Play->random = []() { return static_cast<double>(FMath::FRand()) * 0.999999; };
	// axe on timber and the hammer belong to other folders
	Play->weighted = true;
	Play->strikeTimber = [this]() { return Game()->Melee(GetHeldItem()); };
	Play->hammerBlow = [this]() { return Game()->Melee(GetHeldItem()); };
	const FVector At = Z1Coords::ToGame(GetActorLocation());
	Play->motor.Place(At.X, At.Y, At.Z);
	ReadSettings();
	State->OnMessage.AddUObject(this, &AZ1PlayerPawn::HandleMessage);
	State->OnSent.AddUObject(this, &AZ1PlayerPawn::HandleSent);

	if (GEngine && GEngine->GameViewport)
	{
		Marker = SNew(SZ1HitMarker);
		GEngine->GameViewport->AddViewportWidgetContent(Marker.ToSharedRef(), 15);
	}
}

void AZ1PlayerPawn::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UZ1GameSubsystem* State = Game())
	{
		State->OnMessage.RemoveAll(this);
		State->OnSent.RemoveAll(this);
	}
	if (Marker.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Marker.ToSharedRef());
	Marker.Reset();
	Super::EndPlay(Reason);
}

void AZ1PlayerPawn::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	if (APlayerController* PC = Cast<APlayerController>(NewController))
	{
		AddTickPrerequisiteActor(PC); // look and keys are read after the controller has processed them
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
	}
}

void AZ1PlayerPawn::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	Input->BindAxis(TEXT("MoveForward"), this, &AZ1PlayerPawn::AxisForward);
	Input->BindAxis(TEXT("MoveRight"), this, &AZ1PlayerPawn::AxisRight);
	Input->BindAxis(TEXT("Turn"), this, &AZ1PlayerPawn::AxisTurn);
	Input->BindAxis(TEXT("LookUp"), this, &AZ1PlayerPawn::AxisLookUp);
	Input->BindAction(TEXT("Fire"), IE_Pressed, this, &AZ1PlayerPawn::OnFire);
	Input->BindAction(TEXT("Jump"), IE_Pressed, this, &AZ1PlayerPawn::OnJump);
	Input->BindAction(TEXT("Crouch"), IE_Pressed, this, &AZ1PlayerPawn::OnCrouch);
	Input->BindAction(TEXT("Crouch"), IE_Released, this, &AZ1PlayerPawn::OnCrouchUp);
	Input->BindAction(TEXT("Aim"), IE_Pressed, this, &AZ1PlayerPawn::OnAim);
	Input->BindAction(TEXT("View"), IE_Pressed, this, &AZ1PlayerPawn::OnView);
	Input->BindAction(TEXT("Shoulder"), IE_Pressed, this, &AZ1PlayerPawn::OnShoulder);
	Input->BindAction(TEXT("Reload"), IE_Pressed, this, &AZ1PlayerPawn::OnReload);
	Input->BindAction(TEXT("Shove"), IE_Pressed, this, &AZ1PlayerPawn::OnShove);
	Input->BindAction(TEXT("FireMode"), IE_Pressed, this, &AZ1PlayerPawn::OnFireMode);
	Input->BindAction(TEXT("Light"), IE_Pressed, this, &AZ1PlayerPawn::OnLight);
	Input->BindAction(TEXT("Hands"), IE_Pressed, this, &AZ1PlayerPawn::OnEmptyHands);
	Input->BindAction(TEXT("SlotNext"), IE_Pressed, this, &AZ1PlayerPawn::OnSlotNext);
	Input->BindAction(TEXT("SlotPrev"), IE_Pressed, this, &AZ1PlayerPawn::OnSlotPrev);
	Input->BindAction(TEXT("Slot1"), IE_Pressed, this, &AZ1PlayerPawn::OnSlot1);
	Input->BindAction(TEXT("Slot2"), IE_Pressed, this, &AZ1PlayerPawn::OnSlot2);
	Input->BindAction(TEXT("Slot3"), IE_Pressed, this, &AZ1PlayerPawn::OnSlot3);
	Input->BindAction(TEXT("Slot4"), IE_Pressed, this, &AZ1PlayerPawn::OnSlot4);
	Input->BindAction(TEXT("Slot5"), IE_Pressed, this, &AZ1PlayerPawn::OnSlot5);
	Input->BindAction(TEXT("Slot6"), IE_Pressed, this, &AZ1PlayerPawn::OnSlot6);
	Input->BindAction(TEXT("Interact"), IE_Pressed, this, &AZ1PlayerPawn::OnInteractDown);
	Input->BindAction(TEXT("Interact"), IE_Released, this, &AZ1PlayerPawn::OnInteractUp);
}

// mouse look, slowed while aiming; the controller turns, we read the result every frame
void AZ1PlayerPawn::AxisTurn(float Value)
{
	const float Aim = Play.IsValid() ? static_cast<float>(Play->motor.aimT) : 0.f;
	AddControllerYawInput(Value * Sensitivity * FMath::Lerp(1.f, AimSensitivity, Aim));
}
void AZ1PlayerPawn::AxisLookUp(float Value)
{
	const float Aim = Play.IsValid() ? static_cast<float>(Play->motor.aimT) : 0.f;
	AddControllerPitchInput((bInvert ? -Value : Value) * Sensitivity * FMath::Lerp(1.f, AimSensitivity, Aim));
}

// what the settings screen saved; anything it never wrote keeps the default
void AZ1PlayerPawn::ReadSettings()
{
	auto Text = [](const TCHAR* Key, const TCHAR* Fallback)
	{
		FString Value;
		return GConfig->GetString(TEXT("Z1.Settings"), Key, Value, GGameUserSettingsIni) && !Value.IsEmpty() ? Value : FString(Fallback);
	};
	auto Number = [&Text](const TCHAR* Key, const TCHAR* Fallback) { return FCString::Atof(*Text(Key, Fallback)); };
	Fov = Number(TEXT("fov"), TEXT("70"));
	Sensitivity = Number(TEXT("sens"), TEXT("1"));
	AimSensitivity = Number(TEXT("aim_sens"), TEXT("0.7"));
	bInvert = Number(TEXT("invert"), TEXT("0")) != 0.f;
	bToggleCrouch = Number(TEXT("toggle_crouch"), TEXT("1")) != 0.f;
	bToggleAim = Number(TEXT("toggle_aim"), TEXT("0")) != 0.f;
	if (!bToggleAim) bAimLatched = false;
	if (!Play.IsValid()) return;
	Play->headBob = Number(TEXT("head_bob"), TEXT("1"));
	const FString View1 = Text(TEXT("view"), TEXT("third"));
	if (View1 != SavedView) Play->motor.firstPersonView = View1 == TEXT("first");
	SavedView = View1;
	const FString Shoulder = Text(TEXT("shoulder"), TEXT("right"));
	if (Shoulder != SavedShoulder) Play->motor.shoulder = Shoulder == TEXT("left") ? -1 : 1;
	SavedShoulder = Shoulder;
}

void AZ1PlayerPawn::OnJump() { if (Play.IsValid()) Play->Jump(); }
void AZ1PlayerPawn::OnCrouch()
{
	if (Play.IsValid() && (bToggleCrouch || !Play->motor.crouch)) Play->ToggleCrouch();
}
// "hold to crouch": letting go stands up
void AZ1PlayerPawn::OnCrouchUp()
{
	if (Play.IsValid() && !bToggleCrouch && Play->motor.crouch) Play->ToggleCrouch();
}
void AZ1PlayerPawn::OnView() { if (Play.IsValid()) Play->ToggleView(); }
void AZ1PlayerPawn::OnShoulder() { if (Play.IsValid()) Play->SwapShoulder(); }
void AZ1PlayerPawn::OnReload() { if (Play.IsValid()) Play->Reload(); }
void AZ1PlayerPawn::OnShove() { if (Play.IsValid()) Play->Shove(); }
void AZ1PlayerPawn::OnFireMode() { if (Play.IsValid()) Play->ToggleFireMode(); }
void AZ1PlayerPawn::OnLight() { if (Play.IsValid()) Play->ToggleLight(); }
void AZ1PlayerPawn::OnEmptyHands() { if (Play.IsValid()) Play->EmptyHands(); }
void AZ1PlayerPawn::OnSlotNext() { if (Play.IsValid()) Play->Wheel(1); }
void AZ1PlayerPawn::OnSlotPrev() { if (Play.IsValid()) Play->Wheel(-1); }
void AZ1PlayerPawn::OnSlot1() { if (Play.IsValid()) Play->Equip(0); }
void AZ1PlayerPawn::OnSlot2() { if (Play.IsValid()) Play->Equip(1); }
void AZ1PlayerPawn::OnSlot3() { if (Play.IsValid()) Play->Equip(2); }
void AZ1PlayerPawn::OnSlot4() { if (Play.IsValid()) Play->Equip(3); }
void AZ1PlayerPawn::OnSlot5() { if (Play.IsValid()) Play->Equip(4); }
void AZ1PlayerPawn::OnSlot6() { if (Play.IsValid()) Play->Equip(5); }
void AZ1PlayerPawn::OnInteractDown() { if (UZ1GameSubsystem* State = Game()) State->Interact(true); }
void AZ1PlayerPawn::OnInteractUp() { if (UZ1GameSubsystem* State = Game()) State->Interact(false); }

void AZ1PlayerPawn::ReadLook()
{
	if (!GetController()) return;
	const FRotator Look = GetControlRotation();
	Play->motor.yaw = Z1Coords::YawToGame(Look.Yaw);
	Play->motor.pitch = FMath::Clamp(FMath::DegreesToRadians(FRotator::NormalizeAxis(Look.Pitch)), -1.35, 1.3);
}

void AZ1PlayerPawn::WriteLook()
{
	if (AController* Driver = GetController()) Driver->SetControlRotation(Z1Coords::Rot(Play->motor.yaw, Play->motor.pitch));
}

FVector AZ1PlayerPawn::GetGamePos() const
{
	return Play.IsValid() ? FVector(Play->motor.body.x, Play->motor.body.y, Play->motor.body.z) : Super::GetGamePos();
}

void AZ1PlayerPawn::SetGamePos(const FVector& GamePos)
{
	Super::SetGamePos(GamePos);
	if (Play.IsValid()) Play->motor.Place(GamePos.X, GamePos.Y, GamePos.Z);
	StandCamera();
}

double AZ1PlayerPawn::GetGameYaw() const { return Play.IsValid() ? Play->motor.yaw : Super::GetGameYaw(); }
double AZ1PlayerPawn::GetGamePitch() const { return Play.IsValid() ? Play->motor.pitch : Super::GetGamePitch(); }
FString AZ1PlayerPawn::GetHeldItem() const { return Play.IsValid() ? FString(UTF8_TO_TCHAR(Play->hands.item.c_str())) : FString(); }
bool AZ1PlayerPawn::IsAiming() const { return Play.IsValid() && Play->motor.aim; }
int32 AZ1PlayerPawn::GetAmmo() const { return Play.IsValid() ? Play->ammo : 0; }
float AZ1PlayerPawn::GetSpread() const { return Play.IsValid() ? static_cast<float>(Play->hands.spread) : 0.f; }

void AZ1PlayerPawn::AddShake(double Amount)
{
	if (Play.IsValid()) Play->motor.shake = FMath::Min(1.6, Play->motor.shake + Amount);
}

void AZ1PlayerPawn::SetCarried(double Slow, bool bHandsBusy, double Load)
{
	if (!Play.IsValid()) return;
	Play->extraSlow = Slow;
	Play->handsBusy = bHandsBusy;
	Play->motor.load = Load;
}

bool AZ1PlayerPawn::GetViewRay(FVector& OutStart, FVector& OutDir) const
{
	if (!Play.IsValid()) return false;
	OutStart = Z1Game(Play->cam.pos);
	OutDir = Z1Game(Play->cam.dir);
	return true;
}

bool AZ1PlayerPawn::ActionHeld(const APlayerController& PC, const TCHAR* Action)
{
	TArray<FInputActionKeyMapping> Mapped;
	UInputSettings::GetInputSettings()->GetActionMappingByName(Action, Mapped);
	for (const FInputActionKeyMapping& Mapping : Mapped)
		if (PC.IsInputKeyDown(Mapping.Key)) return true;
	return false;
}

void AZ1PlayerPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Play.IsValid())
	{
		StandCamera();
		return;
	}
	const double Delta = FMath::Min(static_cast<double>(DeltaSeconds), 0.25);
	const APlayerController* PC = Cast<APlayerController>(GetController());
	SettingsAge += DeltaSeconds;
	if (SettingsAge > 0.5f) { SettingsAge = 0.f; ReadSettings(); }
	if (Play->dead) bAimLatched = false;
	Play->fov = Fov;
	ReadLook();

	z1::player::PlayInput Input;
	Input.active = PC && !PC->bShowMouseCursor;
	if (Input.active)
	{
		Input.mx = MoveRight;
		Input.mz = MoveForward;
		// whatever keys and buttons the settings screen has given these
		Input.sprint = ActionHeld(*PC, TEXT("Sprint"));
		Input.aim = bToggleAim ? bAimLatched : ActionHeld(*PC, TEXT("Aim"));
		Input.fire = ActionHeld(*PC, TEXT("Fire"));
		Input.pressed = bFirePressed;
	}
	bFirePressed = false;

	Around.clear();
	if (BodiesProvider) BodiesProvider(Around);
	Play->viewTime = ViewTimeProvider ? ViewTimeProvider() : 0.0;
	Play->Frame(Delta, Input, Around);
	WriteLook(); // recoil moved the aim
	Drain();     // noises and effects, and what the camera should feel of them
	UpdateFeel(Delta);
	UpdateGesture(Delta);
	Draw(Delta);
}

// the camera is placed on its own, so until the rules drive it, keep it at head height and not at the world's
// origin, which is under the map
void AZ1PlayerPawn::StandCamera()
{
	if (Camera) Camera->SetWorldLocationAndRotation(GetActorLocation() + FVector(0.0, 0.0, 162.0), GetController() ? GetControlRotation() : GetActorRotation());
}

void AZ1PlayerPawn::Sound(const TCHAR* Name, const FVector& GamePos)
{
	if (UZ1GameSubsystem* State = Game()) State->OnLocalSound.Broadcast(FString(Name), GamePos);
}

// the lean, the shoves and the pause of a blade (Rules/Z1Feel); it moves only the picture
void AZ1PlayerPawn::UpdateFeel(double DeltaSeconds)
{
	const z1::player::Motor& Motor = Play->motor;
	const z1::player::Vec2 Ahead = z1::player::Forward(Motor.yaw), Right = z1::player::RightOf(Motor.yaw);
	z1::player::FeelIn In;
	In.forward = Motor.vx * Ahead.x + Motor.vz * Ahead.z;
	In.right = Motor.vx * Right.x + Motor.vz * Right.z;
	In.yawRate = DeltaSeconds > 0 ? z1::player::WrapAngle(Motor.yaw - LastYaw) / DeltaSeconds : 0;
	LastYaw = Motor.yaw;
	In.aim = Motor.aimT;
	In.running = Motor.moveState == z1::Mv::RUN;
	In.grounded = Motor.grounded;
	In.thirdPerson = !Play->cam.firstPerson;
	In.motion = Play->dead ? 0 : Play->headBob;
	Felt = Feeling.Update(DeltaSeconds, In);
}

// what the rules decided this frame: messages for the server, then noises and effects
void AZ1PlayerPawn::Drain()
{
	UZ1GameSubsystem* State = Game();
	for (const z1::player::OutMsg& Out : Play->out)
	{
		TSharedPtr<FJsonObject> Message;
		if (State && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString(UTF8_TO_TCHAR(Out.json.c_str()))), Message) && Message.IsValid())
			State->Send(FString(UTF8_TO_TCHAR(Out.type.c_str())), Message);
	}
	Play->out.clear();

	const FVector At = GetGamePos();
	for (const z1::player::Feedback& Event : Play->feedback)
	{
		const std::string& Id = Event.item;
		const z1::player::ItemDef* Def = Id.empty() ? nullptr : z1::player::FindItem(Id);
		switch (Event.kind)
		{
		case z1::player::Feedback::Step:
			Feeling.Footfall(Play->motor.moveState == z1::Mv::RUN);
			Sound(World->IsIndoor(Play->motor.body.node) ? TEXT("step_wood") : TEXT("step_dirt"), At);
			break;
		case z1::player::Feedback::Land: Feeling.Land(Event.value); Sound(TEXT("land"), At); break;
		case z1::player::Feedback::Jumped: Sound(TEXT("loot"), At); break;
		case z1::player::Feedback::Vaulted:
			Sound(TEXT("vault"), At);
			Gesture.Start(z1::player::GestureKind::Vault); // hands on the sill
			BodySwing.Stop();
			break;
		case z1::player::Feedback::Dry:
		case z1::player::Feedback::Jam: Sound(TEXT("dry"), At); break;
		case z1::player::Feedback::ReloadStarted: Sound(TEXT("reload"), At); LastReload = 0; break;
		case z1::player::Feedback::Thrown: Sound(Id == "grenade" ? TEXT("pin") : TEXT("swing_mid"), At); break;
		case z1::player::Feedback::Swung:
		{
			if (Gesture.Active() && !Gesture.Stopping()) break; // the gesture whooshes when the tool starts to come round
			Feeling.Swing(Event.value);
			BodySwing.Start(z1::player::SwingGesture(Def), Event.value);
			const bool bHeavy = Def && Def->Is("melee") && Def->rate >= 0.9;
			const bool bLight = !Def || !Def->Is("melee") || Def->reach < 1.8;
			Sound(bHeavy ? TEXT("swing_heavy") : bLight ? TEXT("swing_light") : TEXT("swing_mid"), At);
			break;
		}
		case z1::player::Feedback::UseStarted:
			Sound(Def && Def->Is("drink") ? TEXT("drink") : Def && Def->Is("food") ? TEXT("eat") : TEXT("bandage"), At);
			break;
		case z1::player::Feedback::Shot:
		{
			if (Def) Feeling.Shot(Def->recoil, FMath::FRandRange(-1.f, 1.f));
			if (Def)
			{
				FString Noise = UTF8_TO_TCHAR(Def->noise);
				if (Event.suppressed) Noise += TEXT("_suppressed");
				Sound(*Noise, At);
			}
			if (AZ1CombatFx* Fx = Cast<AZ1CombatFx>(UGameplayStatics::GetActorOfClass(this, AZ1CombatFx::StaticClass())))
			{
				const UZ1HeldItemComponent* Item = Play->cam.firstPerson ? ViewItem.Get() : BodyItem.Get();
				Fx->OwnShot(Z1Coords::ToGame(Item->MuzzleLocation()), Z1Game(Event.to), Event.suppressed, Id == "bow", Event.hitSomething && !Event.onBody);
			}
			break;
		}
		case z1::player::Feedback::HitMark:
			HitAt = Play->t;
			bHitStrong = Event.head || Event.kill;
			View.Hit(Event.melee ? 1.0 : 0.25);
			Feeling.Hit(Event.melee, Event.head, Event.kill);
			bHitLegs = Event.legs;
			bHitPlaced = Event.hasPoint;
			if (Event.hasPoint) HitPoint = Z1Coords::ToUE(Z1Game(Event.to));
			if (Event.melee && BodySwing.Active())
			{
				// whichever body the eye is nearest to took the blow
				double Nearest = 9.0;
				for (const z1::player::Target& Other : Around)
					Nearest = FMath::Min(Nearest, Glance(Other.x, Other.y, Other.z, Other.h, Other.r));
				BodySwing.Strike(Event.head || Event.kill || Nearest > 8.0 ? 0.0 : Nearest * 0.8); // a killing blow always goes in
			}
			Sound(Event.kill ? TEXT("hit_kill") : TEXT("hit_tick"), At);
			if (Event.melee) Sound(TEXT("smack"), At);
			break;
		case z1::player::Feedback::Hurt: Sound(TEXT("hurt"), At); break;
		case z1::player::Feedback::Blocked:
			Feeling.Hit(true, false, false); // the arms take it: the same stop as a blow that lands
			View.Hit(.8);
			Sound(TEXT("smack"), At);
			break;
		case z1::player::Feedback::Notice:
			if (State) State->OnToast.Broadcast(FString(UTF8_TO_TCHAR(Event.text.c_str())), FString(TEXT("warn")));
			break;
		default: break;
		}
	}
	Play->feedback.clear();
}

void AZ1PlayerPawn::Draw(double DeltaSeconds)
{
	const z1::player::CameraOut& Cam = Play->cam;
	const z1::player::Motor& Motor = Play->motor;

	// the camera leans, dips and jolts with the fight (Rules/Z1Feel) and with the work (Rules/Z1Gesture).
	// Only the picture: the aim stays where the mouse put it
	const z1::player::GesturePose Pose = Gesture.Pose();
	const double Weight = Gesture.Weight();
	const double Motion2 = Play->dead ? 0.0 : FMath::Clamp(static_cast<double>(Play->headBob), 0.0, 1.0) * (Cam.firstPerson ? 1.0 : 0.3);
	double Roll = Pose.camRoll * Weight + Gesture.ShakeRoll();
	if (Play->handsBusy && !bDragging && Cam.firstPerson) Roll += FMath::Sin(Motor.bobPh) * 0.8 * Motor.bobA; // a log sways you
	const FRotator Extra((Pose.camPitch * Weight - Gesture.ShakePitch()) * Motion2, Pose.camYaw * Weight * Motion2, Roll * Motion2);
	const FVector Down(0.0, 0.0, Pose.camDrop * Weight * Motion2 * Z1Coords::CM);
	FRotator Look = Z1Coords::Rot(Cam.yaw, Cam.pitch);
	Look.Roll = static_cast<float>(Felt.roll);
	const FRotationMatrix Axes(Look);
	const FVector Shift = (Axes.GetScaledAxis(EAxis::X) * Felt.forward + Axes.GetScaledAxis(EAxis::Y) * Felt.right + Axes.GetScaledAxis(EAxis::Z) * Felt.up) * 100.0;
	Camera->SetWorldLocationAndRotation(Z1Coords::ToUE(Z1Game(Cam.pos)) + Shift - Down, Look.Quaternion() * Extra.Quaternion());

	// the game's fov is vertical (three.js); Unreal's is horizontal
	float Aspect = 16.f / 9.f;
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		int32 Width = 0, Height = 0;
		PC->GetViewportSize(Width, Height);
		if (Width > 0 && Height > 0) Aspect = static_cast<float>(Width) / static_cast<float>(Height);
	}
	Camera->SetFieldOfView(FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(static_cast<float>(Cam.fov + Felt.fov)) * 0.5f) * Aspect)));

	SetActorLocationAndRotation(Z1Coords::ToUE(Z1Game(Cam.body)), FRotator(0.0, Z1Coords::YawToUE(Motor.yaw), 0.0));
	const FString Item = Play->handsBusy ? FString() : GetHeldItem();
	const bool bFirst = Cam.firstPerson && !Play->dead;
	Body->SetVisibility(!Cam.firstPerson && SurvivorArt.Num() == 0, true);
	if (!Cam.firstPerson) DrawBody(Item, DeltaSeconds);
	else if (Survivor.Component)
	{
		Survivor.Component->SetVisibility(false);
		if (Posed.Shown) Posed.Shown->SetVisibility(false);
	}

	Hands->SetVisibility(bFirst, true);
	BodyItem->SetVisibility(!Cam.firstPerson, true);
	if (bFirst) DrawHands(DeltaSeconds, Item);
	else View.Hide();

	// the flashlight: from the shoulder of the body, or from just under the eye in first person
	const bool bLit = Motor.light && !Play->dead;
	Torch->SetVisibility(bLit);
	if (bLit)
	{
		const z1::player::Vec2 Right = z1::player::RightOf(Cam.yaw), Ahead = z1::player::Forward(Cam.yaw);
		const z1::player::Vec3 From = Cam.firstPerson ? z1::player::Vec3{ Cam.pos.x, Cam.pos.y - .12, Cam.pos.z }
			: z1::player::Vec3{ Cam.body.x, Cam.body.y + (Motor.crouch ? 0.92 : 1.42), Cam.body.z };
		Torch->SetWorldLocationAndRotation(Z1Coords::ToUE(From.x + Right.x * .2 + Ahead.x * .32, From.y, From.z + Right.z * .2 + Ahead.z * .32), Z1Coords::Rot(Cam.yaw, Cam.pitch));
	}

	if (Marker.IsValid())
	{
		Marker->bShowMark = !Play->dead && Play->t - HitAt < (bHitStrong ? 0.35 : 0.18);
		Marker->bMarkStrong = bHitStrong;
		Marker->bMarkLegs = bHitLegs;
		// the path of a throw being aimed
		Marker->Arc.Reset();
		if (const APlayerController* PC = Play->arc.empty() ? nullptr : Cast<APlayerController>(GetController()))
		{
			int32 Width = 0, Height = 0;
			PC->GetViewportSize(Width, Height);
			for (size_t I = 1; I < Play->arc.size() && Width > 0 && Height > 0; ++I)
			{
				FVector2D Screen;
				if (PC->ProjectWorldLocationToScreen(Z1Coords::ToUE(Z1Game(Play->arc[I])), Screen))
					Marker->Arc.Add(FVector2D(Screen.X / Width, Screen.Y / Height));
			}
		}
		// a dot where the round landed, while the marker shows
		Marker->bShowSpot = false;
		if (const APlayerController* PC = bHitPlaced ? Cast<APlayerController>(GetController()) : nullptr)
		{
			FVector2D Screen;
			int32 Width = 0, Height = 0;
			PC->GetViewportSize(Width, Height);
			if (Width > 0 && Height > 0 && PC->ProjectWorldLocationToScreen(HitPoint, Screen))
			{
				Marker->bShowSpot = true;
				Marker->Spot = FVector2D(Screen.X / Width, Screen.Y / Height);
			}
		}
	}
}

void AZ1PlayerPawn::DrawBody(const FString& Item, double DeltaSeconds)
{
	const z1::player::Motor& Motor = Play->motor;
	const z1::player::GesturePose Pose = Gesture.Pose();
	const z1::player::ItemDef* Def = Item.IsEmpty() ? nullptr : z1::player::FindItem(TCHAR_TO_UTF8(*Item));

	z1::player::RigInput In;
	In.speed = Motor.speed;
	In.phase = Motor.bobPh;
	In.crouch = CrouchSmooth;
	In.pitch = Motor.pitch;
	In.kind = z1::player::PoseKindOf(Def);
	In.aim = Motor.aim;
	In.carrying = Play->handsBusy && !bDragging;
	In.down = Play->dead;
	In.reload = ReloadT();
	// your melee swing moves the body when nothing else does
	const z1::player::GesturePose Swung = BodySwing.Pose();
	const bool bJob = Gesture.Active();
	const z1::player::GesturePlayer& Doing = bJob ? Gesture : BodySwing;
	if (Doing.Active() && !Play->dead)
	{
		In.gesture = bJob ? &Pose : &Swung;
		In.weight = Doing.Weight();
		In.gestureLeft = Doing.Def().useLeft;
		In.leftOnTool = Doing.Def().leftOnTool;
		In.keepRight = Doing.Def().keepRight;
	}
	const z1::player::Rig Rig = z1::player::BuildRig(In);
	BodyItem->SetItem(GestureItem(Item));
	if (SurvivorArt.Num() > 0) DrawSurvivor(In, Rig, DeltaSeconds);
	else
	{
		Body->Pose(Rig);
		BodyItem->SetRelativeLocationAndRotation(UZ1BodyComponent::Local(Rig.handR), UZ1BodyComponent::ItemRotation(Rig.tool));
	}
}

// the same survivor the others see you as: the clip for how you move, the gesture laid over it
void AZ1PlayerPawn::DrawSurvivor(const z1::player::RigInput& In, const z1::player::Rig& Rig, double DeltaSeconds)
{
	const UZ1GameSubsystem* State = Game();
	if (!State || SurvivorArt.Num() == 0) return;
	const int32 Index = FMath::Abs(State->MyId) % SurvivorArt.Num();
	if (!Survivor.Component || Survivor.Art != Index)
	{
		Z1Characters::Wear(this, Survivor, SurvivorArt, Index);
	}
	const z1::player::Motor& Motor = Play->motor;
	const char* Clip = z1::art::SurvivorClip(static_cast<uint8>(Play->Anim()), static_cast<uint8>(Motor.crouch ? z1::Af::CROUCH : 0), static_cast<float>(Motor.speed));
	// a gesture does its own work and swinging: under it the body just stands
	if (In.gesture && (FCStringAnsi::Strcmp(Clip, "work") == 0 || FCStringAnsi::Strcmp(Clip, "melee") == 0)) Clip = "idle";
	const float Seconds = Z1Characters::Length(SurvivorArt, Survivor.Art, Clip);
	if (Seconds > 0.f) SurvivorPhase = FMath::Frac(SurvivorPhase + static_cast<float>(DeltaSeconds) / Seconds);
	Z1Characters::Pose(Survivor, SurvivorArt, Clip, Play->dead ? 1.f : SurvivorPhase);
	Survivor.Component->SetRelativeRotation(FRotator(0.0, Z1Characters::MeshYaw(), 0.0));

	z1::player::RigInput Plain = In;
	Plain.gesture = nullptr;
	Plain.weight = 0;
	Plain.carrying = false;
	Plain.reload = -1;
	Z1SurvivorPose::Update(this, Posed, Survivor.Component, z1::player::BuildRig(Plain), Rig, z1::player::ArmsOf(In), In.gesture != nullptr, true);

	FVector Hand;
	if (Z1SurvivorPose::HandR(Posed, Survivor.Component, Hand))
	{
		BodyItem->SetWorldLocation(Hand);
		BodyItem->SetRelativeRotation(UZ1BodyComponent::ItemRotation(Rig.tool));
	}
	else BodyItem->SetRelativeLocationAndRotation(UZ1BodyComponent::Local(Rig.handR), UZ1BodyComponent::ItemRotation(Rig.tool));
}

double AZ1PlayerPawn::ReloadT() const
{
	const z1::player::Hands& Held = Play->hands;
	const z1::player::ItemDef* Def = Held.Def();
	return !Play->handsBusy && Held.reloadT > 0 && Def && Held.reloadDur > 0 ? 1 - Held.reloadT / Held.reloadDur : -1; // one shell or one magazine
}

FString AZ1PlayerPawn::GestureItem(const FString& Item) const
{
	if (!Gesture.Active() || Gesture.Weight() < 0.3) return Item;
	const z1::player::GestureDef& Now = Gesture.Def();
	if (Now.hideItem) return FString();
	if (!Now.tool) return Item;
	// an axe job keeps the axe you hold; hammering by E with a rifle out shows the hammer
	const FString Tool(UTF8_TO_TCHAR(Now.tool));
	const z1::player::ItemDef* Def = Item.IsEmpty() ? nullptr : z1::player::FindItem(TCHAR_TO_UTF8(*Item));
	const bool bFits = Def && (Tool == TEXT("axe") ? Def->chop : Tool == TEXT("knife") ? Def->Is("melee") && Def->reach < 1.8 : Def->build);
	return bFits ? Item : Tool;
}

void AZ1PlayerPawn::DrawHands(double DeltaSeconds, const FString& Item)
{
	const z1::player::Motor& Motor = Play->motor;
	const z1::player::Hands& Held = Play->hands;
	const z1::player::ItemDef* Def = Held.Def();
	const bool bCarry = Play->handsBusy && !bDragging;
	const FString Shown = GestureItem(Item);
	ViewItem->SetItem(Shown);
	View.top = FMath::Max(0.02, ViewItem->TopMetres());
	View.tip = FMath::Max(0.05, ViewItem->TipMetres());

	z1::player::ViewState Now;
	Now.item = TCHAR_TO_UTF8(*Item);
	Now.t = Play->t - Felt.lag; // a blade that bites holds still for a moment
	Now.yaw = Play->cam.yaw;
	Now.pitch = Play->cam.pitch;
	Now.aim = Motor.aimT;
	Now.run = Motor.moveState == z1::Mv::RUN && !Motor.aim ? 1 : 0;
	Now.bob = Motor.bobA;
	Now.bobPh = Motor.bobPh;
	Now.shotAt = Play->shotAt;
	Now.swingAt = Gesture.Active() && !Gesture.Stopping() ? -9 : Play->swingAt; // a gesture replaces the plain swing
	Now.swingDur = Play->swingDur;
	Now.reload = !bCarry && Held.reloadT > 0 && Def && Held.reloadDur > 0 ? 1 - Held.reloadT / Held.reloadDur : -1;
	Now.guard = Play->guard && !bCarry && !Gesture.Active() ? 1 : 0;
	Now.use = Play->busy.active && Play->busy.anim == z1::Anim::USE ? Play->busy.t / Play->busy.dur : Held.useT > 0 ? Held.useT / Held.UseTime() : 0;
	Now.block = bCarry || Gesture.Active() ? 0 : Play->WallAhead();
	// and nothing else in the hands moves while a blade bites
	const double Still = Felt.lag - LastLag > 0 ? 0.15 : 1.0;
	LastLag = Felt.lag;
	z1::player::ViewPose Pose = View.Update(DeltaSeconds * Still, Now);

	const bool bTwo = Pose.kind == z1::player::PoseKind::Long || Pose.kind == z1::player::PoseKind::Short;
	const bool bFist = Pose.kind == z1::player::PoseKind::Fist;
	if (bCarry)
	{
		// the right hand up on the load, riding with the stride
		const double Bob = Motor.bobA, Ph = Motor.bobPh;
		Pose.p = { .30 + FMath::Sin(Ph) * .012 * Bob, .00 + FMath::Sin(Ph * 2) * .016 * Bob, -.29 };
		Pose.r = { .5, .1, 0 };
	}

	if (!Gesture.Active())
	{
		// a plain swing bites or glances too
		const z1::player::GesturePose After = BodySwing.Aftermath();
		Pose.p = { Pose.p.x + After.grip.x, Pose.p.y + After.grip.y, Pose.p.z + After.grip.z };
		Pose.r = { Pose.r.x + After.rot.x, Pose.r.y + After.rot.y, Pose.r.z + After.rot.z };
	}
	FTransform GripAt(Z1FromViewRotation(Pose.r), Z1FromViewSpace(Pose.p));
	const FTransform Rest = GripAt;
	const double Weight = Gesture.Weight();
	const z1::player::GesturePose Act = Gesture.Pose();
	if (Weight > 0 && !Gesture.Def().keepRight)
	{
		const FTransform Target(Z1FromViewRotation(Act.rot), Z1FromViewSpace(Act.grip));
		GripAt = FTransform(FQuat::Slerp(GripAt.GetRotation(), Target.GetRotation(), Weight), FMath::Lerp(GripAt.GetLocation(), Target.GetLocation(), Weight));
	}
	Grip->SetRelativeTransform(GripAt);

	// real arms are one piece with their hands: turned with the tool they would swing through the camera, so
	// during a gesture they swing from the shoulder to where the grip went, and the tool turns in the hand
	FQuat ArmsTurn = FQuat::Identity;
	if (Weight > 0 && !Gesture.Def().keepRight)
	{
		const FVector Shoulder = Z1FromViewSpace({ .21, -.4, .02 }); // where Tools/art/build_arms.py puts it
		const FQuat Swung = FQuat::FindBetweenVectors(Rest.GetLocation() - Shoulder, GripAt.GetLocation() - Shoulder);
		const FQuat Want = FQuat::Slerp(GripAt.GetRotation(), Swung * Rest.GetRotation(), Weight);
		ArmsTurn = GripAt.GetRotation().Inverse() * Want;
	}
	ViewItem->TurnArms(ArmsTurn);

	// forearms run from below the picture to the hands; the left hand goes where the item or the job needs it
	auto OnItem = [&GripAt](const z1::player::Vec3& Local) { return GripAt.TransformPosition(Z1FromViewSpace(Local)); };
	Reach(ArmRight, Z1FromViewSpace({ .3, -.55, .12 }), OnItem({ 0, -.01, .02 }));

	const bool bBaseLeft = !bCarry && (bTwo || bFist);
	FVector To = Z1FromViewSpace({ -.26, -.55, -.22 }); // out of sight
	if (bBaseLeft)
	{
		To = bFist ? Z1FromViewSpace(Pose.fistL)
			: OnItem(Pose.kind == z1::player::PoseKind::Long ? z1::player::Vec3{ -.012, -.02, -FMath::Min(.32, View.tip * .55) } : z1::player::Vec3{ -.035, -.045, .01 });
	}
	bool bLeft = bBaseLeft;
	// reloading: the left hand goes down for the next magazine or shells and brings them up
	if (bLeft && bTwo && Now.reload >= 0) To = FMath::Lerp(To, Z1FromViewSpace({ -.2, -.5, -.28 }), z1::player::ReloadReach(Now.reload));
	if (Weight > 0 && (Gesture.Def().leftOnTool || Gesture.Def().useLeft))
	{
		const FVector Want = Gesture.Def().leftOnTool ? GripAt.TransformPosition(FVector(17.0, -2.0, 0.0)) : Z1FromViewSpace(Act.left);
		To = FMath::Lerp(To, Want, Weight);
		bLeft = bLeft || Weight > 0.05;
	}
	else if (Weight > 0.5) bLeft = false;
	ArmLeft->SetVisibility(bLeft);
	if (bLeft) Reach(ArmLeft, Z1FromViewSpace({ -.26, -.6, .15 }), To);
	// real arms come posed around the item (Weapons/Z1HeldItemComponent); the placeholder ones then step aside
	if (ViewItem->HasArms())
	{
		ArmRight->SetVisibility(false);
		ArmLeft->SetVisibility(false);
	}
	else ArmRight->SetVisibility(true);
}

bool AZ1PlayerPawn::GetCarryFrame(FTransform& Out) const
{
	if (!Play.IsValid()) return false;
	const z1::player::Motor& Motor = Play->motor;
	const z1::player::GesturePose Pose = Gesture.Pose();
	const double Weight = Gesture.Weight(), Bob = Motor.bobA, Ph = Motor.bobPh;
	const double Low = Pose.carry * Weight;              // still on its way up from the ground
	const z1::player::Vec2 Side = z1::player::RightOf(CarryYaw);
	const double Off = 0.3 + FMath::Sin(Ph) * 0.015 * Bob;
	// a little lower in first person, so it rides beside your eye instead of across it
	const double Y = Motor.body.y + (Play->cam.firstPerson ? 1.47 : 1.55) - CrouchSmooth * 0.45 + FMath::Abs(FMath::Sin(Ph)) * 0.05 * Bob - Low;
	const FRotator Turn(FMath::Sin(Ph * 2) * 1.5 * Bob - Low * 14.0, Z1Coords::YawToUE(CarryYaw), FMath::Sin(Ph) * 2.5 * Bob + Low * 8.0);
	Out = FTransform(Turn, Z1Coords::ToUE(Motor.body.x + Side.x * Off, Y, Motor.body.z + Side.z * Off));
	return true;
}

void AZ1PlayerPawn::StartGesture(z1::player::GestureKind Kind, double Seconds)
{
	UZ1GameSubsystem* State = Game();
	if (!State || !Play.IsValid() || Play->dead) return;
	Gesture.Start(Kind, Seconds);
	GestureStartedAt = GetWorld()->GetTimeSeconds();
	// what the server says this blow sounded like arrives early: it waits for the tool to get there
	State->LocalImpactAt = GestureStartedAt + Gesture.ImpactIn();
}

// what we ask the server to do is what the body is about to do
void AZ1PlayerPawn::HandleSent(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	using z1::player::GestureKind;
	UZ1GameSubsystem* State = Game();
	if (!State || !Play.IsValid() || Play->dead) return;
	auto Text = [&Message](const TCHAR* Name)
	{
		FString Value;
		if (Message.IsValid()) Message->TryGetStringField(Name, Value);
		return Value;
	};
	const z1::player::ItemDef* Held = Play->hands.Def();
	const double Swing = Held && Held->chop ? Held->rate : 1.0; // an axe job takes as long as the axe needs

	if (Type == TEXT("tcut"))
	{
		const FString Mode = Text(TEXT("m"));
		StartGesture(Mode == TEXT("split") ? GestureKind::Split : Mode == TEXT("spike") ? GestureKind::Whittle
			: (Mode == TEXT("door") || Mode == TEXT("window")) ? GestureKind::Cleave : GestureKind::CrossCut, Swing);
	}
	else if (Type == TEXT("interact") && Text(TEXT("kind")) == TEXT("tree"))
	{
		double Id = -1;
		ChopTree = Message.IsValid() && Message->TryGetNumberField(TEXT("id"), Id) ? static_cast<int32>(Id) : -1;
		StartGesture(GestureKind::Fell, Swing);
	}
	else if (Type == TEXT("interact") && (Text(TEXT("kind")) == TEXT("corpse") || Text(TEXT("kind")) == TEXT("car") || Text(TEXT("kind")) == TEXT("event"))) StartGesture(GestureKind::Search, 0);
	else if (Type == TEXT("interact") && Text(TEXT("kind")) == TEXT("loot")) StartGesture(GestureKind::PickUp, 0);
	else if (Type == TEXT("tsled"))
	{
		const FString Do = Text(TEXT("do"));
		if (Do == TEXT("make") || Do == TEXT("load")) StartGesture(GestureKind::Lay, 0.62);
		else if (Do == TEXT("take")) StartGesture(GestureKind::TakeBack);
		else if (Do == TEXT("grab")) StartGesture(GestureKind::PickUp, 0);
		else if (Do == TEXT("break")) StartGesture(GestureKind::Pry);
		else Gesture.Stop();
	}
	else if (Type == TEXT("tbrace")) StartGesture(GestureKind::Hammer, 0.6);
	else if (Type == TEXT("hammer") || Type == TEXT("tfix")) StartGesture(GestureKind::Hammer, 0.45);
	else if (Type == TEXT("demolish")) StartGesture(GestureKind::Pry);
	else if (Type == TEXT("tdoor") || (Type == TEXT("interact") && Text(TEXT("kind")) == TEXT("door"))) StartGesture(GestureKind::Push);
	else if (Type == TEXT("interact") && Text(TEXT("kind")) == TEXT("struct")) StartGesture(Play->handsBusy ? GestureKind::Lay : GestureKind::Push);
	else if (Type == TEXT("tplan") || Type == TEXT("tunplan")) StartGesture(GestureKind::MarkOut);
	else if (Type == TEXT("attach")) StartGesture(GestureKind::Fit);
	else if (Type == TEXT("drop") || Type == TEXT("store")) StartGesture(GestureKind::PickUp);
	else if (Type == TEXT("tplace"))
	{
		const TSharedPtr<FJsonObject>* Piece = nullptr;
		FString Wood;
		if (Message.IsValid() && Message->TryGetObjectField(TEXT("p"), Piece)) (*Piece)->TryGetStringField(TEXT("k"), Wood);
		StartGesture(GestureKind::Lay, Wood == TEXT("plank") ? 0.48 : 0.62);
	}
	else if (Type == TEXT("tpick")) StartGesture(GestureKind::Shoulder, Play->handsBusy ? 0.55 : 0.72);
	else if (Type == TEXT("tdrop")) StartGesture(Message.IsValid() && Message->HasField(TEXT("v")) ? GestureKind::Throw : GestureKind::Drop);
	else if (Type == TEXT("ttake")) StartGesture(GestureKind::TakeBack);
	else if (Type == TEXT("build")) StartGesture(GestureKind::MarkOut);
	else if (Type == TEXT("craft"))
	{
		// the recipe says how long at most (skill only shortens it) and what it sounds like
		double Seconds = 6.0;
		CraftSound.Reset();
		const TSharedPtr<FJsonObject>* Items = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Recipes = nullptr;
		if (State->Tables->TryGetObjectField(TEXT("items"), Items) && (*Items)->TryGetArrayField(TEXT("RECIPES"), Recipes))
		{
			const FString Wanted = Text(TEXT("id"));
			for (const TSharedPtr<FJsonValue>& Value : *Recipes)
			{
				const TSharedPtr<FJsonObject> Recipe = Value->AsObject();
				FString Id;
				if (!Recipe.IsValid() || !Recipe->TryGetStringField(TEXT("id"), Id) || Id != Wanted) continue;
				Recipe->TryGetNumberField(TEXT("time"), Seconds);
				Recipe->TryGetStringField(TEXT("noise"), CraftSound);
				break;
			}
		}
		CraftUntil = GetWorld()->GetTimeSeconds() + Seconds + 0.3;
		// wood is hewn, metal is hammered, the rest is handwork
		Gesture.Start(CraftSound == TEXT("chop") ? GestureKind::Hew : CraftSound == TEXT("hammer") ? GestureKind::Forge : GestureKind::Craft);
		GestureStartedAt = GetWorld()->GetTimeSeconds();
	}
	else if (Type == TEXT("throw")) StartGesture(GestureKind::Lob);
	else if (Type == TEXT("use"))
	{
		// first person has its own picture of this (Z1ViewPose); the figure behind which you stand needs one too
		Gesture.Stop();
		if (Held && (Held->Is("food") || Held->Is("drink"))) BodySwing.Start(GestureKind::Eat, Play->hands.UseTime());
		else if (Held && Held->Is("med"))
		{
			BodySwing.Start(GestureKind::Wrap);
			BodyUntil = GetWorld()->GetTimeSeconds() + Play->hands.UseTime();
		}
	}
	// the hands are wanted for something else: let go
	else if (Type == TEXT("melee") && Message.IsValid() && Message->HasField(TEXT("shove"))) StartGesture(GestureKind::Shove);
	else if (Type == TEXT("melee") || Type == TEXT("fire") || Type == TEXT("reload")) Gesture.Stop();
	else if (Type == TEXT("equip") && Gesture.Kind() != GestureKind::Drop && Gesture.Kind() != GestureKind::Lay) Gesture.Stop();
}

void AZ1PlayerPawn::UpdateGesture(double DeltaSeconds)
{
	const z1::player::Motor& Motor = Play->motor;
	const double Now = GetWorld()->GetTimeSeconds();
	CrouchSmooth += ((Motor.crouch ? 1.0 : 0.0) - CrouchSmooth) * z1::player::Ease(10, DeltaSeconds);
	CarryYaw += z1::player::WrapAngle(Motor.yaw - CarryYaw) * z1::player::Ease(12, DeltaSeconds);
	// searching and butchering stop when you walk away; a find is worked for as long as the server said
	if (bDragging && !Play->dead && !Gesture.Active()) Gesture.Start(z1::player::GestureKind::Haul);
	else if (!bDragging && Gesture.Kind() == z1::player::GestureKind::Haul) Gesture.Stop();

	// hand over hand up a watchtower, or up a log leaned too steep to simply walk
	const z1::player::Motor& Legs = Play->motor;
	if (DeltaSeconds > 0)
	{
		const double Rise = bHasFeet && FMath::Abs(Legs.body.y - LastFeet) < 1.0 ? (Legs.body.y - LastFeet) / DeltaSeconds : 0.0;
		Rising += (FMath::Min(Rise, 8.0) - Rising) * z1::player::Ease(6, DeltaSeconds);
		LastFeet = Legs.body.y;
		bHasFeet = true;
	}
	const bool bSteep = Legs.grounded && !Legs.vault.active && Legs.speed > 0.5 && Rising > Legs.speed * 1.15;
	const bool bClimbing = !Play->dead && (Legs.climb.active || bSteep);
	if (bClimbing && !Gesture.Active()) Gesture.Start(z1::player::GestureKind::Climb);
	else if (!bClimbing && Gesture.Kind() == z1::player::GestureKind::Climb) Gesture.Stop();

	const bool bOnFind = Gesture.Kind() == z1::player::GestureKind::Search || Gesture.Kind() == z1::player::GestureKind::Butcher;
	if (bOnFind && Motor.speed > 2.2) Gesture.Stop();
	if (Gesture.Kind() == z1::player::GestureKind::Butcher && Now > WorkUntil) Gesture.Stop();
	if (BodySwing.Kind() == z1::player::GestureKind::Wrap && Now > BodyUntil) BodySwing.Stop();

	// a reload knocks twice: the magazine going home and the bolt closing
	const double Reload = ReloadT();
	if (Reload >= 0)
	{
		using z1::player::ReloadSeats, z1::player::ReloadCloses;
		if (LastReload < ReloadSeats && Reload >= ReloadSeats) Gesture.Shake(.3);
		if (LastReload < ReloadCloses && Reload >= ReloadCloses) Gesture.Shake(.2);
		const z1::player::ItemDef* Def = Play->hands.Def();
		const double Bolt = Def && Def->reload > 0 ? 1 - .55 / Def->reload : 2; // as the web client times it
		const FString Held = GetHeldItem();
		if ((Held == TEXT("rifle") || Held == TEXT("shotgun")) && LastReload < Bolt && Reload >= Bolt) Sound(TEXT("bolt"), GetGamePos());
	}
	LastReload = Reload;

	std::vector<z1::player::GestureEvent> Unheard; // the swing's whoosh is already played
	BodySwing.Update(DeltaSeconds, Unheard);
	if (Play->dead || (Gesture.Active() && !Gesture.Stopping())) BodySwing.Stop();

	// the server drops a craft when you walk off
	if (Z1Crafting(Gesture.Kind()) && (Play->dead || Motor.speed > 2.2 || Now > CraftUntil)) Gesture.Stop();
	if (Play->dead) Gesture.Stop();

	std::vector<z1::player::GestureEvent> Events;
	Gesture.Update(DeltaSeconds, Events);
	for (const z1::player::GestureEvent& Event : Events)
	{
		if (Event.type == z1::player::GestureEvent::Sound) Sound(UTF8_TO_TCHAR(Event.sound), GetGamePos());
		else if (Z1Crafting(Gesture.Kind()) && !CraftSound.IsEmpty()) Sound(*CraftSound, GetGamePos());
		else if (Gesture.Kind() == z1::player::GestureKind::Fell && Game())
		{
			const std::vector<z1::Tree>& Trees = Game()->Rules().Trees;
			if (ChopTree < 0 || ChopTree >= static_cast<int32>(Trees.size())) continue;
			const z1::Tree& Tree = Trees[ChopTree];
			Gesture.Strike(Glance(Tree.X, Tree.Y, Tree.Z, 3.0, z1::player::TRUNK_RADIUS * Tree.S));
			if (Gesture.Glanced()) Sound(TEXT("place"), GetGamePos()); // a dull knock: the edge never got in
		}
	}
}

double AZ1PlayerPawn::Glance(double X, double Y, double Z, double Height, double Radius) const
{
	if (!Play.IsValid()) return 0;
	return z1::player::GlanceOf(Play->cam.eye, Play->cam.dir, { X, Y, Z }, { X, Y + Height, Z }, Radius);
}

void AZ1PlayerPawn::Reach(UStaticMeshComponent* Arm, const FVector& From, const FVector& To)
{
	const FVector Delta = To - From;
	const double Length = FMath::Max(5.0, Delta.Size() - 1.0);
	const FQuat Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Delta.GetSafeNormal());
	Arm->SetRelativeLocationAndRotation(From + Rotation.RotateVector(FVector::UpVector) * (Length * 0.5), Rotation);
	Arm->SetRelativeScale3D(FVector(0.08, 0.08, Length / 100.0));
}

z1::player::YouMsg AZ1PlayerPawn::ReadYou(const FJsonObject& You) const
{
	z1::player::YouMsg Out;
	double Number = 0;
	const TArray<TSharedPtr<FJsonValue>>* Slots = nullptr;
	if (You.TryGetArrayField(TEXT("inv"), Slots))
	{
		Out.hasInv = true;
		for (const TSharedPtr<FJsonValue>& Value : *Slots)
		{
			z1::player::Slot Slot;
			const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
			if (Value.IsValid() && Value->TryGetArray(Parts) && Parts->Num() > 1)
			{
				Slot.id = TCHAR_TO_UTF8(*(*Parts)[0]->AsString());
				Slot.count = static_cast<int>((*Parts)[1]->AsNumber());
				const TSharedPtr<FJsonObject>* Meta = nullptr;
				if (Parts->Num() > 2 && (*Parts)[2].IsValid() && (*Parts)[2]->TryGetObject(Meta))
				{
					if ((*Meta)->TryGetNumberField(TEXT("mag"), Number)) Slot.meta.mag = static_cast<int>(Number);
					if ((*Meta)->TryGetNumberField(TEXT("cond"), Number)) Slot.meta.cond = Number;
					Slot.meta.sup = (*Meta)->HasField(TEXT("sup"));
					Slot.meta.ext = (*Meta)->HasField(TEXT("ext"));
				}
			}
			Out.inv.push_back(Slot);
		}
	}
	if (You.TryGetNumberField(TEXT("slot"), Number)) { Out.hasSlot = true; Out.slot = static_cast<int>(Number); }
	if (You.TryGetNumberField(TEXT("ammo"), Number)) { Out.hasAmmo = true; Out.ammo = static_cast<int>(Number); }
	if (You.TryGetNumberField(TEXT("reserve"), Number)) { Out.hasReserve = true; Out.reserve = static_cast<int>(Number); }
	if (You.TryGetNumberField(TEXT("stamina"), Number)) { Out.hasStamina = true; Out.stamina = Number; }
	if (You.TryGetNumberField(TEXT("weight"), Number)) { Out.hasWeight = true; Out.weight = Number; }
	if (You.TryGetNumberField(TEXT("hp"), Number)) { Out.hasHp = true; Out.hp = Number; }
	return Out;
}

void AZ1PlayerPawn::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	if (!Play.IsValid() || !Message.IsValid()) return;
	const FJsonObject& M = *Message;
	auto Num = [](const FJsonObject& From, const TCHAR* Name) { double Value = 0; From.TryGetNumberField(Name, Value); return Value; };
	auto Flag = [](const FJsonObject& From, const TCHAR* Name) { bool Value = false; From.TryGetBoolField(Name, Value); return Value; };
	const TSharedPtr<FJsonObject>* You = nullptr;

	if (Type == TEXT("you")) Play->OnYou(ReadYou(M), false);
	else if (Type == TEXT("pos")) Play->OnPos(Num(M, TEXT("x")), Num(M, TEXT("y")), Num(M, TEXT("z")));
	else if (Type == TEXT("hurt"))
	{
		const double Dx = Num(M, TEXT("dx")), Dz = Num(M, TEXT("dz")); // from the attacker to us
		Play->OnHurt(Num(M, TEXT("dmg")), Dx, Dz);
		const z1::player::Vec2 Ahead = z1::player::Forward(Play->motor.yaw), Right = z1::player::RightOf(Play->motor.yaw);
		Feeling.Hurt(-(Dx * Right.x + Dz * Right.z), -(Dx * Ahead.x + Dz * Ahead.z), Num(M, TEXT("dmg")));
		if (Z1Crafting(Gesture.Kind()) || Gesture.Kind() == z1::player::GestureKind::Butcher || Gesture.Kind() == z1::player::GestureKind::Search) Gesture.Stop();
	}
	else if (Type == TEXT("wildwork"))
	{
		// butchering takes longer than looking a place over (shared/wildlife.js): the server sends only the time
		const double Seconds = Num(M, TEXT("s"));
		WorkUntil = GetWorld()->GetTimeSeconds() + Seconds;
		Gesture.Start(Seconds >= 3.25 ? z1::player::GestureKind::Butcher : z1::player::GestureKind::Search, Seconds);
		GestureStartedAt = GetWorld()->GetTimeSeconds();
	}
	else if (Type == TEXT("toast"))
	{
		FString Words, Tone;
		M.TryGetStringField(TEXT("text"), Words);
		M.TryGetStringField(TEXT("tone"), Tone);
		const bool bRefused = (Tone == TEXT("warn") || Tone == TEXT("bad")) && GetWorld()->GetTimeSeconds() - GestureStartedAt < 0.6;
		const bool bMade = Z1Crafting(Gesture.Kind()) && Words.StartsWith(TEXT("Made "));
		if (bRefused || bMade) Gesture.Stop();
	}
	else if (Type == TEXT("hitmark"))
	{
		// a shot's marker also says which part and where, from a server with the Unreal combat rules
		FString Zone;
		M.TryGetStringField(TEXT("zone"), Zone);
		z1::player::Vec3 Point;
		const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
		const bool bPlaced = M.TryGetArrayField(TEXT("p"), P) && P->Num() == 3;
		if (bPlaced) Point = { (*P)[0]->AsNumber(), (*P)[1]->AsNumber(), (*P)[2]->AsNumber() };
		Play->OnHitMark(Flag(M, TEXT("head")), Flag(M, TEXT("kill")), Flag(M, TEXT("melee")), Zone == TEXT("legs"), bPlaced ? &Point : nullptr);
	}
	else if (Type == TEXT("blocked")) Play->OnBlocked(Num(M, TEXT("dmg")), Num(M, TEXT("dx")), Num(M, TEXT("dz")));
	else if (Type == TEXT("dead"))
	{
		Play->OnDead();
		Feeling.Reset();
	}
	else if ((Type == TEXT("welcome") || Type == TEXT("spawned")) && M.TryGetObjectField(TEXT("you"), You))
	{
		const FJsonObject& Y = **You;
		double Yaw = 0;
		// a reconnect keeps the way we were facing, as the web client does
		const bool bFace = Y.TryGetNumberField(TEXT("yaw"), Yaw) && (Type == TEXT("spawned") || !bJoinedOnce);
		if (Y.HasField(TEXT("x"))) Play->OnSpawn(ReadYou(Y), Num(Y, TEXT("x")), Num(Y, TEXT("y")), Num(Y, TEXT("z")), bFace, Yaw);
		else Play->OnYou(ReadYou(Y), true);
		if (bFace) WriteLook();
		bJoinedOnce = true;
		bool bAlive = true;
		if (Y.TryGetBoolField(TEXT("alive"), bAlive) && !bAlive) Play->OnDead();
	}
}
