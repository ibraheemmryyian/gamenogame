// Animation choice for imported characters (Source/Z1/Art/Rules).
#include "Z1ArtClips.h"
#include "Z1ItemModels.h"
#include "Z1PlayerItems.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>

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
	// every item model names a real item and has its files in the repository
	const std::string Here = __FILE__;
	const std::string Items = Here.substr(0, Here.find_last_of("/\\")) + "/../ArtSource/Items/SM_";
	for (const art::ItemModel& M : art::ItemModels)
	{
		assert(player::FindItem(M.item) != nullptr);
		assert(std::ifstream(Items + M.model + ".glb").good());
		assert(std::ifstream(Items + M.model + ".json").good());
	}
	assert(art::ModelFor("bat_nailed") && !art::ModelFor("herbs"));
	std::puts("art ok");
	return 0;
}
