// How each gun sits in the hands: its recoil shape, how much the sights wander, how heavy it is to bring up, and whether
// it is fed a round at a time. Used only with weighted movement (Unreal); the web client treats them all alike.
// Draw, aim and shell times follow the larger weapon set (shared/weapons.js on claude/z1-arsenal-main); the shell times
// must match SHELLS in server/game/combat.js.
#pragma once
#include <string>

namespace z1::player
{
	struct GunFeel
	{
		double draw = .35;      // seconds from taking it in hand to the first shot
		double raise = .12;     // seconds from a sprint to the first shot
		double aimRate = 12;    // how fast it comes up to the eye
		double heft = 0;        // share of walking speed it costs while aimed
		double kick = 1;        // the camera's jolt, times the item's recoil
		double climb = 0;       // how far each shot moves the aim up, times the recoil
		double recover = 0;     // share of that climb that comes back when you let go
		double side = 0;        // how far each shot moves the aim sideways, times the recoil, along `pattern`
		double sway = 0;        // radians the aimed sights wander
		double start = 0, each = 0; // loading a round at a time: to begin, then for each round. 0 = by the magazine
		double pattern[8] = {};  // -1..1, shot by shot through a burst
	};

	/** the feel of the item with this id; anything that is not a gun gets the plain one */
	const GunFeel& FeelOfGun(const std::string& item);

	/** where the sights have wandered to, radians, at time t: a slow loop that never repeats exactly */
	void SwayAt(double t, double amount, double& yaw, double& pitch);
}
