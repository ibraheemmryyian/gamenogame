// The work animations and the third person rig hold together at any frame rate. No JavaScript twin: these are ours.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "Z1Motor.h"
#include "Player/Rules/Z1Gesture.h"
#include "Player/Rules/Z1Rig.h"

using namespace z1::player;

static int passed = 0, failed = 0;
#define CHECK(cond, what) do { if (cond) passed++; else { failed++; if (failed < 30) std::printf("FAILED line %d: %s\n", __LINE__, std::string(what).c_str()); } } while (0)

static double Dist(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
static bool Finite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

int main()
{
	const double rates[] = { 1.0 / 240, 1.0 / 144, 1.0 / 60, 1.0 / 30, 1.0 / 12 };
	for (int k = 1; k < static_cast<int>(GestureKind::Count); k++)
	{
		const GestureKind kind = static_cast<GestureKind>(k);
		const GestureDef& g = GestureOf(kind);
		const std::string name = "gesture " + std::to_string(k);
		CHECK(!g.keys.empty(), name + " has keys");
		for (size_t i = 1; i < g.keys.size(); i++) CHECK(g.keys[i].t > g.keys[i - 1].t, name + " keys in order");
		for (const GestureSound& s : g.sounds) CHECK(s.t >= 0 && s.t <= 1, name + " sound in range");
		CHECK(g.impact <= 1, name + " impact in range");

		for (const double dt : rates)
		{
			GesturePlayer p;
			p.Start(kind);
			CHECK(p.Weight() < 1e-9, name + " starts from the base pose");
			std::vector<GestureEvent> events;
			int sounds = 0, impacts = 0, frames = 0;
			double lastWeight = 0, hitAt = -1, expected = p.ImpactIn();
			GesturePose last = p.Pose();
			const double run = g.loop ? g.seconds * 3 - dt / 2 : g.seconds + .5;
			for (double t = 0; t < run; t += dt)
			{
				events.clear();
				p.Update(dt, events);
				frames++;
				for (const GestureEvent& e : events)
				{
					if (e.type == GestureEvent::Sound) sounds++;
					else { impacts++; if (hitAt < 0) hitAt = t + dt; }
				}
				const double w = p.Weight();
				CHECK(w >= 0 && w <= 1, name + " weight");
				const GesturePose q = p.Pose();
				CHECK(Finite(q.grip) && Finite(q.rot) && Finite(q.handR) && Finite(q.handL), name + " pose is finite");
				// no teleporting: at 60 frames a second the hands never jump (a strike is fast, a jump is not)
				if (dt <= 1.0 / 60 && p.Active()) CHECK(Dist(q.grip, last.grip) * w < .15 && Dist(q.handR, last.handR) * w < .35, name + " moves smoothly");
				if (dt <= 1.0 / 60) CHECK(std::fabs(w - lastWeight) < .25, name + " blends smoothly");
				lastWeight = w; last = q;
				CHECK(std::fabs(p.ShakePitch()) < 8 && std::fabs(p.ShakeRoll()) < 8, name + " camera recoil stays small");
			}
			const int rounds = g.loop ? 3 : 1;
			CHECK(sounds == static_cast<int>(g.sounds.size()) * rounds, name + " each sound once, got " + std::to_string(sounds));
			CHECK(impacts == (g.impact >= 0 ? rounds : 0), name + " each blow once, got " + std::to_string(impacts));
			if (g.impact >= 0 && !g.loop) CHECK(std::fabs(hitAt - expected) <= dt + 1e-9, name + " the blow lands when ImpactIn said");
			if (!g.loop) CHECK(!p.Active() && p.Weight() == 0, name + " ends");
		}

		// cut off half way, it eases out rather than snapping
		GesturePlayer p;
		std::vector<GestureEvent> events;
		p.Start(kind);
		for (double t = 0; t < g.seconds * .5; t += 1.0 / 60) p.Update(1.0 / 60, events);
		double w = p.Weight();
		p.Stop();
		for (int i = 0; i < 30; i++)
		{
			p.Update(1.0 / 60, events);
			CHECK(p.Weight() <= w + 1e-9, name + " only fades once stopped");
			CHECK(w - p.Weight() < .2, name + " fades smoothly");
			w = p.Weight();
		}
		CHECK(!p.Active(), name + " stopped");
	}

	// one cut short by the next: the hands cross over, they do not jump
	for (int a = 1; a < static_cast<int>(GestureKind::Count); a++)
	for (int b = 1; b < static_cast<int>(GestureKind::Count); b++)
	{
		GesturePlayer p;
		std::vector<GestureEvent> events;
		p.Start(static_cast<GestureKind>(a));
		for (int i = 0; i < 20; i++) p.Update(1.0 / 60, events);
		const double w = p.Weight();
		const GesturePose before = p.Pose();
		p.Start(static_cast<GestureKind>(b));
		CHECK(std::fabs(p.Weight() - w) < 1e-6, "restart keeps the weight");
		if (w > 0) CHECK(Dist(p.Pose().grip, before.grip) < 1e-6 && Dist(p.Pose().handR, before.handR) < 1e-6, "restart keeps the pose");
	}

	// a caller's own length is kept, so a swing is over when the next may start
	{
		GesturePlayer p;
		std::vector<GestureEvent> events;
		p.Start(GestureKind::Fell, 1.0);
		double t = 0;
		while (p.Active() && t < 3) { p.Update(1.0 / 120, events); t += 1.0 / 120; }
		CHECK(std::fabs(t - 1.0) < .02, "a swing lasts the axe's rate, not " + std::to_string(t));
	}

	// the figure: bones keep their length whatever is asked of them
	const PoseKind kinds[] = { PoseKind::Long, PoseKind::Short, PoseKind::Melee, PoseKind::Stab, PoseKind::Fist, PoseKind::Hold };
	for (int k = 0; k < static_cast<int>(GestureKind::Count); k++)
	for (const PoseKind kind : kinds)
	for (int step = 0; step < 24; step++)
	{
		const GestureDef& g = GestureOf(static_cast<GestureKind>(k));
		GesturePose pose;
		if (!g.keys.empty()) pose = g.keys[step % g.keys.size()].pose;
		RigInput in;
		in.speed = (step % 4) * 1.8; in.phase = step * .7; in.crouch = step % 3 == 0 ? 1 : 0; in.pitch = (step % 5 - 2) * .6;
		in.kind = kind; in.aim = step % 2 == 0; in.carrying = step % 7 == 0; in.down = step % 11 == 0;
		if (!g.keys.empty()) { in.gesture = &pose; in.weight = (step % 6) / 5.0; in.leftOnTool = g.leftOnTool; in.gestureLeft = g.useLeft; }
		const Rig r = BuildRig(in);
		CHECK(std::fabs(Dist(r.shoulderR, r.elbowR) - UpperArm) < 1e-6 && std::fabs(Dist(r.elbowR, r.handR) - ForeArm) < 1e-6, "right arm lengths");
		CHECK(std::fabs(Dist(r.shoulderL, r.elbowL) - UpperArm) < 1e-6 && std::fabs(Dist(r.elbowL, r.handL) - ForeArm) < 1e-6, "left arm lengths");
		CHECK(std::fabs(Dist(r.hipR, r.kneeR) - Thigh) < 1e-6 && std::fabs(Dist(r.kneeR, r.footR) - Shin) < 1e-6, "right leg lengths");
		CHECK(std::fabs(Dist(r.hipL, r.kneeL) - Thigh) < 1e-6 && std::fabs(Dist(r.kneeL, r.footL) - Shin) < 1e-6, "left leg lengths");
		CHECK(Finite(r.head) && r.head.y > .5 && r.head.y < 2.0, "head where a head goes");
		CHECK(r.footR.y > -.25 && r.footL.y > -.25, "feet not far under the ground");
	}
	// standing still, unhurried: upright, hands by the sides, feet on the floor
	{
		RigInput in;
		const Rig r = BuildRig(in);
		CHECK(std::fabs(r.head.y - 1.64) < .1, "standing height " + std::to_string(r.head.y));
		CHECK(r.handR.y < 1.0 && r.handL.y < 1.0 && r.handR.x > .15 && r.handL.x < -.15, "hands hang");
		CHECK(std::fabs(r.footR.y - .05) < .03 && std::fabs(r.footL.y - .05) < .03, "feet down");
	}
	const Vec3 ahead = ToolForward({ 0, 0, 0 }), leftward = ToolForward({ 0, Pi / 2, 0 }), upward = ToolForward({ Pi / 2, 0, 0 });
	CHECK(Dist(ahead, { 0, 0, 1 }) < 1e-9 && Dist(leftward, { -1, 0, 0 }) < 1e-9 && Dist(upward, { 0, 1, 0 }) < 1e-9, "tool directions");

	{
		// glancing and biting
		const Vec3 foot{ 0, 0, 2 }, top{ 0, 3, 2 }, eye{ 0, 1.6, 0 };
		CHECK(GlanceOf(eye, { 0, 0, 1 }, foot, top, .3) < .05, "dead centre");
		const Vec3 wide = DirTo(eye, { .29, 1.6, 2 }), past = DirTo(eye, { .8, 1.6, 2 });
		CHECK(GlanceOf(eye, wide, foot, top, .3) > GLANCE, "near the edge");
		CHECK(GlanceOf(eye, past, foot, top, .3) > 1.5, "clean past");
		GesturePlayer a, b, c;
		std::vector<GestureEvent> heard;
		a.Start(GestureKind::Fell, 1.0); b.Start(GestureKind::Fell, 1.0); c.Start(GestureKind::Fell, 1.0);
		for (int i = 0; i < 46; i++) { a.Update(.01, heard); b.Update(.01, heard); c.Update(.01, heard); }
		b.Strike(0.2); c.Strike(1.2);
		CHECK(!b.Glanced() && c.Glanced(), "which is which");
		CHECK(Dist(a.Aftermath().grip, {}) == 0, "nothing until struck");
		for (int i = 0; i < 9; i++) { a.Update(.01, heard); b.Update(.01, heard); c.Update(.01, heard); }
		CHECK(Dist(a.Pose().rot, b.Pose().rot) > .02, "a bite tugs");
		CHECK(Dist(a.Pose().grip, c.Pose().grip) > .08, "a glance skids");
		for (int i = 0; i < 40; i++) { a.Update(.01, heard); b.Update(.01, heard); c.Update(.01, heard); }
		CHECK(Dist(a.Pose().grip, b.Pose().grip) < 1e-6 && Dist(a.Pose().grip, c.Pose().grip) < 1e-6, "both come back");
		c.Start(GestureKind::Fell, 1.0);
		CHECK(!c.Glanced(), "a new swing starts clean");
	}

	{
		// the way up a watchtower and down again
		const Vec3 ground{ 0, 1, 0 }, deck{ 1, 5, 2 };
		CHECK(Dist(ClimbPath(ground, deck, 0), ground) < 1e-9 && Dist(ClimbPath(ground, deck, 1), deck) < 1e-9, "from the ground to the deck");
		CHECK(Dist(ClimbPath(deck, ground, 0), deck) < 1e-9 && Dist(ClimbPath(deck, ground, 1), ground) < 1e-9, "and back");
		CHECK(ClimbPath(ground, deck, .5).x < .01 && ClimbPath(ground, deck, .5).y > 2.5, "up first, then over");
		CHECK(ClimbPath(deck, ground, .15).y > 4.99 && ClimbPath(deck, ground, .15).x < .9, "off the deck first, then down");
		CHECK(ClimbSeconds(4) > 1.2 && ClimbSeconds(4) < 2.0 && ClimbSeconds(-4) == ClimbSeconds(4), "a tower takes a moment");
	}

	std::printf("gestures: %d passed, %d failed\n", passed, failed);
	return failed ? 1 : 0;
}
