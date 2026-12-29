#include "Z1Feel.h"

namespace z1::player
{
	void Feel::Shot(double recoil, double side)
	{
		const double k = Clamp(recoil / .045, .3, 2.2);
		forward.v -= .9 * k;
		up.v += .12 * k;
		roll.v += 22 * k * Clamp(side, -1, 1);
		fov.v += 38 * k;
	}

	void Feel::Swing(double seconds) { strikeIn = std::max(0.0, seconds) * .38; }

	void Feel::Hit(bool melee, bool head, bool kill)
	{
		if (!melee)
		{
			if (kill) fov.v -= 30;
			return;
		}
		hold = kill ? .11 : head ? .09 : .065;
		forward.v -= kill ? 1.3 : .9;       // the blow stops against something
		roll.v += (kill ? 40 : 26) * swingSide;
		swingSide = -swingSide;
		fov.v -= kill ? 45 : 22;
	}

	void Feel::Hurt(double fromRight, double fromAhead, double damage)
	{
		const double k = Clamp(damage / 18, .35, 1.6);
		right.v -= 1.4 * k * fromRight;
		forward.v -= 1.4 * k * fromAhead;
		roll.v -= 70 * k * fromRight;       // knocked away from the side it came from
		up.v -= .3 * k;
		fov.v += 35 * k;
	}

	void Feel::Land(double speed)
	{
		if (speed < 3) return;
		const double k = Clamp((speed - 3) / 7, 0, 1.4);
		up.v -= .8 * k;
		forward.v += .25 * k;
		fov.v += 25 * k;
	}

	void Feel::Footfall(bool running)
	{
		if (running) up.v -= .14;
	}

	void Feel::Reset() { *this = Feel(); }

	FeelOut Feel::Update(double dt, const FeelIn& in)
	{
		dt = Clamp(dt, 0, .25);
		const double sprint = in.running && in.forward > 3 ? 1 : 0;
		// a strafe tips the head into it; so does a hard turn at a run
		const double leanTo = (Clamp(in.right / 4, -1, 1) * 1.1 - Clamp(in.yawRate / 3, -1, 1) * 1.3 * sprint) * (1 - .7 * in.aim);
		const double third = in.thirdPerson ? 1 : 0;
		for (double left = dt; left > 1e-9;)
		{
			const double h = std::min(left, 1.0 / 120);
			left -= h;
			right.Step(h, 0, 220);
			up.Step(h, 0, 200);
			forward.Step(h, 0, 240);
			roll.Step(h, 0, 170);
			fov.Step(h, 0, 200);
			lean.Step(h, leanTo, 70);
			wide.Step(h, sprint * 6, 45);
			// behind the shoulder the camera trails a little, so starting and stopping have weight
			trailRight.Step(h, -Clamp(in.right, -6, 6) * .018 * third, 30);
			trailForward.Step(h, -Clamp(in.forward, -6, 6) * .025 * third, 30);
			if (strikeIn >= 0)
			{
				strikeIn -= h;
				if (strikeIn < 0) forward.v += .7; // the step into the blow
			}
			if (hold > 0)
			{
				hold -= h;
				lag = std::min(.12, lag + h * .92);
			}
			else lag = std::max(0.0, lag - h * 1.6);
		}
		const double m = Clamp(in.motion, 0, 1);
		FeelOut out;
		out.right = Clamp(right.x + trailRight.x, -.15, .15) * m;
		out.up = Clamp(up.x, -.14, .1) * m;
		out.forward = Clamp(forward.x + trailForward.x, -.18, .14) * m;
		out.roll = Clamp(roll.x + lean.x, -5, 5) * m;
		out.fov = Clamp(fov.x + wide.x * (1 - in.aim), -6, 10) * m;
		out.lag = lag;
		return out;
	}
}
