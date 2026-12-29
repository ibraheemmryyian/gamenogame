// The client's view of the horde, as plain C++ (no Unreal types) so it builds and tests anywhere.
// Port of godot/player/characters/zombie_horde.gd (itself client/src/render/horde.js). The server
// simulates every zombie; this only plays its snapshots back and picks what each body should be doing.
//
// Coordinates and angles are the server's: metres, y up, yaw with forward = (sin yaw, cos yaw) in (x, z).
#pragma once

#include "Z1Constants.h"
#include "Z1Protocol.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <unordered_map>
#include <vector>

namespace z1
{
constexpr uint8_t ZombieFlagLunge = 8;

enum class EZClip : uint8_t
{
	Idle, Idle2, Walk1, Walk2, Limp, Jog, Run, Crawl, Attack1, Attack2, Lunge, Stagger, Fall, GetUp, Climb, Die1, Die2, Count
};

// Row/Frames index the baked vertex-animation texture. Speed is the ground speed the clip was captured at.
struct ClipInfo { int Row; int Frames; float Fps; float Speed; bool Loop; };
using ClipTable = std::array<ClipInfo, static_cast<size_t>(EZClip::Count)>;
ClipTable DefaultClips();

// One body to draw this frame. The animation fields are what a vertex-animation material needs:
// blend rows Row0 -> Row1 by RowT, then towards PrevRow by PrevWeight. PrevRow < 0 marks a far-crowd
// body whose loop runs in the shader: Row0 = first row, Row1 = frame count, RowT = phase, PrevRow = -fps.
struct HordeInstance
{
	int32_t Id = 0;
	int Variant = 0;
	int Lod = 0;
	bool CastShadow = false;
	float X = 0, Y = 0, Z = 0, Yaw = 0, Scale = 1;
	float Row0 = 0, Row1 = 0, RowT = 0, PrevRow = 0, PrevWeight = 0, Seed = 0;
	EZClip Clip = EZClip::Idle;
	float ClipFraction = 0;
	uint8_t State = Zs::DORMANT;   // the server's state; far-crowd bodies keep the default
	uint8_t Type = Zt::WALKER;
	uint8_t Flags = 0;             // the record's flags: Zm says which arms are gone
};

struct LungeEvent { int32_t Id; float X, Y, Z; };

// What the sound engine needs to know about one body.
struct ZombieHeard { int32_t Id; float X, Y, Z; uint8_t State, Type; };

struct HordeConfig
{
	double Delay = 0.12;        // positions are played this far behind the newest snapshot
	float LodDistance[4] = {0.f, 14.f, 40.f, 95.f};
	float LodScale = 1.f;
	float MaxDistance = 330.f;
	float ShadowDistance = 45.f;
	int MaxCorpses = 60;
	int CrowdBudget = 6000;     // far-horde bodies drawn at most
	// one per zombie look (ArtSource/Characters), so that every look walks the streets
		std::vector<float> VariantScales = {1.0171f, 0.9486f, 0.9943f, 0.9429f, 0.9886f, 1.0057f, 0.9314f, 1.04f, 1.0457f, 1.0343f,
			0.9971f, 0.9571f, 1.0229f, 0.9657f, 1.0114f, 1.0286f, 0.9543f, 0.9371f, 0.9829f, 1.04f, 1.0f, 0.9714f};
};

class HordeSim
{
public:
	explicit HordeSim(HordeConfig InConfig = HordeConfig(), ClipTable InClips = DefaultClips());

	// Now is the client's own monotonic clock in seconds, the same one passed to Step.
	void Apply(const ZombieSnapshot& Snapshot, double Now);
	void Kill(int32_t Id, float X, float Y, float Z, float Yaw);
	void ApplySwarm(const SwarmFrame& Frame, double Now);
	// A shot that killed also says which way it went: a body that died just now falls with it.
	bool FallAway(float X, float Z, float DirX, float DirZ);
	void Clear();

	// Advance every body and list what to draw from a camera at (CamX, CamY, CamZ).
	void Step(float Dt, double Now, float CamX, float CamY, float CamZ, std::vector<HordeInstance>& Out);
	// The far crowd. Call a few times a second; bodies move in the material between calls.
	void BuildCrowd(double Now, float CamX, float CamZ, const std::function<float(float, float)>& HeightAt,
		std::vector<HordeInstance>& Out) const;

	std::vector<LungeEvent> TakeLunges();
	void ListHeard(std::vector<ZombieHeard>& Out) const;
	size_t LiveCount() const { return Live.size(); }
	size_t CorpseCount() const { return Corpses.size(); }
	HordeConfig& Settings() { return Config; }

private:
	static constexpr int Samples = 4;
	struct Body
	{
		int32_t Id = 0;
		uint32_t Hash = 0;
		int Variant = 0;
		float Seed = 0, Scale = 1;
		double T[Samples] = {};
		float P[Samples][4] = {};
		int N = 0;
		uint8_t State = Zs::DORMANT, NextState = Zs::DORMANT;
		bool HasNext = false;
		double NextStateTime = 0;
		int PrevState = -1;
		uint8_t Type = Zt::WALKER;
		float SnapSpeed = 0, X = 0, Y = 0, Z = 0, Yaw = 0, LastX = 0, LastZ = 0;
		float Speed = -1;       // smoothed ground speed, < 0 until first known
		bool HasClip = false;
		EZClip Clip = EZClip::Idle;
		float Frame = 0, Row0 = 0, Row1 = 0, RowT = 0, PrevRow = 0, Blend = 0;
		int Attacks = 0;
		unsigned Generation = 0;
		uint8_t Flags = 0;
		bool Lunging = false, Dead = false, HasTarget = false;
		float DeadFor = 0;
		float TargetX = 0, TargetY = 0, TargetZ = 0;
	};

	Body NewBody(int32_t Id) const;
	const ClipInfo& Info(EZClip Clip) const { return Clips[static_cast<size_t>(Clip)]; }
	void SetClip(Body& B, EZClip Clip, bool Restart) const;
	void Choose(Body& B);
	void Advance(Body& B, float Dt) const;
	HordeInstance ToInstance(const Body& B, float Distance) const;

	HordeConfig Config;
	ClipTable Clips;
	std::unordered_map<int32_t, Body> Live, Corpses;
	std::deque<int32_t> CorpseOrder;
	std::vector<LungeEvent> Lunges;
	SwarmFrame Swarm;
	double SwarmAt = 0;
	double ClockOffset = 0;
	bool HaveClock = false;
	unsigned Generation = 0;
};
}
