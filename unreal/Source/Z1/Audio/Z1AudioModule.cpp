#include "Audio/Z1AudioModule.h"
#include "Rules/Z1Acoustics.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
// plain C++ with no Unreal types: the rain you hear is worked out the same way as the rain the sky draws
#include "Graphics/Rules/Z1Sky.h"
#include "Net/Z1NetSubsystem.h"
#include "Z1Constants.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "DrawDebugHelpers.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
	TAutoConsoleVariable<int32> CVarZ1Hearing(TEXT("z1.Hearing"), 0,
		TEXT("1 draws what each zombie near you heard and what came of it (only on the server's own computer)"), ECVF_Default);

	double Z1Num(const FJsonObject& From, const TCHAR* Key, double Fallback = 0)
	{
		double V = Fallback;
		From.TryGetNumberField(Key, V);
		return V;
	}
	z1::audio::Vec3 Z1Sound(double X, double Y, double Z) { return {static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z)}; }
	bool Z1Triple(const FJsonObject& From, const TCHAR* Key, z1::audio::Vec3& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!From.TryGetArrayField(Key, List) || List->Num() < 3) return false;
		Out = Z1Sound((*List)[0]->AsNumber(), (*List)[1]->AsNumber(), (*List)[2]->AsNumber());
		return true;
	}
}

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
	Mixer.Route = [this, Session](const z1::audio::Vec3& From, const z1::audio::Vec3& Ears, float Radius, float Reach, const std::string& Kind) -> z1::audio::Travelled
	{
		z1::audio::Travelled Out;
		if (!Session.IsValid() || !Session->IsWorldLoaded()) return Out;
		const z1::World& Map = Session->Rules();
		// footsteps are reported at the feet: look no lower than half a metre under them, or they come from the storey below
		const z1::audio::SoundPoint Source{From.X, From.Y, From.Z, Map.NodeAt(From.X, From.Z, From.Y - 0.5)};
		const z1::audio::SoundPoint Listener{Ears.X, Ears.Y, Ears.Z, Map.NodeAt(Ears.X, Ears.Z, Ears.Y - 1.5)};
		// a long trace in a tower takes a few milliseconds, and many steps can fall on one frame: past the budget,
		// the mixer's plain line-of-sight muffling does for the rest of that frame
		if (TraceSeconds > 0.004) return Out;
		const double Began = FPlatformTime::Seconds();
		const z1::audio::Heard Got = z1::audio::Trace(Map, Source, Radius, Reach, Listener, Kind);
		TraceSeconds += FPlatformTime::Seconds() - Began;
		Out.Shaped = Got.Shaped;
		Out.Clear = static_cast<float>(Got.Clear);
		Out.Reached = Got.Reached;
		Out.Length = static_cast<float>(Got.Length);
		Out.Through = static_cast<float>(Got.Through);
		Out.From = {static_cast<float>(Got.FromX), static_cast<float>(Got.FromY), static_cast<float>(Got.FromZ)};
		return Out;
	};

	People.ShortAt = 0.8f;
	// gunshots and blasts come back off the building fronts
	Mixer.Echo = [Session](const z1::audio::Vec3& From, const z1::audio::Vec3& Ears) -> std::vector<z1::audio::EchoAt>
	{
		std::vector<z1::audio::EchoAt> Out;
		if (!Session.IsValid() || !Session->IsWorldLoaded()) return Out;
		const z1::World& Map = Session->Rules();
		// footsteps are reported at the feet: look no lower than half a metre under them, or they come from the storey below
		const z1::audio::SoundPoint Source{From.X, From.Y, From.Z, Map.NodeAt(From.X, From.Z, From.Y - 0.5)};
		const z1::audio::SoundPoint Listener{Ears.X, Ears.Y, Ears.Z, Map.NodeAt(Ears.X, Ears.Z, Ears.Y - 1.5)};
		for (const z1::audio::Echo& E : z1::audio::Echoes(Map, Source, Listener))
			Out.push_back({{static_cast<float>(E.X), static_cast<float>(E.Y), static_cast<float>(E.Z)}, static_cast<float>(E.Length)});
		return Out;
	};

	Game.Net()->OnZombies.AddUObject(this, &AZ1AudioModule::HandleZombies);
	Game.Net()->OnActors.AddUObject(this, &AZ1AudioModule::HandleActors);
	Game.Net()->OnSwarm.AddUObject(this, &AZ1AudioModule::HandleSwarm);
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
		if (R.State == z1::Zs::DEAD) Dead.Forget(R.Id);
		else Dead.See(R.Id, {R.X, R.Y, R.Z}, R.Speed);
	}
	if (Snapshot.Full)
	{
		TSet<int32> Here;
		for (const z1::ZombieRec& R : Snapshot.List) Here.Add(R.Id);
		for (const z1::audio::Zombie& Z : Environment.Zombies) if (!Here.Contains(Z.Id)) Dead.Forget(Z.Id);
	}
	Environment.Zombies = MoveTemp(Next);
}

// other people and NPCs; the list is always complete
void AZ1AudioModule::HandleActors(const z1::ActorSnapshot& Snapshot)
{
	TSet<int32> Here;
	for (const z1::ActorRec& R : Snapshot.List)
	{
		Here.Add(R.Id);
		People.See(R.Id, {R.X, R.Y, R.Z}, (R.Flags & z1::Af::CROUCH) ? 1.f : R.Speed);
	}
	for (const int32_t Id : People.Ids()) if (!Here.Contains(Id)) People.Forget(Id);
}

void AZ1AudioModule::HandleSwarm(const z1::SwarmFrame& Frame)
{
	Environment.Far.clear();
	for (const z1::SwarmCell& Cell : Frame.Cells)
		if (Cell.Awake > 0) Environment.Far.push_back({Cell.X, Cell.Z, Cell.Awake});
}

// a structure that was still going up and now stands is heard being set in place
void AZ1AudioModule::HandleStruct(const FJsonObject& Struct, bool bHeard)
{
	const int32 Id = static_cast<int32>(Z1Num(Struct, TEXT("id"), -1));
	const bool bBuilt = Z1Num(Struct, TEXT("done")) >= Z1Num(Struct, TEXT("need"));
	if (!bBuilt) { Unbuilt.Add(Id); return; }
	if (Unbuilt.Remove(Id) && bHeard)
		Mixer.Play("place", Z1Sound(Z1Num(Struct, TEXT("x")), Z1Num(Struct, TEXT("y")), Z1Num(Struct, TEXT("z"))), 25.f, 0.6f);
}

std::string AZ1AudioModule::BuildingAt(const z1::audio::Vec3& At) const
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->IsWorldLoaded()) return std::string();
	const z1::World& W = Game->Rules();
	const int32 Node = W.NodeAt(At.X, At.Z, At.Y);
	if (Node < 0 || Node >= static_cast<int32>(W.BOf.size())) return std::string();
	const int32 B = W.BOf[Node];
	return B >= 0 && B < static_cast<int32>(W.Buildings.size()) ? W.Buildings[B].Type : std::string();
}

std::string AZ1AudioModule::SurfaceAt(const z1::audio::Vec3& At) const
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->IsWorldLoaded()) return "dirt";
	const z1::World& W = Game->Rules();
	const int32 Node = W.NodeAt(At.X, At.Z, At.Y);
	const bool Water = Node >= 0 && Node < static_cast<int32>(W.Flags.size()) && (W.Flags[Node] & z1::Nf::WATER) != 0;
	const int32 Cell = W.GroundCell(At.X, At.Z);
	const uint8 Ground = Game->Data().Surface.IsValidIndex(Cell) ? Game->Data().Surface[Cell] : 0;
	return z1::audio::SurfaceName(Water, BuildingAt(At), Ground);
}

// a bullet that the world stopped
void AZ1AudioModule::Impact(const z1::audio::Vec3& Hit, const z1::audio::Vec3& Dir)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->IsWorldLoaded()) return;
	bool bCar = false;
	for (const FZ1Car& Car : Game->Data().Cars)
		if (FMath::Abs(Car.Pos.X - Hit.X) < 2.6 && FMath::Abs(Car.Pos.Z - Hit.Z) < 2.6) { bCar = true; break; }
	// a step back along the shot, so a wall hit counts as the side it was fired at
	const z1::audio::Vec3 Near{Hit.X - Dir.X * 0.05f, Hit.Y, Hit.Z - Dir.Z * 0.05f};
	const float Above = Hit.Y - static_cast<float>(Game->Rules().HeightAt(Hit.X, Hit.Z));
	Mixer.Impact(Hit, z1::audio::ImpactKind(BuildingAt(Near), Above, SurfaceAt(Near), bCar));
}

// someone else fired: the bullet may pass your head, or stop in a wall beside you
void AZ1AudioModule::HearShot(const FJsonObject& Message)
{
	z1::audio::Vec3 O, D, Hit;
	if (!Z1Triple(Message, TEXT("o"), O) || !Z1Triple(Message, TEXT("d"), D) || !Z1Triple(Message, TEXT("hit"), Hit)) return;
	UZ1GameSubsystem* Game = GameState();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (Game && PC && PC->PlayerCameraManager)
	{
		const FVector Ears = Z1Coords::ToGame(PC->PlayerCameraManager->GetCameraLocation());
		z1::audio::Vec3 Pass;
		if (z1::audio::WhizzAt(O, D, Hit, Z1Sound(Ears.X, Ears.Y, Ears.Z), Pass)) Mixer.Whizz(Pass);
	}
	FString What;
	if (Message.TryGetStringField(TEXT("what"), What) && What == TEXT("wall")) Impact(Hit, D);
}

// the extras of your own shot: the bolt, the brass, and the wall it went into
void AZ1AudioModule::OwnShot(const std::string& Noise)
{
	ShotAt = GetWorld()->GetTimeSeconds();
	Mixer.Shot(Noise);
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->LocalPlayer.IsValid()) return;
	const FString Item = Game->LocalPlayer->GetHeldItem();
	if (Item == TEXT("rifle") || Item == TEXT("shotgun")) Mixer.Own("bolt", 0.4f, z1::audio::EBus::Sfx, 0.3f);
	const FVector Feet = Game->LocalPlayer->GetGamePos();
	const z1::audio::Vec3 At = Z1Sound(Feet.X, Feet.Y, Feet.Z);
	if (Noise != "bow") Mixer.Shell(TCHAR_TO_UTF8(*Item), At, SurfaceAt(At));

	FVector Start, Dir;
	if (!Game->IsWorldLoaded() || !Game->LocalPlayer->GetViewRay(Start, Dir)) return;
	double Range = 90;
	if (const TSharedPtr<FJsonObject> Row = Game->Item(Item)) Row->TryGetNumberField(TEXT("range"), Range);
	const FVector End = Start + Dir * Range;
	const double F = Game->Rules().Raycast(Start.X, Start.Y, Start.Z, End.X, End.Y, End.Z);
	if (F >= 0.99) return;
	const z1::audio::Vec3 From = Z1Sound(Start.X, Start.Y, Start.Z), Way = Z1Sound(Dir.X, Dir.Y, Dir.Z);
	std::vector<z1::audio::Vec3> Bodies = Dead.All();
	const std::vector<z1::audio::Vec3> Living = People.All();
	Bodies.insert(Bodies.end(), Living.begin(), Living.end());
	if (z1::audio::HitsBody(From, Way, static_cast<float>(Range * F), Bodies)) return;
	const FVector Wall = Start + Dir * (Range * F);
	Impact(Z1Sound(Wall.X, Wall.Y, Wall.Z), Way);
}

void AZ1AudioModule::Slow()
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game) return;
	const FVector Me = Game->ViewerGamePos();
	const z1::audio::Vec3 Ears = Z1Sound(Me.X, Me.Y + 1.6, Me.Z);
	for (const z1::audio::StepDue& S : Dead.Due(Ears, 20.f, 7)) Mixer.StepAt(FMath::Min(3.f, S.Speed), S.At, SurfaceAt(S.At));
	for (const z1::audio::StepDue& S : People.Due(Ears, 40.f, 32)) Mixer.StepAt(S.Speed, S.At, SurfaceAt(S.At));

	const double Now = GetWorld()->GetTimeSeconds();
	std::vector<z1::audio::Stirring> Places;
	for (auto It = Agitated.CreateIterator(); It; ++It)
	{
		if (Now - It.Value().At > 20) { It.RemoveCurrent(); continue; }
		const z1::World& W = Game->Rules();
		if (It.Key() < 0 || It.Key() >= static_cast<int32>(W.Buildings.size())) continue;
		const z1::Building& B = W.Buildings[It.Key()];
		Places.push_back({static_cast<float>(It.Value().Level), static_cast<float>(B.Cx + B.W / 2.0 - z1::MAP_HALF),
			static_cast<float>(B.Cz + B.D / 2.0 - z1::MAP_HALF), static_cast<float>(FMath::Max(B.W, B.D))});
	}
	Environment.Agitation = z1::audio::Agitation(Places, Ears.X, Ears.Z);
	Environment.Tension = z1::audio::Tension(z1::audio::SummarizeHorde(Environment.Zombies, Ears),
		Environment.Agitation, Now - ShotAt < 6, Environment.Hp);
	Environment.City = z1::audio::CityAt(Ears.X, Ears.Z);
	if (Game->IsWorldLoaded())
	{
		// the room round you, measured again five times a second
		const z1::World& Map = Game->Rules();
		const z1::audio::RoomShape Around = z1::audio::MeasureRoom(Map, {Ears.X, Ears.Y, Ears.Z, Map.NodeAt(Ears.X, Ears.Z, Ears.Y - 1.5)});
		Mixer.SetRoom({Around.Indoors, static_cast<float>(Around.Rt60), static_cast<float>(Around.Delay), static_cast<float>(Around.Damp)});
	}
	if (Game->IsWorldLoaded())
	{
		const z1::sky::Conditions Weather = z1::sky::At(Game->Rules().Seed, Game->Day, Game->Hour);
		Environment.Rain = static_cast<float>(Weather.Rain);
		Environment.Wind = static_cast<float>(Weather.Wind);
	}
}

// a line from each zombie to what it heard, coloured by what came of it, with the numbers that decided it
void AZ1AudioModule::DrawHeard(const FJsonObject& Message)
{
	UWorld* World = GetWorld();
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!World || CVarZ1Hearing.GetValueOnGameThread() == 0 || !Message.TryGetArrayField(TEXT("list"), List)) return;
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		if (!V.IsValid() || V->Type != EJson::Object) continue;
		const FJsonObject& Note = *V->AsObject();
		z1::audio::Vec3 From, At;
		FString Kind, Came;
		if (!Z1Triple(Note, TEXT("s"), From) || !Z1Triple(Note, TEXT("z"), At) || !Note.TryGetStringField(TEXT("k"), Kind) || !Note.TryGetStringField(TEXT("out"), Came)) continue;
		const FColor Colour = Came == TEXT("woke") ? FColor::Red : Came == TEXT("faint") ? FColor(110, 120, 150) : Came == TEXT("walled") ? FColor::Black
			: Came == TEXT("hushed") ? FColor::Purple : Came == TEXT("busy") ? FColor::Orange : FColor::Yellow;
		const FVector Ear = Z1Coords::ToUE(At.X, At.Y + 1.6f, At.Z), Source = Z1Coords::ToUE(From.X, From.Y, From.Z);
		DrawDebugLine(World, Ear, Source, Colour, false, 0.55f, 0, 1.5f);
		DrawDebugSphere(World, Source, 25.f, 8, Colour, false, 0.55f);
		const double Path = Z1Num(Note, TEXT("len"), -1);
		const FString Text = Path < 0 ? FString::Printf(TEXT("%s %.0f m: walls swallowed it"), *Kind, Z1Num(Note, TEXT("r")))
			: FString::Printf(TEXT("%s %.0f m: path %.1f, %.0f%% got through, hears to %.1f: %s"), *Kind, Z1Num(Note, TEXT("r")), Path, 100 * Z1Num(Note, TEXT("T")), Z1Num(Note, TEXT("er")), *Came);
		DrawDebugString(World, Ear + FVector(0, 0, 40), Text, nullptr, Colour, 0.55f, true);
	}
}

void AZ1AudioModule::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Message.IsValid()) return;
	const FJsonObject& M = *Message;
	auto At = [&M]() { return Z1Sound(Z1Num(M, TEXT("x")), Z1Num(M, TEXT("y")), Z1Num(M, TEXT("z"))); };
	const bool bMine = static_cast<int32>(Z1Num(M, TEXT("id"), -2)) == Game->MyId;
	if (Type == TEXT("welcome"))
	{
		HearingAsked = 0;    // a new connection: the server has forgotten
		Mixer.Silence();
		Environment.Zombies.clear();
		Environment.Far.clear();
		Dead.Clear();
		People.Clear();
		Lunging.Reset();
		Agitated.Reset();
		Unbuilt.Reset();
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (M.TryGetArrayField(TEXT("structs"), List))
			for (const TSharedPtr<FJsonValue>& V : *List)
				if (V.IsValid() && V->Type == EJson::Object) HandleStruct(*V->AsObject(), false);
		return;
	}
	if (Type == TEXT("struct")) { HandleStruct(M, true); return; }
	if (Type == TEXT("structGone")) { Unbuilt.Remove(static_cast<int32>(Z1Num(M, TEXT("id"), -1))); return; }
	if (Type == TEXT("actorGone")) { People.Forget(static_cast<int32>(Z1Num(M, TEXT("id"), -1))); return; }
	if (Type == TEXT("agit"))
	{
		const int32 Building = static_cast<int32>(Z1Num(M, TEXT("b"), -1));
		Agitated.Add(Building, {Z1Num(M, TEXT("level")), GetWorld()->GetTimeSeconds()});
		return;
	}
	if (Type == TEXT("shot")) { if (!bMine) HearShot(M); return; }
	if (Type == TEXT("swing"))
	{
		const z1::audio::Vec3* Body = bMine ? nullptr : People.Where(static_cast<int32>(Z1Num(M, TEXT("id"), -1)));
		if (Body) Mixer.Play("swing_mid", {Body->X, Body->Y + 1.2f, Body->Z}, 16.f, 0.55f);
		return;
	}
	if (Type == TEXT("blood"))
	{
		bool bHead = false;
		M.TryGetBoolField(TEXT("head"), bHead);
		Mixer.Play("hit", At(), 26.f, bHead ? 0.8f : 0.55f);
		return;
	}
	if (Type == TEXT("pour")) { Mixer.Play("z_scream", At(), 120.f, 0.7f); return; }
	if (Type == TEXT("fire")) { Mixer.Fire(At(), static_cast<float>(Z1Num(M, TEXT("s"), 1))); return; }
	if (Type == TEXT("hurt")) { Mixer.Own("hit", 0.5f); return; }    // the player folder sends the grunt
	if (Type == TEXT("rank")) { Mixer.Own("toll", 0.3f, z1::audio::EBus::Music); return; }
	if (Type == TEXT("zdead"))
	{
		double Id = -1;
		if (!Message->TryGetNumberField(TEXT("id"), Id)) return;
		for (z1::audio::Zombie& Z : Environment.Zombies) if (Z.Id == static_cast<int32>(Id)) Z.State = 9;
		Dead.Forget(static_cast<int32>(Id));
		return;
	}
	if (Type == TEXT("heard")) { DrawHeard(M); return; }
	if (Type != TEXT("sound")) return;
	z1::audio::ServerSound S;
	FString Kind;
	double X = 0, Y = 0, Z = 0, R = 30, By = -2;
	if (!Message->TryGetStringField(TEXT("k"), Kind)) return;
	Message->TryGetNumberField(TEXT("x"), X);
	Message->TryGetNumberField(TEXT("y"), Y);
	Message->TryGetNumberField(TEXT("z"), Z);
	Message->TryGetNumberField(TEXT("r"), R);
	Message->TryGetNumberField(TEXT("by"), By);
	S.Kind = TCHAR_TO_UTF8(*Kind);
	S.At = {static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z)};
	S.Radius = static_cast<float>(R);
	S.Mine = static_cast<int32>(By) == Game->MyId;
	// the server answers before your swing has landed: keep its thud for the moment it does
	const bool bBlow = Kind == TEXT("chop") || Kind == TEXT("hammer") || Kind == TEXT("place");
	if (S.Mine && bBlow && GetWorld()->GetTimeSeconds() < Game->LocalImpactAt)
	{
		Later.push_back({Game->LocalImpactAt, S});
		return;
	}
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
		if (Id == Gun) { OwnShot(Id); return; }
	}
	UZ1GameSubsystem* Game = GameState();
	// your own feet: how loud depends on how fast you are going, the sound on what is under you
	if (Id == "step_dirt" || Id == "step_wood")
	{
		const z1::audio::Vec3 Feet = Z1Sound(GamePos.X, GamePos.Y, GamePos.Z);
		Mixer.Step(z1::audio::MoveFromSpeed(OwnSpeed), SurfaceAt(Feet));
		return;
	}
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
	if (Cue.LowPass > 0) LowPass = LowPass > 0 ? FMath::Min(LowPass, Cue.LowPass) : Cue.LowPass;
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
	TraceSeconds = 0;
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

	for (size_t I = 0; I < Later.size();)
	{
		if (GetWorld()->GetTimeSeconds() < Later[I].first) { ++I; continue; }
		Mixer.Sound(Later[I].second);
		Later.erase(Later.begin() + I);
	}

	const int32 Watch = CVarZ1Hearing.GetValueOnGameThread() != 0 ? 1 : 0;
	if (Watch != HearingAsked && Game->IsWorldLoaded())
	{
		TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
		Body->SetNumberField(TEXT("on"), Watch);
		if (Game->Send(TEXT("hearing"), Body)) HearingAsked = Watch;
	}

	double Value = 0;
	Environment.Hour = static_cast<float>(Game->Hour);
	if (Game->You->TryGetNumberField(TEXT("hp"), Value)) Environment.Hp = static_cast<float>(Value);
	if (Game->You->TryGetNumberField(TEXT("stamina"), Value)) Environment.Stamina = static_cast<float>(Value);
	Environment.Dead = Environment.Hp <= 0;
	const FVector Feet = Game->ViewerGamePos();
	const float Moved = static_cast<float>(FVector2D(Feet.X - LastFeet.X, Feet.Z - LastFeet.Z).Size());
	LastFeet = Feet;
	if (DeltaSeconds > 0 && Moved < 3.f) OwnSpeed += (Moved / DeltaSeconds - OwnSpeed) * FMath::Min(1.f, DeltaSeconds * 8.f);
	SlowTimer -= DeltaSeconds;
	if (SlowTimer <= 0) { SlowTimer = 0.2; Slow(); }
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
		if (L.Level * BusGain(z1::audio::EBus::Sfx) < 0.001f) continue;
		const std::string Key = "loop/" + Pair.first;
		float Tier = z1::audio::TierLowPassHz(L.Tier);
		if (L.LowPass > 0) Tier = Tier > 0 ? FMath::Min(Tier, L.LowPass) : L.LowPass;
		UpdateLoop(Key, L.Name, L.Level * BusGain(z1::audio::EBus::Sfx), true, Z1Coords::ToUE(L.At.X, L.At.Y, L.At.Z),
			Deaf > 0 && (Tier == 0 || Deaf < Tier) ? Deaf : Tier);
		Wanted.Add(UTF8_TO_TCHAR(Key.c_str()));
	}
	for (const auto& Pair : Mixer.Beds())
	{
		const z1::audio::Bed& B = Pair.second;
		// a bed or loop nobody can hear gives its voice back: the engine only plays about 32 at once
		if (B.Level * BusGain(B.Bus) < 0.001f) continue;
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
