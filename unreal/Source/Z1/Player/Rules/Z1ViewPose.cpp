#include "Z1ViewPose.h"

namespace z1::player
{
	namespace
	{
		struct KeyPose { double x, y, z, rx, ry, rz; };
		struct KindPoses { KeyPose hip, run; bool swings; KeyPose wind, end; };
		// same order as PoseKind: Long, Short, Melee, Stab, Fist, Hold
		const KindPoses GViewPoses[] = {
			{ { .16, -.19, -.32, 0, .04, 0 }, { .1, -.27, -.27, -.5, .75, .35 }, false, {}, {} },
			{ { .15, -.17, -.33, .02, .05, 0 }, { .12, -.26, -.25, -.75, .25, .2 }, false, {}, {} },
			{ { .2, -.27, -.36, 1.05, .25, -.3 }, { .18, -.3, -.3, .7, .35, -.6 }, true, { .32, -.1, -.24, 1.75, .7, -1.1 }, { -.2, -.33, -.44, .15, -.75, .7 } },
			{ { .17, -.24, -.33, .25, .2, -.2 }, { .15, -.28, -.28, .05, .35, -.3 }, true, { .22, -.2, -.18, .45, .35, -.4 }, { .03, -.15, -.62, -.05, -.05, .1 } },
			{ { .15, -.2, -.3, .3, 0, 0 }, { .16, -.25, -.24, .1, .2, 0 }, true, { .18, -.18, -.2, .35, .15, 0 }, { .05, -.12, -.6, .15, -.1, 0 } },
			{ { .14, -.2, -.3, .15, .25, 0 }, { .13, -.26, -.24, -.2, .45, .2 }, true, { .24, -.08, -.18, 1.2, .5, -.3 }, { .08, -.12, -.62, -.2, .1, 0 } },
		};
		double ViewSmooth(double x) { return x * x * (3 - 2 * x); }
		KeyPose ViewMix(const KeyPose& a, const KeyPose& b, double f)
		{
			return { Lerp(a.x, b.x, f), Lerp(a.y, b.y, f), Lerp(a.z, b.z, f), Lerp(a.rx, b.rx, f), Lerp(a.ry, b.ry, f), Lerp(a.rz, b.rz, f) };
		}
	}

	PoseKind PoseKindOf(const ItemDef* d)
	{
		if (!d) return PoseKind::Fist;
		if (d->Is("weapon")) return d->hands == 1 ? PoseKind::Short : PoseKind::Long;
		if (d->Is("melee")) return d->reach < 1.8 ? PoseKind::Stab : PoseKind::Melee;
		if (d->build || d->Is("tool")) return PoseKind::Melee;
		return PoseKind::Hold;
	}

	ViewPose ViewModelRules::Update(double dt, const ViewState& s)
	{
		dt = std::min(dt, .1);
		if (s.item != itemId)
		{
			itemId = s.item; def = s.item.empty() ? nullptr : FindItem(s.item); kind = PoseKindOf(def); equipT = 0;
		}
		const KindPoses& K = GViewPoses[static_cast<int>(kind)];
		if (!hasLast) { lastYaw = s.yaw; lastPitch = s.pitch; hasLast = true; }
		const double dy = WrapAngle(s.yaw - lastYaw), dp = s.pitch - lastPitch;
		lastYaw = s.yaw; lastPitch = s.pitch;
		const double sw = 1 - .75 * aimS;
		swayX += (Clamp(dy * 1.6, -.07, .07) * sw - swayX) * Ease(9, dt);
		swayY += (Clamp(-dp * 1.6, -.06, .06) * sw - swayY) * Ease(9, dt);
		aimS += ((s.aim > .5 && def && def->Is("weapon") ? 1 : 0) - aimS) * Ease(14, dt);
		runS += (s.run - runS) * Ease(8, dt);
		blockS += (s.block - blockS) * Ease(10, dt);
		guardS += (s.guard - guardS) * Ease(14, dt);
		equipT = std::min(1.0, equipT + dt / .32);
		if (s.shotAt != lastShot) { lastShot = s.shotAt; kickV += 1 + (def && def->recoil != 0 ? def->recoil : .02) * 22; }
		kickV -= (kick * 260 + kickV * 22) * dt; kick += kickV * dt;
		joltV -= (jolt * 300 + joltV * 20) * dt; jolt += joltV * dt;

		// the pose: hip or sights, then whatever the hands are doing on top
		KeyPose q = K.hip;
		const bool longOrShort = kind == PoseKind::Long || kind == PoseKind::Short;
		if (longOrShort)
		{
			const double a = ViewSmooth(aimS), ay = -top - .012;
			q.x = Lerp(q.x, 0, a); q.y = Lerp(q.y, ay, a); q.z = Lerp(q.z, kind == PoseKind::Long ? -.24 : -.3, a); q.rx *= 1 - a; q.ry *= 1 - a;
		}
		q = ViewMix(q, K.run, ViewSmooth(runS * (1 - aimS)));
		const double st = (s.t - s.swingAt) / std::max(.25, s.swingDur);
		if (K.swings && st >= 0 && st < 1)
		{
			const KeyPose a = q;
			if (st < .16) { const double u = st / .16; q = ViewMix(a, K.wind, 1 - (1 - u) * (1 - u)); }
			else if (st < .34) { const double u = (st - .16) / .18; q = ViewMix(K.wind, K.end, u * u); }
			else q = ViewMix(K.end, a, ViewSmooth((st - .34) / .66));
		}
		if (s.reload >= 0) { const double u = std::sin(Pi * Clamp(s.reload, 0, 1)); q.y -= .1 * u; q.z += .04 * u; q.rx -= .35 * u; q.rz += .7 * u; q.ry -= .15 * u; } // magazine side up
		if (s.use > 0) { const double u = std::sqrt(std::sin(Pi * Clamp(s.use, 0, 1))); q.x = Lerp(q.x, .02, u); q.y = Lerp(q.y, -.1, u); q.z = Lerp(q.z, -.16, u); q.rx = Lerp(q.rx, .9, u); } // to the mouth
		const double e = 1 - equipT; q.y -= .32 * e * e; q.rx -= .9 * e * e;
		const double b = ViewSmooth(blockS); q.y -= .06 * b; q.z += .1 * b; q.rx -= .75 * b; q.ry += .3 * b;
		const double g = ViewSmooth(guardS); q.x -= .11 * g; q.y += .07 * g; q.z -= .02 * g; q.rz += 1.05 * g; q.rx += .3 * g; // across the body
		const double bob = s.bob * (1 - .85 * aimS) * (1 - .4 * runS), ph = s.bobPh;
		q.x += std::sin(ph) * .014 * bob + swayX;
		q.y += std::sin(ph * 2) * .011 * bob + swayY - .004 * std::sin(s.t * 1.3) * (1 - aimS);
		q.rz += std::sin(ph) * .03 * bob;
		q.z += .2 * kick + .08 * jolt; q.rx += .5 * kick * (kind == PoseKind::Short ? 1.5 : 1) + .25 * jolt; q.y += .03 * kick;

		ViewPose out;
		out.p = { q.x, q.y, q.z }; out.r = { q.rx, q.ry, q.rz }; out.kind = kind;
		out.fistL = { -.15 + swayX - std::sin(ph) * .014 * bob, -.21 + swayY + std::sin(ph * 2) * .011 * bob - .32 * e * e - .06 * b, -.29 + .1 * b };
		out.fistL.x += .06 * g; out.fistL.y += .11 * g; out.fistL.z += .03 * g;
		return out;
	}
}
