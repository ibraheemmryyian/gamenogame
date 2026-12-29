#include "Z1Rig.h"

namespace z1::player
{
	namespace
	{
		Vec3 RigAdd(const Vec3& a, const Vec3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
		Vec3 RigSub(const Vec3& a, const Vec3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
		Vec3 RigScale(const Vec3& a, double k) { return { a.x * k, a.y * k, a.z * k }; }
		double RigDot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
		double RigLength(const Vec3& a) { return std::sqrt(RigDot(a, a)); }
		Vec3 RigUnit(const Vec3& a, const Vec3& otherwise)
		{
			const double l = RigLength(a);
			return l > 1e-9 ? RigScale(a, 1 / l) : otherwise;
		}
		Vec3 RigMix(const Vec3& a, const Vec3& b, double f) { return RigAdd(a, RigScale(RigSub(b, a), f)); }
	}

	Vec3 TwoBone(const Vec3& from, const Vec3& to, double a, double b, const Vec3& pole, Vec3& end)
	{
		const Vec3 v = RigSub(to, from);
		const Vec3 dir = RigUnit(v, { 0, -1, 0 });
		const double d = Clamp(RigLength(v), std::fabs(a - b) + 1e-4, a + b - 1e-4);
		const double x = (a * a - b * b + d * d) / (2 * d);
		const double h = std::sqrt(std::max(0.0, a * a - x * x));
		Vec3 side = RigSub(pole, RigScale(dir, RigDot(pole, dir)));
		// a pole along the bone says nothing: any sideways direction will do
		if (RigLength(side) < 1e-6) side = RigSub({ 1, 0, 0 }, RigScale(dir, dir.x));
		side = RigUnit(side, { 0, 0, 1 });
		end = RigAdd(from, RigScale(dir, d));
		return RigAdd(from, RigAdd(RigScale(dir, x), RigScale(side, h)));
	}

	Vec3 ToolForward(const Vec3& rot)
	{
		return { -std::sin(rot.y) * std::cos(rot.x), std::sin(rot.x), std::cos(rot.y) * std::cos(rot.x) };
	}

	double ReloadReach(double t)
	{
		auto ease = [](double x) { x = Clamp(x, 0, 1); return x * x * (3 - 2 * x); };
		return t < 0 ? 0 : ease((t - .08) / .24) * (1 - ease((t - .42) / (ReloadSeats - .42)));
	}

	GestureKind SwingGesture(const ItemDef* def)
	{
		if (!def || !def->Is("melee")) return def && def->Is("weapon") ? GestureKind::Strike : GestureKind::Punch;
		return def->rate < .9 && def->reach < 1.8 ? GestureKind::Slash : GestureKind::Strike;
	}

	Rig BuildRig(const RigInput& in)
	{
		const GesturePose none;
		const double w = in.gesture ? Clamp(in.weight, 0, 1) : 0;
		const GesturePose& g = w > 0 ? *in.gesture : none;

		const double move = Clamp(in.speed / 3.0, 0, 1), run = Clamp((in.speed - 3.2) / 2.0, 0, 1);
		const double low = Clamp(in.crouch + (in.down ? 1 : 0), 0, 1);
		const double swing = std::sin(in.phase);

		Rig r;
		const double dip = low * .34 + (in.down ? .14 : 0) + g.dip * w;
		const double lean = low * .32 + run * .22 + (in.carrying ? .06 : 0) + g.lean * w;
		const double twist = g.twist * w + swing * .06 * move;
		r.pelvis = { 0, Clamp(.93 - dip, .3, 1.0) + std::fabs(std::cos(in.phase)) * .025 * move, -lean * .12 };

		// the trunk bends forward, then the chest turns
		const Vec3 up = { 0, std::cos(lean), std::sin(lean) };
		const Vec3 right = { std::cos(twist), 0, -std::sin(twist) };
		r.chest = RigAdd(r.pelvis, RigScale(up, .46));
		r.neck = RigAdd(r.pelvis, RigScale(up, .57));
		const double nod = Clamp(-in.pitch * .5 + lean * .4, -.5, .8);
		r.head = RigAdd(r.neck, { 0, .14 * std::cos(nod), .14 * std::sin(nod) });
		r.shoulderR = RigAdd(r.chest, RigScale(right, .21));
		r.shoulderL = RigAdd(r.chest, RigScale(right, -.21));

		// hands: hanging and swinging, or around what they hold, relative to the chest
		const double stride = swing * (.16 + .14 * run) * move;
		Vec3 handR = { .27, -.55, .03 - stride }, handL = { -.27, -.55, .03 + stride };
		handR.y += std::max(0.0, -swing) * .06 * move + run * .14;
		handL.y += std::max(0.0, swing) * .06 * move + run * .14;
		Vec3 tool = { -.35, 0, 0 };
		const double aimUp = Clamp(in.pitch, -1.2, 1.2);
		switch (in.kind)
		{
		case PoseKind::Long:
			handR = in.aim ? Vec3{ .14, -.07, .28 } : Vec3{ .18, -.27, .22 };
			handL = in.aim ? Vec3{ -.02, -.05, .52 } : Vec3{ -.08, -.17, .40 };
			tool = in.aim ? Vec3{ aimUp, 0, 0 } : Vec3{ .12, .5, 0 };
			break;
		case PoseKind::Short:
			handR = in.aim ? Vec3{ .07, -.02, .52 } : Vec3{ .24, -.40, .22 };
			handL = in.aim ? Vec3{ .00, -.05, .48 } : handL;
			tool = { in.aim ? aimUp : -.2, 0, 0 };
			break;
		case PoseKind::Melee:
		case PoseKind::Stab:
			handR = { .28, -.38, .18 };
			tool = { .55, .1, 0 };
			break;
		case PoseKind::Hold:
			handR = { .24, -.33, .28 };
			tool = { 0, 0, 0 };
			break;
		default: break;
		}
		if (in.carrying)
		{
			handR = { .30, .14, .14 };                        // up on the log
			handL = { -.26, -.53, .05 + stride * .5 };
		}
		Vec3 wantR = RigAdd(r.chest, handR), wantL = RigAdd(r.chest, handL);
		// reloading: the muzzle comes up and the left hand goes to the belt and back
		if (in.reload >= 0 && (in.kind == PoseKind::Long || in.kind == PoseKind::Short))
		{
			wantL = RigMix(wantL, RigAdd(r.pelvis, { -.22, .06, .10 }), ReloadReach(in.reload));
			tool.x += std::sin(Pi * Clamp(in.reload, 0, 1)) * .3;
		}

		// the gesture's hands are placed from the feet
		if (w > 0)
		{
			if (!in.keepRight)
			{
				wantR = RigMix(wantR, g.handR, w);
				tool = RigMix(tool, g.tool, w);
			}
			if (in.leftOnTool) wantL = RigMix(wantL, RigAdd(g.handR, RigScale(ToolForward(g.tool), .17)), w);
			else if (in.gestureLeft) wantL = RigMix(wantL, g.handL, w);
		}
		r.tool = tool;
		r.elbowR = TwoBone(r.shoulderR, wantR, UpperArm, ForeArm, RigAdd(RigScale(right, .7), { 0, -1, -.4 }), r.handR);
		r.elbowL = TwoBone(r.shoulderL, wantL, UpperArm, ForeArm, RigAdd(RigScale(right, -.7), { 0, -1, -.4 }), r.handL);

		// legs: a stride along the way they face, knees forward
		r.hipR = RigAdd(r.pelvis, { .11, -.03, 0 });
		r.hipL = RigAdd(r.pelvis, { -.11, -.03, 0 });
		const double step = (.24 + .14 * run) * move;
		// a working stance, one foot ahead
		const double brace = w * Clamp(g.lean * 1.4 + std::fabs(g.twist) * .4, 0, 1) * (1 - move);
		const Vec3 footR = { .14 + brace * .03, .05 + std::max(0.0, std::cos(in.phase)) * .12 * move, swing * step - brace * .2 - (in.down ? .4 : 0) };
		const Vec3 footL = { -.14 - brace * .03, .05 + std::max(0.0, -std::cos(in.phase)) * .12 * move, -swing * step + brace * .22 + low * .12 };
		r.kneeR = TwoBone(r.hipR, footR, Thigh, Shin, { 0, in.down ? -1.0 : 0.0, 1 }, r.footR);
		r.kneeL = TwoBone(r.hipL, footL, Thigh, Shin, { 0, 0, 1 }, r.footL);
		return r;
	}
}
