#include "Z1PlayerPawn.h"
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
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Rules/Z1RulesWorld.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Weapons/Z1CombatFx.h"
#include "Weapons/Z1HeldItemComponent.h"
#include "Weapons/Z1HitMarker.h"

namespace
{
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

	Body = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	BodyItem = CreateDefaultSubobject<UZ1HeldItemComponent>(TEXT("BodyItem"));
	BodyItem->SetupAttachment(Body);
	BodyItem->SetRelativeLocation(FVector(30, 22, 120));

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

	Torso = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Torso"));
	Torso->SetupAttachment(Body);
	Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
	Head->SetupAttachment(Body);
	ArmRight = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ArmRight"));
	ArmRight->SetupAttachment(Hands);
	ArmLeft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ArmLeft"));
	ArmLeft->SetupAttachment(Hands);
	// legs and hair ride on the torso and head, so they hide with them in first person
	UStaticMeshComponent* Legs = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Legs"));
	Legs->SetupAttachment(Torso);
	UStaticMeshComponent* Hair = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hair"));
	Hair->SetupAttachment(Head);
	for (UStaticMeshComponent* Part : { Torso.Get(), Head.Get(), Legs, Hair, ArmRight.Get(), ArmLeft.Get() }) Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

UZ1GameSubsystem* AZ1PlayerPawn::Game() const { return UZ1GameSubsystem::Get(this); }

void AZ1PlayerPawn::BeginPlay()
{
	Super::BeginPlay(); // registers this as Game.LocalPlayer

	Torso->SetStaticMesh(Z1Shapes::Person(z1::models::Figure::Upper));
	for (USceneComponent* Child : Torso->GetAttachChildren())
	{
		if (UStaticMeshComponent* Legs = Cast<UStaticMeshComponent>(Child))
		{
			Legs->SetStaticMesh(Z1Shapes::Person(z1::models::Figure::Lower));
			Legs->SetMaterial(0, Z1Art::Color(Legs, FLinearColor(0.025f, 0.028f, 0.035f)));
		}
	}
	for (USceneComponent* Child : Head->GetAttachChildren())
	{
		if (UStaticMeshComponent* Hair = Cast<UStaticMeshComponent>(Child))
		{
			Hair->SetStaticMesh(Z1Shapes::Hair());
			Hair->SetMaterial(0, Z1Art::Color(Hair, FLinearColor(0.02f, 0.012f, 0.006f)));
		}
	}
	Torso->SetRelativeLocation(FVector(0, 0, 75));
	Torso->SetRelativeScale3D(FVector(0.4, 0.5, 1.5));
	Torso->SetMaterial(0, Z1Art::Color(Torso, FLinearColor(0.05f, 0.07f, 0.04f)));
	Head->SetStaticMesh(Z1Art::Sphere());
	Head->SetRelativeLocation(FVector(0, 0, 163));
	Head->SetRelativeScale3D(FVector(0.24));
	Head->SetMaterial(0, Z1Art::Color(Head, FLinearColor(0.33f, 0.18f, 0.12f)));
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

	if (GEngine && GEngine->GameViewport)
	{
		Marker = SNew(SZ1HitMarker);
		GEngine->GameViewport->AddViewportWidgetContent(Marker.ToSharedRef(), 15);
	}
}

void AZ1PlayerPawn::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UZ1GameSubsystem* State = Game()) State->OnMessage.RemoveAll(this);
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
		Input.sprint = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::Gamepad_LeftThumbstick);
		Input.aim = bToggleAim ? bAimLatched : PC->IsInputKeyDown(EKeys::RightMouseButton) || PC->IsInputKeyDown(EKeys::Gamepad_LeftTrigger);
		Input.fire = PC->IsInputKeyDown(EKeys::LeftMouseButton) || PC->IsInputKeyDown(EKeys::Gamepad_RightTrigger);
		Input.pressed = bFirePressed;
	}
	bFirePressed = false;

	std::vector<z1::player::Target> Bodies;
	if (BodiesProvider) BodiesProvider(Bodies);
	Play->Frame(Delta, Input, Bodies);
	WriteLook(); // recoil moved the aim
	Drain();     // noises and effects, and what the camera should feel of them
	UpdateFeel(Delta);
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
		case z1::player::Feedback::Vaulted: Sound(TEXT("vault"), At); break;
		case z1::player::Feedback::Dry:
		case z1::player::Feedback::Jam: Sound(TEXT("dry"), At); break;
		case z1::player::Feedback::ReloadStarted: Sound(TEXT("reload"), At); break;
		case z1::player::Feedback::Thrown: Sound(Id == "grenade" ? TEXT("pin") : TEXT("swing_mid"), At); break;
		case z1::player::Feedback::Swung:
		{
			Feeling.Swing(Event.value);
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
			Sound(Event.kill ? TEXT("hit_kill") : TEXT("hit_tick"), At);
			if (Event.melee) Sound(TEXT("smack"), At);
			break;
		case z1::player::Feedback::Hurt: Sound(TEXT("hurt"), At); break;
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
	FRotator Look = Z1Coords::Rot(Cam.yaw, Cam.pitch);
	Look.Roll = static_cast<float>(Felt.roll);
	const FRotationMatrix Axes(Look);
	Camera->SetWorldLocationAndRotation(Z1Coords::ToUE(Z1Game(Cam.pos))
		+ (Axes.GetScaledAxis(EAxis::X) * Felt.forward + Axes.GetScaledAxis(EAxis::Y) * Felt.right + Axes.GetScaledAxis(EAxis::Z) * Felt.up) * 100.0, Look);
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
	const bool bFirst = Cam.firstPerson && !Play->dead && !Play->handsBusy;
	Body->SetRelativeScale3D(FVector(1.0, 1.0, Motor.crouch ? 0.72 : 1.0));
	BodyItem->SetItem(Item);
	BodyItem->SetRelativeRotation(FRotator(FMath::RadiansToDegrees(Motor.pitch), 0.0, 0.0));
	Body->SetVisibility(!Cam.firstPerson, true);

	Hands->SetVisibility(bFirst, true);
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
	}
}

void AZ1PlayerPawn::DrawHands(double DeltaSeconds, const FString& Item)
{
	const z1::player::Motor& Motor = Play->motor;
	const z1::player::Hands& Held = Play->hands;
	const z1::player::ItemDef* Def = Held.Def();
	ViewItem->SetItem(Item);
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
	Now.swingAt = Play->swingAt;
	Now.swingDur = Play->swingDur;
	Now.reload = Held.reloadT > 0 && Def && Def->reload > 0 ? 1 - Held.reloadT / Def->reload : -1;
	Now.use = Play->busy.active && Play->busy.anim == z1::Anim::USE ? Play->busy.t / Play->busy.dur : Held.useT > 0 ? Held.useT / Held.UseTime() : 0;
	Now.block = Play->WallAhead();
	// and nothing else in the hands moves while it does
	const double Still = Felt.lag - LastLag > 0 ? 0.15 : 1.0;
	LastLag = Felt.lag;
	const z1::player::ViewPose Pose = View.Update(DeltaSeconds * Still, Now);

	const FTransform GripAt(Z1FromViewRotation(Pose.r), Z1FromViewSpace(Pose.p));
	Grip->SetRelativeTransform(GripAt);

	// forearms run from below the picture to the hands; the left hand goes where the item needs it
	const bool bTwo = Pose.kind == z1::player::PoseKind::Long || Pose.kind == z1::player::PoseKind::Short;
	const bool bFist = Pose.kind == z1::player::PoseKind::Fist;
	auto OnItem = [&GripAt](const z1::player::Vec3& Local) { return GripAt.TransformPosition(Z1FromViewSpace(Local)); };
	Reach(ArmRight, Z1FromViewSpace({ .3, -.55, .12 }), OnItem({ 0, -.01, .02 }));
	ArmLeft->SetVisibility(bTwo || bFist);
	if (bTwo || bFist)
	{
		const FVector To = bFist ? Z1FromViewSpace(Pose.fistL)
			: OnItem(Pose.kind == z1::player::PoseKind::Long ? z1::player::Vec3{ -.012, -.02, -FMath::Min(.32, View.tip * .55) } : z1::player::Vec3{ -.035, -.045, .01 });
		Reach(ArmLeft, Z1FromViewSpace({ -.26, -.6, .15 }), To);
	}
	// real arms come posed around the item (Weapons/Z1HeldItemComponent); the placeholder ones then step aside
	if (ViewItem->HasArms())
	{
		ArmRight->SetVisibility(false);
		ArmLeft->SetVisibility(false);
	}
	else ArmRight->SetVisibility(true);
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
	}
	else if (Type == TEXT("hitmark")) Play->OnHitMark(Flag(M, TEXT("head")), Flag(M, TEXT("kill")), Flag(M, TEXT("melee")));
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
