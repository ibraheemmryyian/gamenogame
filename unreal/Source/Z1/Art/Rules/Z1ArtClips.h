// Which animation a body plays and where in it, as plain C++. Clip names are those Tools/art/build_characters.py
// writes into each character file: A_<slot>_<clip>.
#pragma once
#include "Z1Constants.h"
#include "Zombies/Rules/Z1Horde.h"

#include <cmath>

namespace z1::art
{
struct ZombiePlay
{
	const char* Clip;
	float CycleMetres;  // > 0: a gait, advanced by the ground covered; 0: driven by time or by the server
	bool Timed;         // loops on the clock
};

inline ZombiePlay PlayFor(EZClip Clip)
{
	switch (Clip)
	{
	case EZClip::Walk1:
	case EZClip::Walk2:
	case EZClip::Climb: return {"walk", 1.2f, false};
	case EZClip::Limp: return {"limp", 1.1f, false};
	case EZClip::Jog:
	case EZClip::Run: return {"run", 2.4f, false};
	case EZClip::Crawl: return {"crawl", 0.9f, false};
	case EZClip::Attack1: return {"attack", 0.f, false};
	case EZClip::Attack2: return {"attack2", 0.f, false};
	case EZClip::Lunge: return {"lunge", 0.f, false};
	case EZClip::Stagger: return {"stagger", 0.f, false};
	case EZClip::Fall:
	case EZClip::Die2: return {"die2", 0.f, false};
	case EZClip::GetUp: return {"getup", 0.f, false};
	case EZClip::Die1: return {"die", 0.f, false};
	default: return {"idle", 0.f, true};
	}
}

// Moves a gait on by the ground covered. A body that is stuck still shifts its weight slowly.
inline float AdvanceGait(float Phase, float Metres, float CycleMetres, float Dt)
{
	float Step = Metres / CycleMetres;
	if (Step > 0.5f) Step = 0.f;  // a jump in position is not a stride
	const float Least = Dt * 0.12f;
	Phase += Step > Least ? Step : Least;
	return Phase - std::floor(Phase);
}

// The clip of another player or NPC: z1::Anim and Af flags from the server, and the speed seen on screen.
inline const char* SurvivorClip(uint8_t Anim, uint8_t Flags, float Speed)
{
	if (Anim == z1::Anim::DEAD) return "dead";
	if (Anim == z1::Anim::DOWN) return "crouch";
	if (Anim == z1::Anim::SIT) return "sit";
	if (Speed > 3.8f) return "run";
	if (Speed > 0.4f) return "walk";
	if (Anim == z1::Anim::MELEE) return "melee";
	if (Anim == z1::Anim::WORK || Anim == z1::Anim::USE) return "work";
	if ((Flags & z1::Af::CROUCH) || Anim == z1::Anim::SNEAK) return "crouch";
	if (Anim == z1::Anim::AIM || Anim == z1::Anim::FIRE || Anim == z1::Anim::RELOAD || (Flags & z1::Af::AIMING)) return "aim";
	return "idle";
}
}
