#include "Z1Handling.h"
#include <cmath>

namespace z1::player
{
	namespace
	{
		struct NamedGun { const char* id; GunFeel feel; };

		GunFeel MakeGun(double draw, double raise, double aimRate, double heft, double kick, double climb, double recover,
			double side, double sway, double start, double each, const double (&pattern)[8])
		{
			GunFeel f;
			f.draw = draw; f.raise = raise; f.aimRate = aimRate; f.heft = heft; f.kick = kick; f.climb = climb; f.recover = recover;
			f.side = side; f.sway = sway; f.start = start; f.each = each;
			for (int i = 0; i < 8; i++) f.pattern[i] = pattern[i];
			return f;
		}
	}

	const GunFeel& FeelOfGun(const std::string& item)
	{
		static const NamedGun guns[] = {
			// light and quick: snaps up, hops, settles back
			{ "pistol", MakeGun(.35, .1, 16, 0, 1.15, .28, .8, .16, .0016, 0, 0, { .3, -.6, .5, -.2, .7, -.5, .2, -.4 }) },
			// heavy and slow: one great shove, and it takes a while to hold still
			{ "rifle", MakeGun(.7, .24, 7, .18, 1.25, .35, .55, .1, .0042, .55, .53, { .5, -.5, .4, -.4, .5, -.5, .4, -.4 }) },
			// climbs as it runs and drifts right, then left
			{ "carbine", MakeGun(.55, .16, 10, .08, .9, .55, .5, .45, .0024, 0, 0, { .1, .4, .7, .8, .3, -.4, -.8, -.5 }) },
			// a long push, loaded shell by shell
			{ "shotgun", MakeGun(.55, .2, 9, .1, 1.35, .3, .6, .14, .0028, .4, .5, { -.4, .5, -.5, .4, -.4, .5, -.5, .4 }) },
			{ "bow", MakeGun(.4, .18, 8, .1, 1, 0, 0, 0, .0048, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 }) },
		};
		static const GunFeel plain;
		for (const NamedGun& g : guns)
			if (item == g.id) return g.feel;
		return plain;
	}

	void SwayAt(double t, double amount, double& yaw, double& pitch)
	{
		yaw = amount * (std::sin(t * 1.3) + .45 * std::sin(t * 3.1 + 1.7));
		pitch = amount * .8 * (std::sin(t * 1.9 + .6) + .35 * std::sin(t * 4.3));
	}
}
