// How each body carries itself, on top of whatever clip it is playing: its own slouch and gait, stumbles,
// looking about when nothing is happening, the jolt of a hit, the heave of a lunge, a climb, a shoulder into
// a door. Offsets for the whole body, so they work on the placeholder shapes and on any skeleton's clips.
// Only looks: the server still decides where every zombie is and what it can be hit by. Plain C++.
#pragma once

#include "Z1Horde.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace z1
{
// degrees and metres, in the body's own frame
struct Motion
{
	float Lean = 0;                 // forward
	float Roll = 0;                 // to its right
	float Twist = 0;                // turned to its right
	float Forward = 0, Height = 0;
	float Width = 1;                // girth, so two of the same look are not twins
	float Size = 1;                 // all over, by kind: a brute stands a head above
	float GaitRate = 1;             // how fast the legs cycle against the ground covered
	const char* Clip = nullptr;     // play this instead of the usual clip, held at ClipAt
	float ClipAt = 0;
};

// what one body is like, from its id alone
struct Traits
{
	float Slouch = 0, Tilt = 0, Wobble = 0, Width = 1, Stride = 1;
	float LookPeriod = 6, LookReach = 25, TwitchPeriod = 7, StumblePeriod = 11, Phase = 0;
	float Side = 1;                 // the shoulder it favours, +1 or -1
};
Traits TraitsOf(int32_t Id);

// Ground covered by one whole loop of a walk, limp or run as Tools/art/build_characters.py bakes it, measured
// off the planted foot, so feet don't skate. Seconds tells the two walk recordings apart: the long one holds
// two strides. Fallback for anything else, or a missing clip.
float LoopMetres(const char* Clip, float Seconds, float Fallback);

// Up close, one that is after you turns its face to you, hunches in, shivers and snaps its head over; attacking,
// it pushes at you. Adds to what Step gave. X,Z: where you stand.
void Menace(Motion& Into, const HordeInstance& Body, float X, float Z, double Now);

// where the server says a blow landed
enum HitPart : int { PartBody = 0, PartLegs = 1, PartArmL = 2, PartArmR = 3 };

// which of the imported looks (zombie_01..06 in order; 02 and 04 are women) a zombie of this kind wears
int LookFor(uint8_t Type, int Variant, int Looks);

class MotionSim
{
public:
	// the offsets for one body this frame; Now is a monotonic clock in seconds
	Motion Step(const HordeInstance& Body, double Now);

	// a bullet or blade landed at X,Z travelling along Dx,Dz: jolt the body nearest it. Returns its id, or -1.
	int32_t Hit(const std::vector<HordeInstance>& Bodies, float X, float Z, float Dx, float Dz, bool Head, double Now, int Part = 0);  // Part: HitPart
	// a door or barricade was struck at X,Z: whoever is attacking there throws its weight into it
	int Bash(const std::vector<HordeInstance>& Bodies, float X, float Z, double Now);

	void Forget(double Now);        // drop bodies not seen for a while; cheap to call every second
	void Clear() { Known.clear(); }
	size_t Size() const { return Known.size(); }

private:
	struct Memory
	{
		bool Started = false;
		EZClip Clip = EZClip::Idle;
		uint8_t State = 0;
		double ClipSince = 0, AlertAt = -100, HitAt = -100, BashAt = -100, Seen = 0;
		float HitLean = 0, HitRoll = 0, HitTwist = 0, HitPush = 0, HitDrop = 0;
	};
	std::unordered_map<int32_t, Memory> Known;
};
}
