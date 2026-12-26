#include "Z1HudModel.h"

#include <algorithm>
#include <cmath>

namespace z1::hud
{
void NoiseStripModel::Pulse(float Radius, float Sharp)
{
	Pulses.push_back({Radius, Time, Sharp});
	if (Pulses.size() > 26) Pulses.pop_front();
}

void NoiseStripModel::Step(double Dt)
{
	Time += Dt;
	while (!Pulses.empty() && Time - Pulses.front().Born >= Travel + Linger) Pulses.pop_front();
}

float NoiseStripModel::Amplitude(float U) const
{
	double A = 0;
	for (const NoisePulse& P : Pulses)
	{
		const double End = StripPos(P.Radius), Age = Time - P.Born;
		const double Front = End * std::pow(std::min(1.0, Age / Travel), 0.8);
		if (U > Front + 0.012 || End <= 0 || Age >= Travel + Linger) continue;
		const double Fade = Age < Travel ? 1.0 : 1.0 - (Age - Travel) / Linger;
		const double Die = std::max(0.0, 1.0 - std::pow(U / End, 2.6));
		const double Wake = std::exp(-(Front - U) * (Age < Travel ? 5.0 : 1.6));
		A += (0.42 + 0.58 * End) * Fade * Fade * Die * (0.35 + 0.65 * Wake) * P.Sharp;
	}
	return static_cast<float>(std::min(1.0, A));
}

void CompassModel::Heard(const std::string& Key, const std::string& Label, double Degrees, float Distance, bool Strong)
{
	auto Found = std::find_if(Marks.begin(), Marks.end(), [&](const CompassMark& M) { return M.Key == Key; });
	const CompassMark Mark{Key, Label, Degrees, Distance, Time, Strong};
	if (Found != Marks.end()) *Found = Mark;
	else
	{
		Marks.push_back(Mark);
		if (Marks.size() > 14) Marks.erase(Marks.begin());
	}
}

void CompassModel::Step(double Dt, double HeadingDegrees)
{
	Time += Dt;
	Heading = HeadingDegrees;
	Marks.erase(std::remove_if(Marks.begin(), Marks.end(), [&](const CompassMark& M) { return Time - M.Born >= Life(M); }), Marks.end());
}

void HudModel::Heard(const HeardSound& M, float MeX, float MeZ, bool Mine)
{
	if (Mine)
	{
		Strip.Pulse(M.Radius, (M.Kind == "sneak" || M.Kind == "loot") ? 0.5f : 1.f);
		if (M.Radius >= Loud * 0.8f) PeakHold = 0.7;
		Loud = std::max(Loud, M.Radius);
		return;
	}
	const std::string Label = SoundLabel(M.Kind);
	if (Label.empty() || M.Kind == "moan") return;
	const float Dx = M.X - MeX, Dz = M.Z - MeZ, D = std::hypot(Dx, Dz);
	if (D < 2) return;
	const bool Strong = M.Radius >= 100 || M.Kind == "scream" || M.Kind == "door_bash";
	const std::string Key = Label + ":" + std::to_string(std::lround(M.X / 14)) + ":" + std::to_string(std::lround(M.Z / 14));
	Compass.Heard(Key, Label, BearingTo(MeX, MeZ, M.X, M.Z), D, Strong);
}

void HudModel::Toast(const std::string& Text, const std::string& Tone)
{
	Toasts.push_back({"", Text, Tone == "bad", Tone == "good", Time});
	while (Toasts.size() > 5) Toasts.pop_front();
}

void HudModel::Say(const std::string& From, const std::string& Text)
{
	Chat.push_back({From, Text, false, false, Time});
	while (Chat.size() > 7) Chat.pop_front();
}

void HudModel::Hurt(double MyYaw, float Dx, float Dz, float Damage)
{
	Flash = std::min(1.f, Flash + 0.25f + Damage / 45.f);
	if (Dx != 0 || Dz != 0) Arcs.emplace_back(Turn(Bearing(MyYaw), Bearing(std::atan2(-Dx, -Dz))), 1.2);
}

void HudModel::HitMark(bool Head, bool Kill) { HitTime = 0; HitHead = Head; HitKill = Kill; }

void HudModel::Step(double Dt, double MyYaw, float ServerLoudness)
{
	Time += Dt;
	PeakHold -= Dt;
	Loud = std::max(ServerLoudness, Loud - static_cast<float>(PeakHold > 0 ? 0.0 : Dt * std::max(8.0, Loud * 1.3)));
	Strip.Step(Dt);
	Compass.Step(Dt, Bearing(MyYaw));
	Flash = std::max(0.f, Flash - static_cast<float>(Dt * 1.6));
	if (HitTime >= 0) { HitTime += static_cast<float>(Dt); if (HitTime > 0.35f) HitTime = -1; }
	for (auto& Arc : Arcs) Arc.second -= Dt;
	Arcs.erase(std::remove_if(Arcs.begin(), Arcs.end(), [](const std::pair<double, double>& A) { return A.second <= 0; }), Arcs.end());
	while (!Toasts.empty() && Time - Toasts.front().Born > 6.0) Toasts.pop_front();
}
}
