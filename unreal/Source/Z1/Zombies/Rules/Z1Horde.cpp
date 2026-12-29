#include "Z1Horde.h"

#include <algorithm>
#include <cmath>

namespace z1
{
namespace hordedetail
{
	constexpr float Pi2 = 6.28318530717958647692f;

	inline uint32_t Mix(uint32_t V)
	{
		V ^= V >> 16; V *= 0x7feb352dU; V ^= V >> 15; V *= 0x846ca68bU; V ^= V >> 16;
		return V;
	}
	inline float LerpAngle(float A, float B, float T)
	{
		float D = std::fmod(B - A, Pi2);
		D = std::fmod(2.f * D, Pi2) - D;
		return A + D * T;
	}
	inline float Wrap(float V, float Size) { const float M = std::fmod(V, Size); return M < 0 ? M + Size : M; }
}

ClipTable DefaultClips()
{
	// the clip list of godot/player/assets/humans.json (CMU motion capture, z_ clips)
	ClipTable C{};
	auto Set = [&C](EZClip Id, int Row, int Frames, float Speed, bool Loop) { C[static_cast<size_t>(Id)] = {Row, Frames, 30.f, Speed, Loop}; };
	Set(EZClip::Idle, 0, 104, 0, true);       Set(EZClip::Idle2, 104, 90, 0, true);
	Set(EZClip::Walk1, 194, 76, 0.728f, true); Set(EZClip::Walk2, 270, 89, 0.581f, true);
	Set(EZClip::Limp, 359, 51, 0.481f, true);  Set(EZClip::Jog, 410, 24, 2.847f, true);
	Set(EZClip::Run, 434, 22, 3.574f, true);   Set(EZClip::Crawl, 972, 48, 0.56f, true);
	Set(EZClip::Attack1, 1100, 29, 0, false);  Set(EZClip::Attack2, 1129, 26, 0, false);
	Set(EZClip::Lunge, 1593, 17, 0, false);    Set(EZClip::Stagger, 1155, 24, 0, false);
	Set(EZClip::Fall, 828, 32, 0, false);      Set(EZClip::GetUp, 910, 62, 0, false);
	Set(EZClip::Climb, 1060, 40, 0, true);     Set(EZClip::Die1, 1020, 40, 0, false);
	Set(EZClip::Die2, 784, 44, 0, false);
	return C;
}

HordeSim::HordeSim(HordeConfig InConfig, ClipTable InClips) : Config(std::move(InConfig)), Clips(InClips)
{
	if (Config.VariantScales.empty()) Config.VariantScales = {1.f};
}

HordeSim::Body HordeSim::NewBody(int32_t Id) const
{
	Body B;
	B.Id = Id;
	B.Hash = hordedetail::Mix(static_cast<uint32_t>(Id) * 7919U + 4242U) & 0x7fffffffU;
	B.Variant = static_cast<int>(B.Hash % Config.VariantScales.size());
	B.Seed = ((B.Hash >> 8) & 1023) / 1023.f;
	B.Scale = 0.95f + ((B.Hash >> 18) & 63) / 63.f * 0.11f;
	B.Frame = static_cast<float>(B.Hash & 255);
	return B;
}

void HordeSim::Apply(const ZombieSnapshot& Snapshot, double Now)
{
	++Generation;
	const double Offset = Snapshot.Time - Now;
	if (!HaveClock || std::fabs(Offset - ClockOffset) > 2.0) ClockOffset = Offset;
	else ClockOffset += (Offset > ClockOffset ? 0.25 : 0.02) * (Offset - ClockOffset);
	HaveClock = true;

	for (const ZombieRec& R : Snapshot.List)
	{
		auto Found = Live.find(R.Id);
		if (Found == Live.end())
		{
			if (R.State == Zs::DEAD && Corpses.count(R.Id)) continue;
			Found = Live.emplace(R.Id, NewBody(R.Id)).first;
		}
		Body& B = Found->second;
		if (B.N > 0 && std::hypot(R.X - B.LastX, R.Z - B.LastZ) > 12.f) B.N = 0;   // teleported: forget history
		const int K = B.N % Samples;
		B.T[K] = Snapshot.Time;
		B.P[K][0] = R.X; B.P[K][1] = R.Y; B.P[K][2] = R.Z; B.P[K][3] = R.Yaw;
		++B.N;
		B.LastX = R.X; B.LastZ = R.Z;
		B.Generation = Generation;
		B.SnapSpeed = R.Speed;
		B.Type = R.Type;
		B.NextState = R.State;
		B.NextStateTime = Snapshot.Time;
		B.HasNext = true;
		B.Flags = R.Flags;
		if (B.N == 1) { B.X = R.X; B.Y = R.Y; B.Z = R.Z; B.Yaw = R.Yaw; B.State = R.State; }
	}
	if (Snapshot.Full)
	{
		for (auto It = Live.begin(); It != Live.end();)
		{
			if (It->second.Generation != Generation) It = Live.erase(It);
			else ++It;
		}
	}
}

void HordeSim::Kill(int32_t Id, float X, float Y, float Z, float Yaw)
{
	if (Corpses.count(Id)) return;
	Body B;
	bool Settled = false;
	const auto Found = Live.find(Id);
	if (Found == Live.end())
	{
		// never seen alive: it already lies there
		B = NewBody(Id);
		B.X = X; B.Y = Y; B.Z = Z; B.Yaw = Yaw;
		Settled = true;
	}
	else
	{
		B = Found->second;
		B.HasTarget = true;
		B.TargetX = X; B.TargetY = Y; B.TargetZ = Z;
		Live.erase(Found);
	}
	B.Dead = true;
	B.State = Zs::DEAD;
	SetClip(B, (B.Hash & 512) ? EZClip::Die1 : EZClip::Die2, true);
	if (Settled) { B.Frame = Info(B.Clip).Frames - 1.f; B.Blend = 0; }
	Advance(B, 0.f);
	Corpses.emplace(Id, B);
	CorpseOrder.push_back(Id);
}

bool HordeSim::FallAway(float X, float Z, float DirX, float DirZ)
{
	Body* Best = nullptr;
	float Closest = 1.3f;
	for (auto& Pair : Corpses)
	{
		Body& B = Pair.second;
		if (B.DeadFor > 0.3f) continue;
		const float D = std::hypot((B.HasTarget ? B.TargetX : B.X) - X, (B.HasTarget ? B.TargetZ : B.Z) - Z);
		if (D < Closest) { Closest = D; Best = &B; }
	}
	if (!Best) return false;
	// shot in the face it goes over backwards (Die2), from behind onto its face (Die1)
	const EZClip Way = DirX * std::sin(Best->Yaw) + DirZ * std::cos(Best->Yaw) < 0 ? EZClip::Die2 : EZClip::Die1;
	if (Way != Best->Clip)
	{
		SetClip(*Best, Way, true);
		Advance(*Best, 0.f);
	}
	return true;
}

void HordeSim::ApplySwarm(const SwarmFrame& Frame, double Now) { Swarm = Frame; SwarmAt = Now; }

void HordeSim::Clear()
{
	Live.clear(); Corpses.clear(); CorpseOrder.clear(); Lunges.clear(); Swarm.Cells.clear();
	HaveClock = false;
}

void HordeSim::SetClip(Body& B, EZClip Clip, bool Restart) const
{
	if (B.HasClip && B.Clip == Clip && !Restart) return;
	B.PrevRow = B.RowT < 0.5f ? B.Row0 : B.Row1;
	B.Blend = B.HasClip ? 1.f : 0.f;
	const bool Had = B.HasClip;
	B.HasClip = true;
	B.Clip = Clip;
	const ClipInfo& C = Info(Clip);
	if (Restart || !C.Loop) B.Frame = 0;
	else if (Had) B.Frame = std::fmod(B.Frame / 60.f, 1.f) * C.Frames;
	else B.Frame = static_cast<float>((B.Hash >> 4) % static_cast<uint32_t>(std::max(1, C.Frames)));
}

void HordeSim::Choose(Body& B)
{
	const uint32_t H = B.Hash;
	const float S = B.Speed;
	const uint8_t St = B.State;
	if (St != B.PrevState)
	{
		const bool Seen = B.PrevState != -1;
		B.PrevState = St;
		if (St == Zs::FALL) { SetClip(B, EZClip::Fall, Seen); return; }
		if (St == Zs::GETUP) { SetClip(B, EZClip::GetUp, Seen); return; }
		if (St == Zs::STAGGER) { SetClip(B, EZClip::Stagger, Seen); return; }
		if (St == Zs::CLIMB) { SetClip(B, EZClip::Climb, false); return; }
	}
	if (St == Zs::FALL || St == Zs::GETUP || St == Zs::STAGGER || St == Zs::CLIMB) return;

	// the lunge: once per rising flag, played to the end
	if ((B.Flags & ZombieFlagLunge) && B.Type != Zt::CRAWLER)
	{
		if (!B.Lunging)
		{
			B.Lunging = true;
			SetClip(B, EZClip::Lunge, true);
			Lunges.push_back({B.Id, B.X, B.Y, B.Z});
		}
		return;
	}
	B.Lunging = false;
	const bool Has = B.HasClip;
	const EZClip Cur = B.Clip;
	if (Has && Cur == EZClip::Lunge && B.Frame < Info(Cur).Frames - 1.f) return;

	if (St == Zs::ATTACK && B.Type != Zt::CRAWLER)
	{
		const bool Attacking = Has && (Cur == EZClip::Attack1 || Cur == EZClip::Attack2);
		const bool Done = Attacking && B.Frame >= Info(Cur).Frames - 1.f;
		if (!Attacking || Done)
		{
			++B.Attacks;
			SetClip(B, (((H >> 6) + B.Attacks) & 1) ? EZClip::Attack1 : EZClip::Attack2, true);
		}
		return;
	}
	if (B.Type == Zt::CRAWLER) { SetClip(B, EZClip::Crawl, false); return; }

	const bool WasIdle = Has && (Cur == EZClip::Idle || Cur == EZClip::Idle2);
	if (!(S > (WasIdle ? 0.28f : 0.14f))) { SetClip(B, (H & 32) ? EZClip::Idle : EZClip::Idle2, false); return; }
	if (S > ((Has && Cur == EZClip::Run) ? 4.1f : 4.6f)) { SetClip(B, EZClip::Run, false); return; }
	if (S > ((Has && (Cur == EZClip::Jog || Cur == EZClip::Run)) ? 1.6f : 1.8f)) { SetClip(B, EZClip::Jog, false); return; }
	// slow gaits only at speeds their stride can cover, otherwise the feet skate or flicker
	uint32_t W = (H >> 6) % 3;
	if (W == 2 && S > ((Has && Cur == EZClip::Limp) ? 1.1f : 1.0f)) W = 1;
	if (W == 1 && S > ((Has && Cur == EZClip::Walk2) ? 1.4f : 1.28f)) W = 0;
	SetClip(B, W == 0 ? EZClip::Walk1 : (W == 1 ? EZClip::Walk2 : EZClip::Limp), false);
}

void HordeSim::Advance(Body& B, float Dt) const
{
	if (!B.HasClip) return;
	const ClipInfo& C = Info(B.Clip);
	float Rate = C.Fps;
	if (C.Speed > 0.05f && C.Loop)
	{
		const float Ground = std::max(0.f, B.Speed);
		Rate = std::min(C.Fps * Ground / (C.Speed * B.Scale * Config.VariantScales[B.Variant]), C.Fps * 3.2f);
		if (B.Clip == EZClip::Crawl && Ground < 0.05f) Rate = 0;
	}
	B.Frame += Rate * Dt;
	const int Frames = std::max(1, C.Frames);
	if (C.Loop)
	{
		B.Frame = hordedetail::Wrap(B.Frame, static_cast<float>(Frames));
		const int A = static_cast<int>(B.Frame);
		B.Row0 = static_cast<float>(C.Row + A);
		B.Row1 = static_cast<float>(C.Row + (A + 1) % Frames);
		B.RowT = B.Frame - A;
	}
	else
	{
		const float F = std::min(B.Frame, Frames - 1.f);
		const int A = static_cast<int>(F);
		B.Row0 = static_cast<float>(C.Row + A);
		B.Row1 = static_cast<float>(C.Row + std::min(Frames - 1, A + 1));
		B.RowT = F - A;
	}
	if (B.Blend > 0) B.Blend = std::max(0.f, B.Blend - Dt / 0.22f);
}

HordeInstance HordeSim::ToInstance(const Body& B, float Distance) const
{
	HordeInstance I;
	I.Id = B.Id;
	I.Variant = B.Variant;
	I.X = B.X; I.Y = B.Y; I.Z = B.Z; I.Yaw = B.Yaw;
	I.Scale = B.Scale * Config.VariantScales[B.Variant];
	I.Row0 = B.Row0; I.Row1 = B.Row1; I.RowT = B.RowT;
	I.PrevRow = B.PrevRow; I.PrevWeight = B.Blend; I.Seed = B.Seed;
	I.Clip = B.Clip;
	I.State = B.State;
	I.Type = B.Type;
	I.Flags = B.Flags;
	const ClipInfo& C = Info(B.Clip);
	I.ClipFraction = std::min(1.f, B.Frame / std::max(1.f, C.Frames - 1.f));
	int Lod = 3;
	while (Lod > 0 && Distance * Config.LodScale < Config.LodDistance[Lod]) --Lod;
	I.Lod = Lod;
	I.CastShadow = Distance < Config.ShadowDistance;
	return I;
}

void HordeSim::Step(float Dt, double Now, float CamX, float CamY, float CamZ, std::vector<HordeInstance>& Out)
{
	Out.clear();
	const double T = Now + ClockOffset - Config.Delay;
	auto Distance = [&](const Body& B) { return std::sqrt((B.X - CamX) * (B.X - CamX) + (B.Y + 1.f - CamY) * (B.Y + 1.f - CamY) + (B.Z - CamZ) * (B.Z - CamZ)); };
	std::vector<int32_t> Died;

	for (auto& Pair : Live)
	{
		Body& B = Pair.second;
		const int N = std::min(B.N, Samples);
		int A = -1, Next = -1;
		for (int K = 0; K < N; ++K)
		{
			const int I = (B.N - 1 - K) % Samples;
			if (B.T[I] <= T) { A = I; break; }
			Next = I;
		}
		const float PrevX = B.X, PrevZ = B.Z;
		if (A < 0) A = Next;
		if (A < 0) continue;
		if (Next < 0)
		{
			// past the newest sample: extrapolate at most 0.1 s
			if (N > 1)
			{
				const int Pi = (B.N - 2) % Samples;
				const double E = std::min(0.1, T - B.T[A]);
				const float K = static_cast<float>(E / std::max(0.05, B.T[A] - B.T[Pi]));
				B.X = B.P[A][0] + (B.P[A][0] - B.P[Pi][0]) * K;
				B.Y = B.P[A][1];
				B.Z = B.P[A][2] + (B.P[A][2] - B.P[Pi][2]) * K;
			}
			B.Yaw = hordedetail::LerpAngle(B.Yaw, B.P[A][3], std::min(1.f, Dt * 10.f));
		}
		else
		{
			float K = 0;
			if (A != Next) K = static_cast<float>(std::clamp((T - B.T[A]) / (B.T[Next] - B.T[A]), 0.0, 1.0));
			B.X = B.P[A][0] + (B.P[Next][0] - B.P[A][0]) * K;
			B.Y = B.P[A][1] + (B.P[Next][1] - B.P[A][1]) * K;
			B.Z = B.P[A][2] + (B.P[Next][2] - B.P[A][2]) * K;
			B.Yaw = hordedetail::LerpAngle(B.Yaw, hordedetail::LerpAngle(B.P[A][3], B.P[Next][3], K), std::min(1.f, Dt * 12.f));
		}
		if (B.HasNext && T >= B.NextStateTime - 0.1) B.State = B.NextState;
		if (B.State == Zs::DEAD) { Died.push_back(B.Id); continue; }
		const float V = Dt > 0 ? std::hypot(B.X - PrevX, B.Z - PrevZ) / Dt : 0.f;
		if (B.Speed < 0) B.Speed = B.SnapSpeed;
		else B.Speed += (std::min(V, 9.f) - B.Speed) * std::min(1.f, Dt * 9.f);
		Choose(B);
		Advance(B, Dt);
		const float D = Distance(B);
		if (D <= Config.MaxDistance) Out.push_back(ToInstance(B, D));
	}
	for (const int32_t Id : Died)
	{
		const Body B = Live[Id];
		Kill(Id, B.X, B.Y, B.Z, B.Yaw);
	}

	// oldest corpses go first, but never one close enough to be seen vanishing
	if (static_cast<int>(Corpses.size()) > Config.MaxCorpses)
	{
		for (auto It = CorpseOrder.begin(); It != CorpseOrder.end() && static_cast<int>(Corpses.size()) > Config.MaxCorpses;)
		{
			const auto C = Corpses.find(*It);
			if (C != Corpses.end() && Distance(C->second) <= 40.f) { ++It; continue; }
			if (C != Corpses.end()) Corpses.erase(C);
			It = CorpseOrder.erase(It);
		}
	}
	for (auto& Pair : Corpses)
	{
		Body& B = Pair.second;
		B.DeadFor += Dt;
		if (B.Frame < Info(B.Clip).Frames - 1.f || B.Blend > 0) Advance(B, Dt);
		if (B.HasTarget)
		{
			const float K = std::min(1.f, Dt * 4.f);
			B.X += (B.TargetX - B.X) * K; B.Y += (B.TargetY - B.Y) * K; B.Z += (B.TargetZ - B.Z) * K;
		}
		const float D = Distance(B);
		if (D <= Config.MaxDistance) Out.push_back(ToInstance(B, D));
	}
}

void HordeSim::BuildCrowd(double Now, float CamX, float CamZ, const std::function<float(float, float)>& HeightAt,
	std::vector<HordeInstance>& Out) const
{
	using hordedetail::Mix;
	Out.clear();
	long Total = 0;
	for (const SwarmCell& C : Swarm.Cells) Total += C.Bodies;
	const float Keep = std::min(1.f, Config.CrowdBudget / std::max(1.f, static_cast<float>(Total)));
	const float Age = static_cast<float>(Now - SwarmAt);
	const ClipInfo& Walk = Info(EZClip::Walk1);
	const ClipInfo& Idle = Info(EZClip::Idle);
	const float Size = static_cast<float>(Swarm.CellSize);
	const size_t Variants = Config.VariantScales.size();

	for (const SwarmCell& C : Swarm.Cells)
	{
		const float D = std::hypot(C.X - CamX, C.Z - CamZ);
		if (D > 1400.f) continue;
		// fades in past the radius where zombies arrive one by one
		const int N = static_cast<int>(std::lround(C.Bodies * Keep * std::clamp((D - 255.f) / 25.f, 0.f, 1.f)));
		if (N <= 0) continue;
		const float Flow = std::hypot(C.Vx, C.Vz);
		const bool Moving = Flow > 0.15f;
		const float Yaw = Moving ? std::atan2(C.Vx, C.Vz) : 0.f;
		const ClipInfo& Clip = Moving ? Walk : Idle;
		const float Rate = 30.f * (Moving ? Flow / std::max(0.1f, Walk.Speed) : 1.f);
		for (int K = 0; K < N; ++K)
		{
			const uint32_t H = Mix(Mix(static_cast<uint32_t>(static_cast<int>(C.X)) * 73856093U ^ static_cast<uint32_t>(static_cast<int>(C.Z)) * 19349663U) + static_cast<uint32_t>(K));
			const float Jx = (H & 1023) / 1023.f - 0.5f, Jz = ((H >> 10) & 1023) / 1023.f - 0.5f;
			HordeInstance I;
			I.X = C.X + hordedetail::Wrap(Jx * Size + C.Vx * Age + Size / 2, Size) - Size / 2;
			I.Z = C.Z + hordedetail::Wrap(Jz * Size + C.Vz * Age + Size / 2, Size) - Size / 2;
			I.Y = HeightAt ? HeightAt(I.X, I.Z) : 0.f;
			I.Variant = static_cast<int>((H >> 20) % Variants);
			I.Lod = 3;
			I.Yaw = Yaw + (((H >> 4) & 255) / 255.f - 0.5f) * 0.6f;
			I.Scale = Config.VariantScales[I.Variant] * (0.95f + ((H >> 14) & 63) / 600.f);
			I.Row0 = static_cast<float>(Clip.Row);
			I.Row1 = static_cast<float>(Clip.Frames);
			I.RowT = static_cast<float>(H % 997);
			I.PrevRow = -std::max(Rate, 0.01f);
			I.Seed = ((H >> 8) & 1023) / 1023.f;
			I.Clip = Moving ? EZClip::Walk1 : EZClip::Idle;
			Out.push_back(I);
		}
	}
}

std::vector<LungeEvent> HordeSim::TakeLunges()
{
	std::vector<LungeEvent> Out;
	Out.swap(Lunges);
	return Out;
}

void HordeSim::ListHeard(std::vector<ZombieHeard>& Out) const
{
	Out.clear();
	Out.reserve(Live.size());
	for (const auto& Pair : Live)
	{
		const Body& B = Pair.second;
		Out.push_back({B.Id, B.X, B.Y, B.Z, B.State, B.Type});
	}
}
}
