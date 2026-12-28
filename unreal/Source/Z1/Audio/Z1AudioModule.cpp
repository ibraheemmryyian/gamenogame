#include "Audio/Z1AudioModule.h"
#include "Rules/Z1Acoustics.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Net/Z1NetSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWaveProcedural.h"

AZ1AudioModule::AZ1AudioModule()
{
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void AZ1AudioModule::InitModule(UZ1GameSubsystem& Game)
{
	// pan by position, but loudness stays with the mixer
	Spatial = NewObject<USoundAttenuation>(this);
	Spatial->Attenuation.bAttenuate = false;
	Spatial->Attenuation.bSpatialize = true;

	const FString Probe = FPaths::ProjectContentDir() / TEXT("Data/audio/pistol_0.wav");
	if (!FPaths::FileExists(Probe)) UE_LOG(LogTemp, Warning, TEXT("z1: no sounds. Run in the repository folder: node tools/unreal-export-audio.mjs"));

	Mixer.HasSound = [this](const std::string& Name) { return Load(Name) != nullptr; };
	TWeakObjectPtr<UZ1GameSubsystem> Session(&Game);
	// the rules' walls, not Unreal collision: the placeholder buildings have none
	Mixer.Raycast = [Session](const z1::audio::Vec3& A, const z1::audio::Vec3& B) -> float
	{
		if (!Session.IsValid() || !Session->IsWorldLoaded()) return 1.f;
		return static_cast<float>(Session->Rules().Raycast(A.X, A.Y, A.Z, B.X, B.Y, B.Z));
	};

	// round corners, through doorways and up stairs, the same way the server decides what the dead hear
	Mixer.Route = [Session](const z1::audio::Vec3& From, const z1::audio::Vec3& Ears, float Radius, float Reach) -> z1::audio::Travelled
	{
		z1::audio::Travelled Out;
		if (!Session.IsValid() || !Session->IsWorldLoaded()) return Out;
		const z1::World& Map = Session->Rules();
		const z1::audio::SoundPoint Source{From.X, From.Y, From.Z, Map.NodeAt(From.X, From.Z, From.Y - 1.0)};
		const z1::audio::SoundPoint Listener{Ears.X, Ears.Y, Ears.Z, Map.NodeAt(Ears.X, Ears.Z, Ears.Y - 1.5)};
		const z1::audio::Heard Got = z1::audio::Trace(Map, Source, Radius, Reach, Listener);
		Out.Indoors = Got.Indoors;
		Out.Reached = Got.Reached;
		Out.Length = static_cast<float>(Got.Length);
		Out.Through = static_cast<float>(Got.Through);
		Out.From = {static_cast<float>(Got.FromX), static_cast<float>(Got.FromY), static_cast<float>(Got.FromZ)};
		return Out;
	};

	Game.Net()->OnZombies.AddUObject(this, &AZ1AudioModule::HandleZombies);
	Game.OnMessage.AddUObject(this, &AZ1AudioModule::HandleMessage);
	Game.OnLocalSound.AddUObject(this, &AZ1AudioModule::HandleLocalSound);
}

// our own copy of who is out there: folders do not reach into each other
void AZ1AudioModule::HandleZombies(const z1::ZombieSnapshot& Snapshot)
{
	TMap<int32, int32> At;
	for (int32 I = 0; I < static_cast<int32>(Environment.Zombies.size()); ++I) At.Add(Environment.Zombies[I].Id, I);
	std::vector<z1::audio::Zombie> Next;
	if (!Snapshot.Full) Next = Environment.Zombies;
	Next.reserve(Snapshot.List.size() + Next.size());
	for (const z1::ZombieRec& R : Snapshot.List)
	{
		const z1::audio::Zombie Z{R.Id, R.X, R.Y, R.Z, R.State, R.Type};
		const int32* Old = At.Find(R.Id);
		if (!Snapshot.Full && Old) Next[*Old] = Z;
		else Next.push_back(Z);
		// a lunge is heard once, as it starts
		uint8& Was = Lunging.FindOrAdd(R.Id);
		if ((R.Flags & 8) && !Was) Mixer.Play("z_attack", {R.X, R.Y + 1.6f, R.Z}, 34.f, 0.95f, z1::audio::EBus::Horde, 0.2f);
		Was = R.Flags & 8;
	}
	Environment.Zombies = MoveTemp(Next);
}

void AZ1AudioModule::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	if (Type == TEXT("zdead"))
	{
		double Id = -1;
		if (!Message->TryGetNumberField(TEXT("id"), Id)) return;
		for (z1::audio::Zombie& Z : Environment.Zombies) if (Z.Id == static_cast<int32>(Id)) Z.State = 9;
		return;
	}
	if (Type != TEXT("sound")) return;
	UZ1GameSubsystem* Game = GameState();
	z1::audio::ServerSound S;
	FString Kind;
	double X = 0, Y = 0, Z = 0, R = 30, By = -2;
	if (!Game || !Message->TryGetStringField(TEXT("k"), Kind)) return;
	Message->TryGetNumberField(TEXT("x"), X);
	Message->TryGetNumberField(TEXT("y"), Y);
	Message->TryGetNumberField(TEXT("z"), Z);
	Message->TryGetNumberField(TEXT("r"), R);
	Message->TryGetNumberField(TEXT("by"), By);
	S.Kind = TCHAR_TO_UTF8(*Kind);
	S.At = {static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z)};
	S.Radius = static_cast<float>(R);
	S.Mine = static_cast<int32>(By) == Game->MyId;
	Mixer.Sound(S);
}

// sounds this client makes itself: your shots, steps and blows
void AZ1AudioModule::HandleLocalSound(const FString& Name, const FVector& GamePos)
{
	const std::string Id = TCHAR_TO_UTF8(*Name);
	if (Id == "loop:heli")
	{
		z1::audio::ServerSound S;
		S.Kind = "helicopter";
		S.At = {static_cast<float>(GamePos.X), static_cast<float>(GamePos.Y), static_cast<float>(GamePos.Z)};
		S.Radius = 170.f * 1.6f;
		Mixer.Sound(S);
		return;
	}
	for (const char* Gun : {"pistol", "rifle", "shotgun", "pistol_suppressed", "rifle_suppressed", "bow"})
	{
		if (Id == Gun) { Mixer.Shot(Id); return; }
	}
	UZ1GameSubsystem* Game = GameState();
	const FVector Me = Game ? Game->ViewerGamePos() : GamePos;
	if (FVector::Dist2D(FVector(Me.X, Me.Z, 0), FVector(GamePos.X, GamePos.Z, 0)) < 2.5) Mixer.Own(Id, 0.5f);
	else Mixer.Play(Id, {static_cast<float>(GamePos.X), static_cast<float>(GamePos.Y), static_cast<float>(GamePos.Z)}, 34.f, 0.75f);
}

// read from the settings file the menus write
void AZ1AudioModule::ReadVolumes()
{
	auto Read = [](const TCHAR* Key, float& Out)
	{
		FString Text;
		if (GConfig->GetString(TEXT("Z1.Settings"), Key, Text, GGameUserSettingsIni)) Out = FCString::Atof(*Text);
	};
	Read(TEXT("volume"), Master);
	Read(TEXT("music"), Music);
	Read(TEXT("sfx"), Effects);
	Read(TEXT("ambience"), Ambience);
	Read(TEXT("ui_volume"), Interface);
	float Mute = bMuteUnfocused ? 1.f : 0.f;
	Read(TEXT("mute_unfocused"), Mute);
	bMuteUnfocused = Mute != 0.f;
}

FZ1SampleSet* AZ1AudioModule::Load(const std::string& Name)
{
	FString Key = UTF8_TO_TCHAR(Name.c_str());
	Key.ReplaceInline(TEXT(":"), TEXT("_"));    // "loop:wind" is the file loop_wind_0
	FZ1SampleSet* Found = Bank.Find(Key);
	if (!Found)
	{
		FZ1SampleSet New;
		for (int32 I = 0; I < 16; ++I)
		{
			const FString File = FPaths::ProjectContentDir() / TEXT("Data/audio") / FString::Printf(TEXT("%s_%d.wav"), *Key, I);
			TArray<uint8> Bytes;
			if (!FPaths::FileExists(File) || !FFileHelper::LoadFileToArray(Bytes, *File)) break;
			// the 44-byte header our exporter writes: 16-bit mono PCM
			if (Bytes.Num() <= 44 || FMemory::Memcmp(Bytes.GetData(), "RIFF", 4) != 0 || FMemory::Memcmp(Bytes.GetData() + 36, "data", 4) != 0) break;
			TSharedPtr<FZ1Sample, ESPMode::ThreadSafe> Sample = MakeShared<FZ1Sample, ESPMode::ThreadSafe>();
			FMemory::Memcpy(&Sample->Rate, Bytes.GetData() + 24, 4);
			Sample->Pcm.Append(Bytes.GetData() + 44, (Bytes.Num() - 44) & ~1);
			if (Sample->Rate <= 0) break;
			New.Samples.Add(Sample);
		}
		Found = &Bank.Add(Key, MoveTemp(New));
	}
	return Found->Samples.Num() ? Found : nullptr;
}

// never the same variant twice running
TSharedPtr<const FZ1Sample, ESPMode::ThreadSafe> AZ1AudioModule::Pick(const std::string& Name)
{
	FZ1SampleSet* V = Load(Name);
	if (!V) return nullptr;
	int32 I = FMath::RandRange(0, V->Samples.Num() - 1);
	if (I == V->Last && V->Samples.Num() > 1) I = (I + 1) % V->Samples.Num();
	V->Last = I;
	return V->Samples[I];
}

// a wave that is fed from memory; a loop is fed again whenever it runs dry
UAudioComponent* AZ1AudioModule::Make(const TSharedPtr<const FZ1Sample, ESPMode::ThreadSafe>& Sample, bool bLoop)
{
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(Sample->Rate);
	Wave->NumChannels = 1;
	Wave->Duration = INDEFINITELY_LOOPING_DURATION;
	Wave->bLooping = false;
	Wave->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
	Wave->QueueAudio(Sample->Pcm.GetData(), Sample->Pcm.Num());
	if (bLoop)
	{
		Wave->OnSoundWaveProceduralUnderflow.BindLambda([Sample](USoundWaveProcedural* Dry, const int32)
		{
			Dry->QueueAudio(Sample->Pcm.GetData(), Sample->Pcm.Num());
		});
	}
	return UGameplayStatics::CreateSound2D(this, Wave, 1.f, 1.f, 0.f, nullptr, false, false);
}

void AZ1AudioModule::Place(UAudioComponent* Component, const FVector& At)
{
	Component->bAllowSpatialization = true;
	Component->bIsUISound = false;
	Component->AttenuationSettings = Spatial;
	Component->SetWorldLocation(At);
}

float AZ1AudioModule::BusGain(z1::audio::EBus Bus) const
{
	using z1::audio::EBus;
	if (bMuteUnfocused && !FApp::HasFocus()) return 0.f;
	switch (Bus)
	{
	case EBus::Music: return Master * Music * 0.55f * Mixer.DuckGain();
	case EBus::Ambience: return Master * Ambience * Mixer.DuckGain() * (Mixer.Indoors() ? 0.8f : 1.f);
	case EBus::Horde: return Master * Effects * Mixer.DuckGain();
	case EBus::Ui: return Master * Interface;
	default: return Master * Effects;
	}
}

void AZ1AudioModule::Start(const z1::audio::Cue& Cue)
{
	const TSharedPtr<const FZ1Sample, ESPMode::ThreadSafe> Sample = Pick(Cue.Name);
	if (!Sample.IsValid()) return;

	if (Voices.Num() >= z1::audio::MaxVoices)
	{
		std::vector<float> Weights;
		for (const FZ1Voice& V : Voices) Weights.push_back(V.Weight);
		const int32 Drop = z1::audio::VoiceToSteal(Weights, Cue.Weight);
		if (Drop < 0) return;
		if (Voices[Drop].Component) { Voices[Drop].Component->Stop(); Voices[Drop].Component->DestroyComponent(); }
		Voices.RemoveAt(Drop);
	}

	FVector At = Z1Coords::ToUE(Cue.At.X, Cue.At.Y, Cue.At.Z);
	bool bPositional = Cue.Positional;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!bPositional && FMath::Abs(Cue.Pan) > 0.02f && PC && PC->PlayerCameraManager)
	{
		// your own sound, placed left or right of your head
		const FRotationMatrix Look(PC->PlayerCameraManager->GetCameraRotation());
		const float Side = FMath::Clamp(Cue.Pan, -1.f, 1.f);
		At = PC->PlayerCameraManager->GetCameraLocation() + 100.0 * (Look.GetUnitAxis(EAxis::Y) * Side + Look.GetUnitAxis(EAxis::X) * FMath::Sqrt(FMath::Max(0.f, 1.f - Side * Side)));
		bPositional = true;
	}

	const float Volume = Cue.Gain * BusGain(Cue.Bus);
	UAudioComponent* C = Make(Sample, false);
	if (!C) return;
	if (bPositional) Place(C, At);
	C->SetVolumeMultiplier(FMath::Max(Volume, 0.0001f));
	C->SetPitchMultiplier(Cue.Rate);
	float LowPass = z1::audio::TierLowPassHz(Cue.Tier);
	if (Mixer.WorldLowPassHz() < 19000.f && Cue.Bus != z1::audio::EBus::Ui)
		LowPass = LowPass > 0 ? FMath::Min(LowPass, Mixer.WorldLowPassHz()) : Mixer.WorldLowPassHz();
	if (LowPass > 0)
	{
		C->SetLowPassFilterEnabled(true);
		C->SetLowPassFilterFrequency(LowPass);
	}

	const double Now = GetWorld()->GetTimeSeconds();
	FZ1Voice Voice;
	Voice.Component = C;
	Voice.Weight = Cue.Weight;
	Voice.StartsAt = Cue.Delay > 0 ? Now + Cue.Delay : 0;
	Voice.EndsAt = Now + Cue.Delay + Sample->Seconds() / FMath::Max(0.1f, Cue.Rate) + 0.1;
	if (Cue.Delay <= 0) C->Play();
	Voices.Add(Voice);
}

void AZ1AudioModule::UpdateLoop(const std::string& Key, const std::string& Name, float Volume, bool bPositional, const FVector& At, float LowPassHz)
{
	const FString Id = UTF8_TO_TCHAR(Key.c_str());
	TObjectPtr<UAudioComponent>* Found = Running.Find(Id);
	if (!Found)
	{
		const TSharedPtr<const FZ1Sample, ESPMode::ThreadSafe> Sample = Pick(Name);
		if (!Sample.IsValid()) return;
		UAudioComponent* New = Make(Sample, true);
		if (!New) return;
		if (bPositional) Place(New, At);
		New->SetVolumeMultiplier(0.0001f);
		New->Play();
		Found = &Running.Add(Id, New);
	}
	UAudioComponent* C = *Found;
	C->SetVolumeMultiplier(FMath::Max(Volume, 0.0001f));
	if (bPositional) C->SetWorldLocation(At);
	C->SetLowPassFilterEnabled(LowPassHz > 0);
	if (LowPassHz > 0) C->SetLowPassFilterFrequency(LowPassHz);
}

void AZ1AudioModule::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Spatial) return;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->PlayerCameraManager)
	{
		const FVector Ears = Z1Coords::ToGame(PC->PlayerCameraManager->GetCameraLocation());
		// indoors the room itself answers: big halls ring longer than rooms
		std::string Room;
		if (Game->IsWorldLoaded())
		{
			const z1::World& Map = Game->Rules();
			const int32 InBuilding = Map.BOf[Map.NodeAt(Ears.X, Ears.Z, Ears.Y - 1.5)];
			if (InBuilding >= 0)
			{
				const std::string& Type = Map.Buildings[InBuilding].Type;
				Room = Type == "hospital" || Type == "warehouse" || Type == "barn" ? "hall" : "room";
			}
		}
		Mixer.Listener({static_cast<float>(Ears.X), static_cast<float>(Ears.Y), static_cast<float>(Ears.Z)}, Room);
	}
	VolumeTimer -= DeltaSeconds;
	if (VolumeTimer <= 0) { VolumeTimer = 0.25; ReadVolumes(); }

	double Value = 0;
	Environment.Hour = static_cast<float>(Game->Hour);
	if (Game->You->TryGetNumberField(TEXT("hp"), Value)) Environment.Hp = static_cast<float>(Value);
	if (Game->You->TryGetNumberField(TEXT("stamina"), Value)) Environment.Stamina = static_cast<float>(Value);
	Environment.Dead = Environment.Hp <= 0;
	Mixer.Update(DeltaSeconds, Environment);
	for (const z1::audio::Cue& Cue : Mixer.TakeCues()) Start(Cue);

	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 I = Voices.Num() - 1; I >= 0; --I)
	{
		FZ1Voice& V = Voices[I];
		if (!V.Component) { Voices.RemoveAt(I); continue; }
		if (V.StartsAt > 0 && Now >= V.StartsAt) { V.Component->Play(); V.StartsAt = 0; }
		else if (Now >= V.EndsAt) { V.Component->Stop(); V.Component->DestroyComponent(); Voices.RemoveAt(I); }
	}

	TSet<FString> Wanted;
	const float Deaf = Mixer.WorldLowPassHz() < 19000.f ? Mixer.WorldLowPassHz() : 0.f;
	for (const auto& Pair : Mixer.Loops())
	{
		const z1::audio::Loop& L = Pair.second;
		const std::string Key = "loop/" + Pair.first;
		const float Tier = z1::audio::TierLowPassHz(L.Tier);
		UpdateLoop(Key, L.Name, L.Level * BusGain(z1::audio::EBus::Sfx), true, Z1Coords::ToUE(L.At.X, L.At.Y, L.At.Z),
			Deaf > 0 && (Tier == 0 || Deaf < Tier) ? Deaf : Tier);
		Wanted.Add(UTF8_TO_TCHAR(Key.c_str()));
	}
	for (const auto& Pair : Mixer.Beds())
	{
		const z1::audio::Bed& B = Pair.second;
		const std::string Key = "bed/" + Pair.first;
		float LowPass = B.Muffled ? 1500.f : 0.f;
		if (Deaf > 0) LowPass = LowPass > 0 ? FMath::Min(LowPass, Deaf) : Deaf;
		UpdateLoop(Key, Pair.first, B.Level * BusGain(B.Bus), B.Positional, Z1Coords::ToUE(B.At.X, B.At.Y, B.At.Z), LowPass);
		Wanted.Add(UTF8_TO_TCHAR(Key.c_str()));
	}
	for (auto It = Running.CreateIterator(); It; ++It)
	{
		if (Wanted.Contains(It.Key())) continue;
		if (It.Value()) { It.Value()->Stop(); It.Value()->DestroyComponent(); }
		It.RemoveCurrent();
	}
}
