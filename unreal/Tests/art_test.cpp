// Animation choice for imported characters (Source/Z1/Art/Rules).
#include "Z1ArtClips.h"

#include <cassert>
#include <cstdio>
#include <cstring>

int main()
{
	using namespace z1;
	assert(!std::strcmp(art::PlayFor(EZClip::Die1).Clip, "die"));
	assert(!std::strcmp(art::PlayFor(EZClip::Idle2).Clip, "idle") && art::PlayFor(EZClip::Idle2).Timed);
	assert(art::PlayFor(EZClip::Run).CycleMetres > art::PlayFor(EZClip::Walk1).CycleMetres);
	for (int I = 0; I < static_cast<int>(EZClip::Count); ++I)
		assert(art::PlayFor(static_cast<EZClip>(I)).Clip != nullptr);

	// a stride's worth of ground is one cycle; a teleport moves nothing; standing still creeps
	assert(std::fabs(art::AdvanceGait(0.f, 0.3f, 1.2f, 0.016f) - 0.25f) < 1e-4f);
	assert(art::AdvanceGait(0.f, 50.f, 1.2f, 0.016f) < 0.01f);
	assert(art::AdvanceGait(0.5f, 0.f, 1.2f, 0.1f) > 0.5f);

	assert(!std::strcmp(art::SurvivorClip(Anim::IDLE, 0, 0.f), "idle"));
	assert(!std::strcmp(art::SurvivorClip(Anim::MOVE, 0, 2.f), "walk"));
	assert(!std::strcmp(art::SurvivorClip(Anim::MOVE, 0, 5.f), "run"));
	assert(!std::strcmp(art::SurvivorClip(Anim::IDLE, Af::AIMING, 0.f), "aim"));
	assert(!std::strcmp(art::SurvivorClip(Anim::DEAD, 0, 5.f), "dead"));
	std::puts("art ok");
	return 0;
}
