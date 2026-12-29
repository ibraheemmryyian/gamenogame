#include "Z1Motion.h"

#include <cstring>

#include <algorithm>
#include <cmath>

namespace z1
{
namespace motiondetail
{
	constexpr float Pi = 3.14159265358979f;

	inline uint32_t Mix(uint32_t V)
	{
		V ^= V >> 16; V *= 0x7feb352dU; V ^= V >> 15; V *= 0x846ca68bU; V ^= V >> 16;
		return V;
	}
	// 0 to 1 and back over Length seconds, else 0
	inline float Pulse(double Since, double Length)
	{
		return Since < 0 || Since > Length ? 0.f : std::sin(Pi * static_cast<float>(Since / Length));
	}
}

float LoopMetres(const char* Clip, float Seconds, float Fallback)
{
	if (Seconds <= 0.f) return Fallback;
	const bool Long = Seconds > 1.8f;
	if (std::strcmp(Clip, "walk") == 0) return Long ? 1.67f : 1.26f;
	if (std::strcmp(Clip, "limp") == 0) return Long ? 1.9f : 1.24f;
	if (std::strcmp(Clip, "run") == 0) return 1.97f;
	return Fallback;
}

void Menace(Motion& Into, const HordeInstance& Body, float X, float Z, double Now)
{
	if (Body.State != Zs::ALERT && Body.State != Zs::CHASE && Body.State != Zs::ATTACK) return;
	if (Body.Clip == EZClip::Crawl || Body.Clip == EZClip::Die1 || Body.Clip == EZClip::Die2 || Body.Clip == EZClip::Fall
		|| Body.Clip == EZClip::GetUp || Body.Clip == EZClip::Climb) return;
	const float Dx = X - Body.X, Dz = Z - Body.Z;
	const float Near = std::fmin(1.f, std::fmax(0.f, (4.5f - std::sqrt(Dx * Dx + Dz * Dz)) / 3.f));
	if (Near <= 0.f) return;
	const float Turn = 6.2831853f * Body.Seed;
	const float Time = static_cast<float>(std::fmod(Now, 3600.0));

	// yaw grows to its left, Twist to its right
	float Off = std::atan2(Dx, Dz) - Body.Yaw;
	Off = std::atan2(std::sin(Off), std::cos(Off));
	Into.Twist += Near * std::fmin(35.f, std::fmax(-35.f, -Off * 57.29578f));
	Into.Lean += Near * (9.f + 3.f * std::sin(Time * 3.f + Turn));
	Into.Twist += Near * 2.5f * std::sin(Time * 23.f + Turn);
	if (std::fmod(Time * 0.8f + Body.Seed * 7.f, 1.7f) < 0.12f) Into.Roll += Near * (Body.Seed > 0.5f ? 14.f : -14.f);
	if (Body.State == Zs::ATTACK) Into.Forward += Near * 0.18f * std::fmax(0.f, std::sin(Time * 7.f + Turn));
}

int LookFor(uint8_t Type, int Variant, int Looks)
{
	if (Looks <= 0) return 0;
	const int V = Variant < 0 ? -Variant : Variant;
	static constexpr int Men[] = {0, 2, 4, 5}, Women[] = {1, 3};
	// with the whole cast loaded (zombie_01 to _22): the heavily built are the brutes, any of the women screams
	static constexpr int Heavy[] = {4, 12, 15, 18}, AllWomen[] = {1, 3, 6, 9, 11, 13, 16, 17};
	if (Type == Zt::BRUTE) return Looks >= 22 ? Heavy[V % 4] : Men[V % 4] % Looks;
	if (Type == Zt::SCREAMER) return Looks >= 22 ? AllWomen[V % 8] : Women[V % 2] % Looks;
	return V % Looks;
}

Traits TraitsOf(int32_t Id)
{
	uint32_t H = motiondetail::Mix(static_cast<uint32_t>(Id) * 2654435761U + 17U);
	auto Next = [&H](float A, float B)
	{
		H = motiondetail::Mix(H + 0x9e3779b9U);
		return A + (B - A) * static_cast<float>(H >> 8) / 16777215.f;
	};
	Traits T;
	T.Slouch = Next(-2.f, 11.f);
	T.Tilt = Next(-5.f, 5.f);
	T.Wobble = Next(1.5f, 6.f);
	T.Width = Next(0.92f, 1.1f);
	T.Stride = Next(0.82f, 1.22f);
	T.LookPeriod = Next(4.f, 9.f);
	T.LookReach = Next(10.f, 36.f);
	T.TwitchPeriod = Next(3.f, 11.f);
	T.StumblePeriod = Next(6.f, 19.f);
	T.Phase = Next(0.f, 30.f);
	T.Side = Next(0.f, 1.f) < 0.5f ? -1.f : 1.f;
	return T;
}

Motion MotionSim::Step(const HordeInstance& I, double Now)
{
	using motiondetail::Pi;
	using motiondetail::Pulse;
	const Traits T = TraitsOf(I.Id);
	Memory& M = Known[I.Id];
	if (!M.Started)
	{
		M.Started = true;
		M.Clip = I.Clip;
		M.State = I.State;
		M.ClipSince = Now - 100;       // first sight is not a new action
	}
	else
	{
		if (M.Clip != I.Clip) { M.Clip = I.Clip; M.ClipSince = Now; }
		if (M.State < Zs::ALERT && (I.State == Zs::ALERT || I.State == Zs::CHASE)) M.AlertAt = Now;
		M.State = I.State;
	}
	M.Seen = Now;

	Motion Out;
	Out.Width = T.Width;
	// told apart at a glance: the brute is big and broad, the screamer is a rake, the runner is lean
	if (I.Type == Zt::BRUTE) { Out.Width *= 1.32f; Out.Size = 1.2f; }
	else if (I.Type == Zt::SCREAMER) { Out.Width *= 0.78f; Out.Size = 0.96f; }
	else if (I.Type == Zt::RUNNER) Out.Width *= 0.9f;
	// lying, falling and getting up are all in the clip
	if (I.Clip == EZClip::Die1 || I.Clip == EZClip::Die2 || I.Clip == EZClip::Fall || I.Clip == EZClip::GetUp) return Out;

	const double Since = Now - M.ClipSince;
	const float Local = static_cast<float>(std::fmod(Now + T.Phase, 3600.0));
	const bool Crawls = I.Clip == EZClip::Crawl;
	const bool Stands = I.Clip == EZClip::Idle || I.Clip == EZClip::Idle2;
	const bool Walks = I.Clip == EZClip::Walk1 || I.Clip == EZClip::Walk2 || I.Clip == EZClip::Limp;
	const bool Runs = I.Clip == EZClip::Jog || I.Clip == EZClip::Run;

	if (!Crawls)
	{
		Out.Lean = T.Slouch;
		Out.Roll = T.Tilt * 0.6f;
	}

	if (Stands)
	{
		if (I.State == Zs::DORMANT)
		{
			// asleep on its feet: head down, barely swaying
			Out.Lean += 13.f;
			Out.Height = -0.04f;
			Out.Roll += 2.f * std::sin(Local * 0.9f);
		}
		else
		{
			// looks one way, holds, looks the other; a twitch now and then
			const float Turn = std::clamp(1.8f * std::sin(2 * Pi * Local / T.LookPeriod), -1.f, 1.f);
			Out.Twist = Turn * T.LookReach * (I.State >= Zs::ALERT ? 0.4f : 1.f);
			Out.Roll += 2.5f * std::sin(Local * 2.f);
			const float Twitch = Pulse(std::fmod(Local, T.TwitchPeriod), 0.22);
			Out.Twist += 17.f * T.Side * Twitch;
			Out.Roll += 7.f * T.Side * Twitch;
		}
	}
	else if (Walks || Runs)
	{
		if (Runs) Out.Lean += 7.f;
		Out.Roll += T.Wobble * std::sin(Local * (Runs ? 9.f : 4.2f)) * (I.Clip == EZClip::Limp ? 1.4f : 1.f);
		const float Trip = Pulse(std::fmod(Local, T.StumblePeriod), 0.75);
		Out.Lean += 21.f * Trip;
		Out.Roll += 10.f * T.Side * Trip;
		Out.Height -= 0.09f * Trip;
		Out.GaitRate = 1.f - 0.7f * Trip;
	}
	else if (I.Clip == EZClip::Attack1 || I.Clip == EZClip::Attack2)
	{
		const float Swing = std::sin(Pi * std::clamp(I.ClipFraction, 0.f, 1.f));
		Out.Forward = 0.18f * Swing;
		Out.Twist = 8.f * T.Side * Swing;
	}
	else if (I.Clip == EZClip::Lunge)
	{
		// coil, then throw itself forward
		const float U = static_cast<float>(std::clamp(Since / 0.6, 0.0, 1.0));
		if (U < 0.22f)
		{
			Out.Height = -0.13f * (U / 0.22f);
			Out.Lean += 12.f * (U / 0.22f);
		}
		else
		{
			const float V = std::sin(Pi * (U - 0.22f) / 0.78f);
			Out.Height = -0.13f * std::max(0.f, 1.f - (U - 0.22f) / 0.2f) + 0.14f * V;
			Out.Forward = 0.45f * V;
			Out.Lean += 12.f * std::max(0.f, 1.f - (U - 0.22f) / 0.5f) + 18.f * V;
		}
	}
	else if (I.Clip == EZClip::Stagger)
	{
		const float Jolt = std::sin(Pi * std::clamp(I.ClipFraction, 0.f, 1.f));
		Out.Forward = -0.22f * Jolt;
		Out.Roll += 8.f * T.Side * Jolt;
	}
	else if (I.Clip == EZClip::Climb && Since >= 1.3)
	{
		// still on the heap: clawing up over the backs of the ones below, head first
		Out.Lean += -48.f + 7.f * std::sin(Local * 7.f);
		Out.Roll += 13.f * std::sin(Local * 5.3f);
		Out.Height = 0.22f + 0.08f * std::sin(Local * 10.6f);
		Out.Clip = "crawl";
		Out.ClipAt = Local * 0.9f - std::floor(Local * 0.9f);
	}
	else if (I.Clip == EZClip::Climb)
	{
		// arms over the sill first, then the body hauled up and dropped on the far side
		const float Arc = Pulse(std::min(Since, 1.3), 1.3);
		Out.Height = 0.85f * Arc;
		Out.Lean += 34.f * Arc;
		Out.Roll += 11.f * T.Side * Arc;
		Out.Clip = "lunge";
		Out.ClipAt = 0.5f;
	}

	if (!Crawls && I.Clip != EZClip::Climb)
	{
		if (I.Type == Zt::BRUTE && (Walks || Runs)) Out.Roll += 6.f * std::sin(Local * 2.6f);    // rolls its weight from leg to leg
		else if (I.Type == Zt::RUNNER && (Walks || Runs)) Out.Lean += 10.f;                      // head down and coming
		else if (I.Type == Zt::SCREAMER && I.State >= Zs::ALERT && I.State != Zs::ATTACK)
		{
			// throws its head back to call, shaking with it
			const float Call = Pulse(std::fmod(Local, 3.4f), 1.1);
			Out.Lean -= 24.f * Call;
			Out.Twist += 5.f * Call * std::sin(Local * 31.f);
		}
	}

	// startled: it rears back before it comes
	Out.Lean -= 14.f * Pulse(Now - M.AlertAt, 0.55);

	// throwing a shoulder into the door
	const float Slam = Pulse(Now - M.BashAt, 0.45);
	Out.Lean += 22.f * Slam;
	Out.Forward += 0.24f * Slam;
	Out.Twist += 26.f * T.Side * Slam;

	// the jolt of a hit dies away with a wobble
	const double Ago = Now - M.HitAt;
	if (Ago >= 0 && Ago < 1.0)
	{
		const float A = static_cast<float>(Ago);
		const float Ring = std::exp(-A / 0.18f) * std::cos(A * 11.f);
		const float Settle = std::exp(-A / 0.22f);
		const float Scale = Crawls ? 0.3f : 1.f;
		Out.Lean += M.HitLean * Ring * Scale;
		Out.Roll += M.HitRoll * Ring * Scale;
		Out.Twist += M.HitTwist * Settle * Scale;
		Out.Forward += M.HitPush * Settle * Scale;
		Out.Height -= M.HitDrop * std::exp(-A / 0.3f);
		Out.GaitRate *= 1.f - 0.6f * Settle;
	}
	return Out;
}

int32_t MotionSim::Hit(const std::vector<HordeInstance>& Bodies, float X, float Z, float Dx, float Dz, bool Head, double Now, int Part)
{
	const HordeInstance* Best = nullptr;
	float Closest = 1.3f;
	for (const HordeInstance& I : Bodies)
	{
		if (I.State == Zs::DEAD) continue;
		const float D = std::hypot(I.X - X, I.Z - Z);
		if (D < Closest) { Closest = D; Best = &I; }
	}
	if (!Best) return -1;
	const float Length = std::max(1e-4f, std::hypot(Dx, Dz));
	const float Fx = std::sin(Best->Yaw), Fz = std::cos(Best->Yaw);
	const float Rx = -std::cos(Best->Yaw), Rz = std::sin(Best->Yaw);
	const float Along = (Dx * Fx + Dz * Fz) / Length;       // + struck from behind
	const float Across = (Dx * Rx + Dz * Rz) / Length;      // + driven to its right
	const float Off = (X - Best->X) * Rx + (Z - Best->Z) * Rz;
	Memory& M = Known[Best->Id];
	const float Force = Head ? 24.f : 13.f;
	M.HitAt = Now;
	M.HitLean = Force * Along;
	M.HitRoll = Force * Across;
	M.HitTwist = std::abs(Off) > 0.08f ? (Off > 0 ? -1.f : 1.f) * Along * (Head ? 10.f : 22.f) : 0.f;
	M.HitPush = 0.16f * Along * (Head ? 1.3f : 1.f);
	M.HitDrop = 0.f;
	if (Part == PartLegs)
	{
		// the knee goes: down and forward
		M.HitLean = 22.f;
		M.HitDrop = 0.3f;
	}
	else if (Part == PartArmL || Part == PartArmR)
	{
		// spun round by the shoulder that took it: a blow from in front throws that shoulder back
		M.HitTwist = (Part == PartArmL ? -1.f : 1.f) * (Along > 0 ? -1.f : 1.f) * 38.f;
		M.HitRoll = (Part == PartArmL ? -1.f : 1.f) * 9.f;
	}
	if (Best->Type == Zt::BRUTE) { M.HitLean *= 0.35f; M.HitRoll *= 0.35f; M.HitTwist *= 0.35f; M.HitPush *= 0.3f; M.HitDrop = 0.f; }
	return Best->Id;
}

int MotionSim::Bash(const std::vector<HordeInstance>& Bodies, float X, float Z, double Now)
{
	int Struck = 0;
	for (const HordeInstance& I : Bodies)
	{
		if (I.State != Zs::ATTACK || std::hypot(I.X - X, I.Z - Z) > 2.4f) continue;
		// not all on the same beat
		Known[I.Id].BashAt = Now + TraitsOf(I.Id).Phase / 30.f * 0.22;
		++Struck;
	}
	return Struck;
}

void MotionSim::Forget(double Now)
{
	for (auto It = Known.begin(); It != Known.end();)
	{
		if (Now - It->second.Seen > 5) It = Known.erase(It);
		else ++It;
	}
}
}
