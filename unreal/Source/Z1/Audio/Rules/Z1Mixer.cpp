#include "Z1Mixer.h"

#include <algorithm>
#include <cmath>

namespace z1::audio
{
namespace detail
{
	constexpr float SpeedOfSound = 343.f;
	constexpr float Tau = 6.28318530718f;
	constexpr int Alert = 2, Chase = 3, Attack = 4, DeadState = 9, Runner = 1, Crawler = 2;

	float Dist(const Vec3& A, const Vec3& B) { return std::sqrt((A.X - B.X) * (A.X - B.X) + (A.Y - B.Y) * (A.Y - B.Y) + (A.Z - B.Z) * (A.Z - B.Z)); }
	float Flat(const Vec3& A, const Vec3& B) { return std::hypot(A.X - B.X, A.Z - B.Z); }
	float Sat(float V, float K) { return 1.f - std::exp(-V / K); }
	bool In(const std::string& K, std::initializer_list<const char*> List)
	{
		for (const char* S : List) if (K == S) return true;
		return false;
	}
	bool IsGun(const std::string& K) { return In(K, {"pistol", "rifle", "shotgun", "pistol_suppressed", "rifle_suppressed", "bow"}); }
	// sounds the player hears at once from prediction; the server's echo of these is ignored
	bool IsPredicted(const std::string& K) { return IsGun(K) || In(K, {"sneak", "walk", "wade", "run", "land", "melee"}); }

	float ServerLevel(const std::string& K)
	{
		static const std::map<std::string, float> L = {{"glass", .8f}, {"door", .4f}, {"door_bash", .8f}, {"chop", .75f}, {"tree_fall", 1.f},
			{"hammer", .7f}, {"loot", .35f}, {"place", .5f}, {"tin_alarm", .7f}, {"body_fall", .55f}, {"melee", .35f}, {"moan", .75f}, {"scream", 1.f}, {"land", .5f}};
		const auto F = L.find(K);
		return F == L.end() ? .6f : F->second;
	}
}

namespace detail
{
	// the noise a sound recipe stands for, so that it gets that noise's mix of low and high
	std::string NoiseOf(const std::string& Name)
	{
		if (Name == "z_scream") return "scream";
		if (Name.rfind("z_", 0) == 0) return "moan";
		if (Name == "loop:heli") return "helicopter";
		if (Name.rfind("loop:", 0) == 0) return Name.substr(5);
		return Name;
	}
}

float TierLowPassHz(ETier Tier)
{
	switch (Tier)
	{
	case ETier::Far: return 6500;
	case ETier::Distant: return 2600;
	case ETier::Muffled: return 1500;
	case ETier::Blocked: return 750;
	default: return 0;
	}
}

HordeSummary SummarizeHorde(const std::vector<Zombie>& Zombies, const Vec3& Ears, const std::vector<FarCell>& Far)
{
	HordeSummary H;
	Vec3 Acc;
	for (const Zombie& Z : Zombies)
	{
		if (Z.State < detail::Alert || Z.State == detail::DeadState) continue;
		const Vec3 P{Z.X, Z.Y, Z.Z};
		const float D = detail::Dist(P, Ears);
		++H.Awake;
		if (D < 60) ++H.AwakeNear;
		H.Nearest = std::min(H.Nearest, D);
		H.Near += std::clamp(1 - D / 26, 0.f, 1.f);
		H.Mid += std::clamp(1 - D / 80, 0.f, 1.f);
		H.Far += std::clamp(1 - D / 240, 0.f, 1.f);
		const float W = 1.f / (4.f + D);
		Acc.X += P.X * W; Acc.Y += P.Y * W; Acc.Z += P.Z * W;
		H.Weight += W;
	}
	// cells beyond that only swell the distant bed: a migrating horde is heard long before it is seen
	for (const FarCell& C : Far)
	{
		const float D = std::hypot(C.X - Ears.X, C.Z - Ears.Z), K = std::clamp(1 - D / 900, 0.f, 1.f) * 0.35f;
		if (K <= 0) continue;
		H.Far += C.Awake * K;
		const float W = C.Awake * 0.25f / (4.f + D);
		Acc.X += C.X * W; Acc.Y += Ears.Y * W; Acc.Z += C.Z * W;
		H.Weight += W;
	}
	if (H.Weight > 0) H.At = {Acc.X / H.Weight, Acc.Y / H.Weight, Acc.Z / H.Weight};
	return H;
}

int VoiceToSteal(const std::vector<float>& Weights, float NewWeight)
{
	if (Weights.empty()) return -1;
	const auto Low = std::min_element(Weights.begin(), Weights.end());
	return *Low >= NewWeight ? -1 : static_cast<int>(Low - Weights.begin());
}

float Mixer::Rand()
{
	Random ^= Random << 13; Random ^= Random >> 17; Random ^= Random << 5;
	return (Random >> 8) / 16777216.f;
}

void Mixer::Listener(const Vec3& Pos, const std::string& InRoom)
{
	Ears = Pos;
	Indoor = !InRoom.empty();
}

// rain and wind cover far sounds. The same share as the dead lose (Z1Acoustics.h Cover), kept here so that the mixer
// needs no world to run. A noise the server has already cut (Carried) is not cut twice
float Mixer::HearingReach(float Radius) const
{
	float Share = 1.f - 0.38f * Rain - 0.12f * std::max(0.f, Wind - 0.4f);
	if (Indoor) Share = (1.f + Share) / 2.f;
	return (Radius * 1.35f + 6) * (Carried ? 1.f : Share);
}

Path Mixer::PathTo(const Vec3& Pos, float Radius, const std::string& Name) const
{
	Path P;
	P.Distance = detail::Dist(Pos, Ears);
	P.From = Pos;
	const float Reach = HearingReach(Radius);
	const Travelled Way = Route && P.Distance > 1.2f && P.Distance < Reach ? Route(Pos, Ears, Radius, Reach, detail::NoiseOf(Name)) : Travelled();
	if (Way.Shaped)
	{
		if (!Way.Reached) return P;            // Gain 0: the walls and floors swallowed it
		P.Distance = Way.Length;               // round the corner and up the stairs, not as the crow flies
		P.From = Way.From;
	}
	P.Gain = std::pow(std::clamp(1.f - P.Distance / Reach, 0.f, 1.f), 1.6f) * std::pow(1.f / (1.f + P.Distance / 60.f), 0.35f);
	P.Tier = P.Distance < 60 ? ETier::Near : (P.Distance < 180 ? ETier::Far : ETier::Distant);
	// the air itself takes the high notes over a long way
	if (P.Distance > 40) P.LowPass = std::max(500.f, 16000.f * std::exp(-P.Distance / 140.f));
	if (Way.Shaped)
	{
		if (Way.Clear < 0.98f && (P.LowPass == 0 || P.LowPass > 500.f + 15000.f * Way.Clear * Way.Clear)) P.LowPass = 500.f + 15000.f * Way.Clear * Way.Clear;   // the high notes did not make it
		P.Gain *= std::pow(Way.Through, 1.5f);
		P.Blocked = Way.Through < 0.9f;
		if (Way.Through < 0.45f) P.Tier = ETier::Blocked;
		else if (Way.Through < 0.75f) P.Tier = ETier::Muffled;
		return P;
	}
	if (P.Distance > 1.2f && P.Gain > 0.002f)
	{
		P.Blocked = RayTo({Pos.X, Pos.Y + 0.3f, Pos.Z}) < 0.985f;
		if (P.Blocked)
		{
			const bool There = !Room(Pos).empty();
			const bool Across = Indoor != There;
			P.Gain *= Across ? 0.5f : 0.68f;
			P.Tier = Across ? ETier::Blocked : ETier::Muffled;
		}
	}
	return P;
}

void Mixer::Play(const std::string& Name, const Vec3& At, float Radius, float Gain, EBus Bus, float Priority, float Delay, bool Travel, float Rate)
{
	if (HasSound && !HasSound(Name)) return;
	const Path P = PathTo(At, Radius, Name);
	const float G = P.Gain * Gain;
	if (G < 0.004f) return;
	Cue C;
	C.Name = Name; C.Positional = true; C.At = P.From; C.Gain = G;
	C.Rate = Rate * Rand(0.95f, 1.05f);
	C.Delay = Delay + (Travel && P.Distance > 12 ? P.Distance / detail::SpeedOfSound : 0.f);
	C.Bus = Bus; C.Tier = P.Tier; C.Weight = G + Priority; C.LowPass = P.LowPass;
	Cues.push_back(C);
	if (!P.Blocked && P.Distance < 25) Reverberate(C);
}

void Mixer::Own(const std::string& Name, float Gain, EBus Bus, float Delay, float Pan, float Rate)
{
	if (HasSound && !HasSound(Name)) return;
	Cue C;
	C.Name = Name; C.Gain = Gain; C.Delay = Delay; C.Pan = Pan; C.Bus = Bus;
	C.Rate = Rate * Rand(0.96f, 1.04f);
	C.Weight = 4;   // your own body and interface are never the voice to drop
	Cues.push_back(C);
	Reverberate(C);
}

// indoors a sharp sound comes back off the walls: a few copies, each later, quieter and duller, gone when the room's
// reverberation time is up (60 dB down)
void Mixer::Reverberate(const Cue& Dry)
{
	if (!Walls.Indoors || Walls.Rt60 < 0.15f || Dry.Gain < 0.08f || Now - Rang < 0.07) return;
	const std::string& K = Dry.Name;
	const bool Sharp = detail::IsGun(K) || detail::In(K, {"explosion", "glass", "door", "door_bash", "chop", "hammer", "tree_fall", "tin_alarm", "body_fall", "crate_pry", "place", "ricochet", "z_scream"})
		|| K.rfind("step_", 0) == 0 || K.rfind("impact_", 0) == 0;
	if (!Sharp) return;
	Rang = Now;
	const float First = std::clamp(Walls.Delay * 1.5f, 0.03f, 0.12f);
	for (const float Late : {First, First * 2.3f, First * 3.9f, std::max(First * 6.f, Walls.Rt60 * 0.3f)})
	{
		const float G = Dry.Gain * 0.45f * std::pow(10.f, -3.f * Late / Walls.Rt60);
		if (G < 0.012f) continue;
		Cue C = Dry;
		C.Gain = G; C.Delay = Dry.Delay + Late; C.Rate = Dry.Rate * Rand(0.985f, 1.015f); C.Pan = Rand(-0.6f, 0.6f);
		C.LowPass = Dry.LowPass > 0 ? std::min(Dry.LowPass, Walls.Damp) : Walls.Damp;
		C.Weight = G * 0.5f;   // the first to go when every voice is busy
		Cues.push_back(C);
	}
}

void Mixer::DuckTo(float Depth, float Release) { Duck = Depth; DuckRelease = Release; DuckHold = Now + 0.12; }

// the same crack again off the fronts around you: later, quieter, duller, from the wall that threw it back
void Mixer::Reflect(const std::string& Name, const Vec3& From, float Gain, float Delay)
{
	if (!Echo || (HasSound && !HasSound(Name))) return;
	for (const EchoAt& E : Echo(From, Ears))
	{
		const float G = Gain * 0.4f / (1.f + E.Length / 50.f);
		if (G < 0.004f) continue;
		Cue C;
		C.Name = Name; C.Positional = true; C.At = E.At; C.Gain = G; C.Rate = Rand(0.95f, 1.05f);
		C.Delay = Delay + E.Length / detail::SpeedOfSound;
		C.Bus = EBus::Sfx; C.Tier = ETier::Far; C.LowPass = 2500; C.Weight = G;
		Cues.push_back(C);
	}
}

// far off, a shot or a blast is not a crack: it arrives late, dull and then rolls on for a second off the land and the city
void Mixer::Roll(const Vec3& From, float Radius, float Gain)
{
	const Path P = PathTo(From, Radius, "explosion");
	const float D = detail::Dist(From, Ears);
	if (D < 90 || (HasSound && !HasSound("tail_big"))) return;
	const float Far = std::clamp((D - 90.f) / 160.f, 0.f, 1.f), G = P.Gain * Gain;
	if (G < 0.008f) return;
	const float Lag[2] = {0.3f, 0.8f}, Level[2] = {0.6f, 0.35f}, Cut[2] = {1100.f, 600.f};
	for (int I = 0; I < 2; ++I)
	{
		Cue C;
		C.Name = "tail_big"; C.Positional = true; C.At = P.From; C.Gain = G * Level[I] * (0.4f + 0.6f * Far);
		C.Rate = Rand(0.72f, 0.84f) - 0.06f * I; C.Delay = P.Distance / detail::SpeedOfSound + Lag[I] * (0.6f + Far);
		C.Bus = EBus::Sfx; C.Tier = ETier::Distant; C.LowPass = P.LowPass > 0 ? std::min(P.LowPass, Cut[I]) : Cut[I]; C.Weight = C.Gain;
		Cues.push_back(C);
	}
}

void Mixer::Shot(const std::string& Noise)
{
	const bool Quiet = Noise.find("suppressed") != std::string::npos || Noise == "bow";
	const bool Big = Noise != "pistol" && !Quiet;
	Own(Noise, Quiet ? 0.5f : (Big ? 1.15f : 1.f));
	if (!Quiet) Reflect(Noise, Ears, Big ? 1.15f : 1.f, 0);
	if (Quiet) { DuckTo(0.75f, 0.2f); return; }
	const float Pan = Rand(-0.4f, 0.4f);
	Own(Big ? "tail_big" : "tail_small", Indoor ? 0.22f : (Big ? 0.62f : 0.45f), EBus::Sfx, 0.05f, Pan);
	DuckTo(Big ? 0.22f : 0.35f, Big ? 0.9f : 0.5f);
}

void Mixer::Ring(float Amount)
{
	Ringing = 0.05f * Amount;
	Deaf = 20000.f - 18900.f * Amount;
	Recovering = true;
}

void Mixer::StartLoop(const std::string& Key, const std::string& Name, const Vec3& At, float Radius, float Ttl, float Gain)
{
	auto Found = LoopMap.find(Key);
	if (Found != LoopMap.end())
	{
		Found->second.Until = Now + Ttl; Found->second.At = At; Found->second.Radius = Radius;
		return;
	}
	Loop L;
	L.Name = Name; L.At = At; L.Radius = Radius; L.Gain = Gain; L.Until = Now + Ttl;
	LoopMap.emplace(Key, L);
}

void Mixer::Sound(const ServerSound& M)
{
	const std::string& K = M.Kind;
	if (M.Mine && detail::IsPredicted(K)) return;
	// the server's radius comes already cut by rain and wind (server/game/sim.js noise), except for the calls of the dead
	struct Guard { bool& Flag; ~Guard() { Flag = false; } } const Restore{Carried};
	Carried = K != "moan" && K != "scream";
	if (detail::In(K, {"sneak", "walk", "wade", "run"})) return;
	const float R = M.Radius;
	const std::string Spot = K + ":" + std::to_string(std::lround(M.At.X)) + ":" + std::to_string(std::lround(M.At.Z));
	// server loop sounds: seconds it lasts after the last message, level
	if (K == "car_alarm") { StartLoop(Spot, "loop:car_alarm", M.At, R, 2.7f, 0.5f); return; }
	if (K == "generator") { StartLoop(Spot, "loop:generator", M.At, R, 4.6f, 0.55f); return; }
	if (K == "sawmill") { StartLoop(Spot, "loop:sawmill", M.At, R, 4.6f, 0.5f); return; }
	if (K == "radio") { StartLoop(Spot, "loop:radio", M.At, R, 9.0f, 0.35f); return; }
	if (K == "noisemaker") { StartLoop(Spot, "loop:noisemaker", M.At, R, 2.6f, 0.5f); return; }
	if (K == "flare") { StartLoop(Spot, "loop:flare", M.At, R, 4.8f, 0.5f); return; }
	if (K == "siren") { StartLoop(Spot, "loop:car_alarm", M.At, R, 2.6f, 0.6f); return; }
	// one helicopter, one loop, wherever it has got to (only the client says this one; see Z1AudioModule)
	if (K == "helicopter") { StartLoop("heli", "loop:heli", M.At, R, 0.95f, 0.5f); return; }
	const float D = detail::Flat(M.At, Ears);
	if (detail::IsGun(K))
	{
		const float Near = std::clamp(1.f - D / 220.f, 0.12f, 1.f);
		Play(K, M.At, R, 1.2f * Near, EBus::Sfx, 1);
		if (K.find("suppressed") == std::string::npos && K != "bow")
		{
			Reflect(K, M.At, Near, 0);
			Roll(M.At, R, 0.85f);
			Play(K == "pistol" ? "tail_small" : "tail_big", M.At, R * 1.3f, 0.55f + 0.5f * std::clamp(D / 150.f, 0.f, 1.f), EBus::Sfx, 1, 0.04f);
			if (D < 60) DuckTo(0.55f, 0.4f);
		}
		return;
	}
	if (K == "explosion")
	{
		Play("explosion", M.At, R, 1.5f, EBus::Sfx, 2);
		Reflect("explosion", M.At, std::clamp(1.f - D / 420.f, 0.2f, 1.f), 0);
		Roll(M.At, R, 1.f);
		if (D < 90) DuckTo(0.15f, 1.6f);
		if (D < 14) Ring(1.f - D / 14.f);
		return;
	}
	const std::string Name = K == "moan" ? "z_idle" : (K == "scream" ? "z_scream" : K);
	Play(Name, M.At, std::max(R, 14.f), detail::ServerLevel(K) * (R <= 0 ? 0.4f : 1.f), EBus::Sfx, (K == "scream" || K == "glass") ? 0.5f : 0.f);   // R 0: a door eased from a crouch
}

void Mixer::Step(int Move, const std::string& InSurface)
{
	static const float Gains[] = {0.f, 0.09f, 0.26f, 0.5f};
	const float G = Move >= 0 && Move < 4 ? Gains[Move] : 0.2f;
	Foot = -Foot;
	const float Level = G * Rand(0.9f, 1.1f);
	const float Rate = (Move == 3 ? 1.04f : 0.96f) * Rand(0.97f, 1.03f);
	Own("step_" + Surface(InSurface), Level, EBus::Sfx, 0, Foot, Rate);
	if (Move == 3 && ++Gear % 2 == 0) Own("gear", 0.14f, EBus::Sfx, 0.03f, Foot * 0.5f);
}

void Mixer::StepAt(float Speed, const Vec3& At, const std::string& InSurface)
{
	const bool Run = Speed > 4;
	Play("step_" + Surface(InSurface), At, Run ? 16 * 1.6f : (Speed > 2 ? 7 * 1.7f : 4.f), Run ? 0.7f : 0.45f, EBus::Sfx, 0, 0, false);
}

void Mixer::Impact(const Vec3& At, const std::string& Kind)
{
	const std::string K = Kind.empty() ? "dirt" : Kind;
	Play(K == "water" ? "step_water" : "impact_" + K, At, 34, K == "metal" ? 0.6f : 0.75f, EBus::Sfx, 0.3f);
	if ((K == "hard" || K == "metal") && Rand() < 0.22f) Play("ricochet", At, 60, 0.45f, EBus::Sfx, 0, 0.02f);
}

void Mixer::Whizz(const Vec3& At) { Play("whizz", At, 12, 1.1f, EBus::Sfx, 1, 0, false); }

void Mixer::Fire(const Vec3& At, float Seconds)
{
	StartLoop("fire:" + std::to_string(std::lround(At.X)) + ":" + std::to_string(std::lround(At.Z)), "loop:fire", At, 40, Seconds, 0.7f);
}

void Mixer::Shell(const std::string& Item, const Vec3& At, const std::string& InSurface)
{
	if (Item.empty() || Item == "bow") return;
	const std::string S = Surface(InSurface);
	const bool Soft = detail::In(S, {"grass", "dirt", "water"}), Shotgun = Item == "shotgun";
	const float Delay = Shotgun ? 0.5f : 0.32f + Rand() * 0.12f;
	Play(Shotgun ? "shell_case" : "brass", {At.X + 0.4f, At.Y + 0.05f, At.Z}, 9, Soft ? 0.12f : 0.38f, EBus::Sfx, 0, Delay, false);
}

void Mixer::Swing(float Rate, float Damage, float Reach, bool HasDamage)
{
	const bool Heavy = Rate >= 0.9f || Damage >= 55;
	const bool Light = !HasDamage || Reach < 1.8f;
	Own(Heavy ? "swing_heavy" : (Light ? "swing_light" : "swing_mid"), Heavy ? 0.5f : (Light ? 0.32f : 0.42f), EBus::Sfx, 0, 0, Rand(0.94f, 1.06f));
}

void Mixer::Use(const std::string& ItemKind) { Own(ItemKind == "drink" ? "drink" : (ItemKind == "food" ? "eat" : "bandage"), 0.5f); }

void Mixer::HitConfirm(bool Kill) { Own(Kill ? "hit_kill" : "hit_tick", 0.5f, EBus::Ui); }

void Mixer::Update(double Dt, const Environment& Env)
{
	Now += Dt;
	const float D = static_cast<float>(Dt);
	Rain = std::clamp(Env.Rain, 0.f, 1.f);
	Wind = std::clamp(Env.Wind, 0.f, 1.f);
	for (auto It = LoopMap.begin(); It != LoopMap.end();)
	{
		Loop& L = It->second;
		if (Now > L.Until)
		{
			L.Target = 0;
			if (Now > L.Until + 1) { It = LoopMap.erase(It); continue; }
		}
		else if (Now > L.Next)
		{
			L.Next = Now + 0.25;
			const Path P = PathTo(L.At, L.Radius, L.Name);
			L.Target = P.Gain * L.Gain;
			L.Tier = P.Tier == ETier::Near ? ETier::Far : P.Tier;
			L.LowPass = P.LowPass;
		}
		L.Level += (L.Target - L.Level) * (1.f - std::exp(-D / 0.12f));
		++It;
	}
	for (auto& Pair : BedMap) Pair.second.Level += (Pair.second.Target - Pair.second.Level) * (1.f - std::exp(-D / std::max(0.01f, Pair.second.Tau)));

	if (DuckHold >= 0 && Now > DuckHold)
	{
		Duck += (1.f - Duck) * (1.f - std::exp(-D / std::max(0.01f, DuckRelease)));
		if (Duck > 0.995f) { Duck = 1; DuckHold = -1; }
	}

	if (Now >= Timers["beds"]) { Timers["beds"] = Now + 0.2; UpdateBeds(Env, SummarizeHorde(Env.Zombies, Ears, Env.Far)); }
	if (Now >= Timers["voices"]) { Timers["voices"] = Now + 0.12; VoiceZombies(Env.Zombies); }

	const float St = Env.Stamina, Hp = Env.Hp;
	if ((St < 32 || Env.Panting) && !Env.Dead && Now >= Timers["breath"])
	{
		Timers["breath"] = Now + 1.25 + St * 0.012;
		const float G = 0.16f + 0.2f * std::clamp(1 - St / 32, 0.f, 1.f);
		Own("breath_in", G); Own("breath_out", G, EBus::Sfx, 0.58f);
	}
	if ((Hp < 30 || Env.Tension > 0.85f) && !Env.Dead && Now >= Timers["heart"])
	{
		Timers["heart"] = Now + (Hp < 30 ? 0.75 + Hp * 0.008 : 0.7);
		Own("heart", Hp < 30 ? 0.75f : 0.4f);
	}

	// death closes the world down to a low murmur; ringing ears clear more slowly than that
	const float Want = Env.Dead ? 380.f : 20000.f;
	const float Time = Env.Dead ? 0.8f : (Recovering ? 1.6f : 0.3f);
	if (std::fabs(Deaf - Want) > 1) Deaf = std::exp(std::log(Deaf) + (std::log(Want) - std::log(Deaf)) * (1.f - std::exp(-D / Time)));
	else Recovering = false;
	Ringing *= std::exp(-D / 1.2f);
}

void Mixer::SetBed(const std::string& Name, float Target, EBus Bus, float InTau, const Vec3* At, bool Muffled)
{
	auto Found = BedMap.find(Name);
	if (Found == BedMap.end())
	{
		if (Target < 0.003f || (HasSound && !HasSound(Name))) return;
		Found = BedMap.emplace(Name, Bed()).first;
	}
	Bed& B = Found->second;
	B.Target = Target; B.Tau = InTau; B.Bus = Bus;
	if (At)
	{
		B.Positional = true; B.Muffled = Muffled;
		if (B.Level > 0.01f) B.At = {(B.At.X + At->X) / 2, (B.At.Y + At->Y) / 2, (B.At.Z + At->Z) / 2};
		else B.At = *At;
	}
}

void Mixer::UpdateBeds(const Environment& Env, const HordeSummary& H)
{
	using detail::Sat;
	const Vec3 At = H.Weight > 0 ? Vec3{H.At.X, H.At.Y + 1.4f, H.At.Z} : Vec3{Ears.X, Ears.Y, Ears.Z + 1};
	const bool Muffled = H.Weight > 0 && RayTo(At) < 0.97f;
	SetBed("loop:horde_near", 0.95f * Sat(H.Near, 5), EBus::Horde, 0.35f, &At, Muffled);
	SetBed("loop:horde_mid", 0.8f * Sat(H.Mid, 14), EBus::Horde, 0.6f, &At, Muffled);
	SetBed("loop:horde_far", 0.7f * Sat(H.Far, 40), EBus::Horde, 1.2f, &At, Muffled);
	SetBed("loop:trample", 0.6f * Sat(H.Near + H.Mid * 0.3f, 14), EBus::Horde, 0.4f, &At, Muffled);
	SetBed("loop:rumble", std::clamp(Env.Agitation * 0.95f + 0.35f * Sat(H.Mid, 30), 0.f, 1.1f), EBus::Horde, 0.5f);

	const float City = std::clamp(Env.City, 0.f, 1.f), Storm = std::clamp(Env.Rain, 0.f, 1.f), Alt = std::clamp(Ears.Y / 60.f, 0.f, 1.f);
	SetBed("loop:wind", (0.12f + 0.16f * Alt + 0.2f * Storm) * (Indoor ? 0.3f : 1.f), EBus::Ambience, 1.5f);
	SetBed("loop:rain", Storm * (Indoor ? 0.16f : 0.42f), EBus::Ambience, 0.8f);
	SetBed("loop:city", City * (Indoor ? 0.16f : 0.3f), EBus::Ambience, 2.f);
	SetBed("loop:forest", (1 - City) * (Indoor ? 0.03f : 0.16f), EBus::Ambience, 2.f);

	// birds go quiet first: that silence is the warning
	const float Ten = Env.Tension;
	CalmLevel += ((Ten > 0.12f || Env.Agitation > 0.15f ? 0.f : 1.f) - CalmLevel) * (Ten > 0.12f ? 0.3f : 0.006f);
	const bool Day = Env.Hour > 5.5f && Env.Hour < 20;
	if (!Indoor && Now >= Timers["bird"])
	{
		Timers["bird"] = Now + 1.2 + Rand() * (City > 0.5f ? 14.f : 5.f);
		if (Day && Storm < 0.4f && CalmLevel > 0.6f)
		{
			const float A = Rand() * detail::Tau, Far = 14 + Rand() * 30;
			const std::string Bird = Rand() < 0.12f ? "crow" : "chirp";
			Play(Bird, {Ears.X + std::sin(A) * Far, Ears.Y + 7, Ears.Z + std::cos(A) * Far}, 80, 0.22f, EBus::Ambience);
		}
	}
	Tension += (Ten - Tension) * (Ten > Tension ? 0.05f : 0.012f);
	const float T = Tension;
	auto Band = [T](float A, float B, float C) { return std::clamp((T - A) / (B - A), 0.f, 1.f) * (C >= 0 ? 1.f - std::clamp((T - C) / 0.2f, 0.f, 1.f) : 1.f); };
	SetBed("loop:dread0", 0.3f * Band(0.1f, 0.3f, 0.75f), EBus::Music, 3);
	SetBed("loop:dread1", 0.5f * Band(0.38f, 0.6f, 1.2f), EBus::Music, 2);
	SetBed("loop:dread2", 0.62f * Band(0.7f, 0.92f, -1), EBus::Music, 1.2f);
	if (Timers.find("toll") == Timers.end()) Timers["toll"] = 20;
	if (Now >= Timers["toll"])
	{
		Timers["toll"] = Now + 24 + Rand() * 50;
		const bool Night = Env.Hour < 5 || Env.Hour > 21;
		if ((T > 0.15f && T < 0.8f) || Night) Own("toll", 0.3f, EBus::Music, 0, Rand() - 0.5f);
	}
}

void Mixer::VoiceZombies(const std::vector<Zombie>& Zombies)
{
	int Budget = 3;
	std::vector<std::pair<float, const Zombie*>> Near;
	for (const Zombie& Z : Zombies)
	{
		const float D = std::hypot(Z.X - Ears.X, Z.Z - Ears.Z);
		if (D < 75) Near.emplace_back(D, &Z);
	}
	const size_t Keep = std::min<size_t>(60, Near.size());
	std::partial_sort(Near.begin(), Near.begin() + Keep, Near.end(), [](const auto& A, const auto& B) { return A.first < B.first; });

	for (size_t I = 0; I < Keep && Budget > 0; ++I)
	{
		const float D = Near[I].first;
		const Zombie& Z = *Near[I].second;
		const auto Was = LastState.find(Z.Id);
		const bool Seen = Was != LastState.end();
		const int Before = Seen ? Was->second : 0;
		LastState[Z.Id] = Z.State;
		if (!NextVoice.count(Z.Id)) NextVoice[Z.Id] = Now + Rand() * 6;
		auto Say = [&](const char* Name, float Gain, float Radius, double Next)
		{
			const size_t Count = Cues.size();
			Play(Name, {Z.X, Z.Y + (Z.Type == detail::Crawler ? 0.3f : 1.6f), Z.Z}, Radius, Gain, EBus::Horde, Gain * 0.2f, 0, true,
				0.88f + (static_cast<uint32_t>(Z.Id) * 2654435761U % 23) / 90.f);
			if (Cues.size() > Count) --Budget;
			NextVoice[Z.Id] = Now + Next;
		};
		const bool IsRunner = Z.Type == detail::Runner;
		if (Seen && Before < detail::Alert && (Z.State == detail::Alert || Z.State == detail::Chase))
		{
			Say(IsRunner ? "z_scream" : "z_alert", 0.95f, IsRunner ? 95.f : 50.f, 2.5);
			continue;
		}
		if (Seen && Before != detail::DeadState && Z.State == detail::DeadState) { Say("z_die", 0.55f, 26, 999); continue; }
		if (Now < NextVoice[Z.Id] || Z.State == detail::DeadState) continue;
		if (Z.State == detail::Attack) Say("z_attack", 0.95f, 34, 0.7 + Rand() * 0.8);
		else if (Z.State == detail::Chase)
		{
			const char* Name = IsRunner && Rand() < 0.5f ? "z_scream" : (Rand() < 0.5f ? "z_alert" : "z_attack");
			Say(Name, 0.85f, IsRunner ? 80.f : 45.f, 1.6 + Rand() * 3.5);
		}
		else if (Z.State == detail::Alert) Say("z_alert", 0.5f, 34, 3 + Rand() * 5);
		else if (D < 32) Say("z_idle", 0.5f, 17 * 1.6f, 5 + Rand() * 13);
		else NextVoice[Z.Id] = Now + 3;
	}
	// ids are reused by the server: forget the ones that are gone
	if (LastState.size() > 4000) { LastState.clear(); NextVoice.clear(); }
}

void Mixer::Silence()
{
	LoopMap.clear(); BedMap.clear(); Cues.clear(); LastState.clear(); NextVoice.clear();
	Duck = 1; DuckHold = -1; Deaf = 20000; Ringing = 0;
}

std::vector<Cue> Mixer::TakeCues()
{
	std::vector<Cue> Out;
	Out.swap(Cues);
	return Out;
}
}
