// The HUD's moving parts as plain C++: the loudness strip, the compass marks, the noise you make, toasts
// and chat. Port of godot/ui/noise_strip.gd, hud_compass.gd and the timing in hud.gd. Drawing is elsewhere.
#pragma once

#include "Z1HudLogic.h"

#include <deque>
#include <string>
#include <vector>

namespace z1::hud
{
struct NoisePulse { float Radius; double Born; float Sharp; };

class NoiseStripModel
{
public:
	static constexpr double Travel = 0.5, Linger = 1.7;
	void Pulse(float Radius, float Sharp = 1.f);
	void Step(double Dt);
	float Amplitude(float U) const;              // 0..1 at U (0 = you, 1 = StripMax metres)
	size_t PulseCount() const { return Pulses.size(); }
	double Time = 0;
private:
	std::deque<NoisePulse> Pulses;
};

struct CompassMark { std::string Key, Label; double Degrees = 0; float Distance = 0; double Born = 0; bool Strong = false; };

class CompassModel
{
public:
	void Heard(const std::string& Key, const std::string& Label, double Degrees, float Distance, bool Strong);
	void Step(double Dt, double HeadingDegrees);
	static double Life(const CompassMark& M) { return M.Strong ? 9.0 : 5.0; }
	std::vector<CompassMark> Marks;
	double Heading = 0, Time = 0;
};

// a server `sound` message {k, x, z, r, by}
struct HeardSound { std::string Kind; float Radius = 0, X = 0, Z = 0; };

struct Line { std::string From, Text; bool Bad = false, Good = false; double Born = 0; };

class HudModel
{
public:
	NoiseStripModel Strip;
	CompassModel Compass;
	std::deque<Line> Toasts, Chat;
	float Loud = 0;                              // metres your noise carries right now
	float Flash = 0;                             // red flash after being hurt
	float HitTime = -1;
	bool HitKill = false, HitHead = false;
	std::vector<std::pair<double, double>> Arcs; // damage direction: relative degrees, seconds left

	void Heard(const HeardSound& M, float MeX, float MeZ, bool Mine);
	void Toast(const std::string& Text, const std::string& Tone = "");
	void Say(const std::string& From, const std::string& Text);
	void Hurt(double MyYaw, float Dx, float Dz, float Damage);
	void HitMark(bool Head, bool Kill);
	void Step(double Dt, double MyYaw, float ServerLoudness);
	double Time = 0;
private:
	double PeakHold = 0;
};
}
