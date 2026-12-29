// What should be heard, how loud and from where, as plain C++. Port of godot/audio/game_audio.gd
// (itself client/src/audio/index.js). This decides; whoever owns the speakers plays the cues.
//
// Positions are the server's: metres, y up.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace z1::audio
{
struct Vec3 { float X = 0, Y = 0, Z = 0; };

enum class EBus : uint8_t { Sfx, Horde, Ambience, Music, Ui };
// how a voice reaches you: each tier has its own low-pass
enum class ETier : uint8_t { Near, Far, Distant, Muffled, Blocked };
float TierLowPassHz(ETier Tier);                 // 0 = no filter

struct Cue
{
	std::string Name;                            // sound recipe: "pistol", "z_alert", ...
	bool Positional = false;
	Vec3 At;
	float Gain = 1, Rate = 1, Delay = 0, Pan = 0;
	EBus Bus = EBus::Sfx;
	ETier Tier = ETier::Near;
	float Weight = 1;                            // for stealing voices when all are busy
	float LowPass = 0;                           // Hz, on top of the tier's: how dull the way here made it. 0 = none
};

struct Path { float Distance = 0, Gain = 0; ETier Tier = ETier::Near; bool Blocked = false; Vec3 From; float LowPass = 0; };   // From: where it seems to come from
// how a sound got here through and round buildings (Z1Acoustics.h). Shaped false = open air, nothing to say
struct Travelled { bool Shaped = false, Reached = false; float Length = 0, Through = 1, Clear = 1; Vec3 From; };
struct EchoAt { Vec3 At; float Length = 0; };    // a reflection off a building front
// how the room you stand in answers (Z1Acoustics.h MeasureRoom): seconds to die away, seconds wall to wall, Hz it dulls above
struct RoomTone { bool Indoors = false; float Rt60 = 0, Delay = 0, Damp = 0; };
struct Loop { std::string Name; Vec3 At; float Radius = 0, Level = 0, Gain = 0, Target = 0; double Until = 0, Next = 0; ETier Tier = ETier::Far; float LowPass = 0; };
struct Bed { float Level = 0, Target = 0, Tau = 1; EBus Bus = EBus::Ambience; bool Positional = false, Muffled = false; Vec3 At; };

struct Zombie { int32_t Id; float X, Y, Z; int State; int Type; };   // shared/constants.js ZS, ZT
struct FarCell { float X = 0, Z = 0; int Awake = 0; };          // the awake horde beyond the server's zombie radius
struct HordeSummary { float Near = 0, Mid = 0, Far = 0, Weight = 0, Nearest = 999; int Awake = 0, AwakeNear = 0; Vec3 At; };
HordeSummary SummarizeHorde(const std::vector<Zombie>& Zombies, const Vec3& Ears, const std::vector<FarCell>& Far = {});

struct Environment
{
	std::vector<Zombie> Zombies;
	std::vector<FarCell> Far;
	float Agitation = 0, Hour = 12, Rain = 0, Wind = 0, Hp = 100, Stamina = 100, Tension = 0, City = 0;
	bool Panting = false, Dead = false;
};

struct ServerSound { std::string Kind; Vec3 At; float Radius = 30; bool Mine = false; };

// When every voice is busy: index of the one to drop for a new voice of this weight, or -1 to skip the new one.
int VoiceToSteal(const std::vector<float>& Weights, float NewWeight);
constexpr int MaxVoices = 30;

class Mixer
{
public:
	// world hooks, both optional. Raycast returns how far along a->b the ray gets (1 = clear).
	std::function<float(const Vec3&, const Vec3&)> Raycast;
	// (source, ears, radius, how far the player could hear it, what kind of noise)
	std::function<Travelled(const Vec3&, const Vec3&, float, float, const std::string&)> Route;
	std::function<std::vector<EchoAt>(const Vec3&, const Vec3&)> Echo;   // (source, ears)
	std::function<std::string(const Vec3&)> RoomAt;    // "" outdoors, "room", "hall"
	std::function<bool(const std::string&)> HasSound;  // unset = assume yes

	explicit Mixer(uint32_t Seed = 0x5eed5eedU) : Random(Seed ? Seed : 1) {}

	void Listener(const Vec3& Pos, const std::string& Room);
	Path PathTo(const Vec3& Pos, float Radius, const std::string& Name = std::string()) const;

	void Sound(const ServerSound& M);
	void Shot(const std::string& Noise);
	void Step(int Move, const std::string& Surface);           // 1 sneak, 2 walk, 3 run
	void StepAt(float Speed, const Vec3& At, const std::string& Surface);
	void Impact(const Vec3& At, const std::string& Kind);
	void Whizz(const Vec3& At);
	void Fire(const Vec3& At, float Seconds);                 // ground burning where a molotov broke
	void Shell(const std::string& Item, const Vec3& At, const std::string& Surface);
	void Swing(float Rate, float Damage, float Reach, bool HasDamage);
	void Use(const std::string& ItemKind);
	void HitConfirm(bool Kill);
	void Play(const std::string& Name, const Vec3& At, float Radius, float Gain, EBus Bus = EBus::Sfx,
		float Priority = 0, float Delay = 0, bool Travel = true, float Rate = 1);
	void Own(const std::string& Name, float Gain, EBus Bus = EBus::Sfx, float Delay = 0, float Pan = 0, float Rate = 1);

	void Update(double Dt, const Environment& Env);
	void Silence();

	std::vector<Cue> TakeCues();
	const std::map<std::string, Loop>& Loops() const { return LoopMap; }
	const std::map<std::string, Bed>& Beds() const { return BedMap; }
	float DuckGain() const { return Duck; }              // multiplies Horde, Ambience and Music
	float WorldLowPassHz() const { return Deaf; }        // ears ringing or dead
	float RingGain() const { return Ringing; }
	float Calm() const { return CalmLevel; }
	bool Indoors() const { return Indoor; }
	// how far a noise of this radius reaches your ears in this weather: your own and the ambience are not touched
	float HearingReach(float Radius) const;
	void SetRoom(const RoomTone& Tone) { Walls = Tone; }

private:
	float Rand();                                        // [0, 1)
	float Rand(float A, float B) { return A + Rand() * (B - A); }
	void DuckTo(float Depth, float Release);
	void Reverberate(const Cue& Dry);
	void Roll(const Vec3& From, float Radius, float Gain);
	void Reflect(const std::string& Name, const Vec3& From, float Gain, float Delay);
	void Ring(float Amount);
	void StartLoop(const std::string& Key, const std::string& Name, const Vec3& At, float Radius, float Ttl, float Gain);
	void SetBed(const std::string& Name, float Target, EBus Bus, float Tau, const Vec3* At = nullptr, bool Muffled = false);
	void UpdateBeds(const Environment& Env, const HordeSummary& H);
	void VoiceZombies(const std::vector<Zombie>& Zombies);
	float RayTo(const Vec3& B) const { return Raycast ? Raycast(Ears, B) : 1.f; }
	std::string Room(const Vec3& P) const { return RoomAt ? RoomAt(P) : std::string(); }
	std::string Surface(const std::string& Given) const { return Given.empty() ? "dirt" : Given; }

	Vec3 Ears{0, 1.6f, 0};
	bool Indoor = false;
	float Rain = 0, Wind = 0;                            // of the last Update: they shorten how far you hear
	RoomTone Walls;
	double Rang = -1;                                    // when the room last answered
	bool Carried = false;                                // inside Sound(): the radius already allows for the weather
	double Now = 0;
	uint32_t Random;
	std::vector<Cue> Cues;
	std::map<std::string, Loop> LoopMap;
	std::map<std::string, Bed> BedMap;
	std::unordered_map<std::string, double> Timers;
	std::unordered_map<int32_t, int> LastState;
	std::unordered_map<int32_t, double> NextVoice;
	float Duck = 1, DuckRelease = 0, Deaf = 20000, Ringing = 0, Tension = 0, CalmLevel = 1, Foot = 0.12f;
	double DuckHold = -1;
	bool Recovering = false;
	int Gear = 0;
};
}
