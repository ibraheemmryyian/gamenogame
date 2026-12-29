#include "Z1WildAir.h"

#include <algorithm>
#include <cmath>

namespace z1::wild
{
namespace
{
	constexpr double TURN = 6.283185307179586;
	double In(double A, double B, double X) { const double T = std::clamp((X - A) / (B - A), 0.0, 1.0); return T * T * (3 - 2 * T); }
	/** 1 between From and To of the clock, easing over an hour; To may be past midnight */
	double Hours(double Hour, double From, double To, double Ease = 1.0)
	{
		double H = Hour;
		if (H < From - Ease) H += 24;
		return In(From - Ease, From, H) * (1 - In(To, To + Ease, H));
	}
	bool Sits(const std::string& Name) { return Name == "cricket" || Name == "frog" || Name == "cicada"; }
	double Reach(const std::string& Name)
	{
		if (Name == "cricket") return 14;
		if (Name == "frog") return 26;
		if (Name == "leaf_rustle" || Name == "twig") return 16;
		return 28;
	}
	double Above(const std::string& Name)
	{
		if (Name == "songbird" || Name == "woodpecker" || Name == "owl" || Name == "cicada") return 6;
		if (Name == "shutter" || Name == "sign_creak" || Name == "tree_creak" || Name == "wind_chime") return 3;
		if (Name == "chain_clang" || Name == "halyard") return 7;
		return 0.2;
	}
}

const std::vector<std::string>& VoiceNames()
{
	static const std::vector<std::string> Names = {"songbird", "woodpecker", "owl", "cicada", "cricket", "frog", "leaf_rustle", "twig", "tree_creak", "shutter", "sign_creak", "can_roll", "drip", "water_lap", "fly_buzz", "chain_clang", "wind_chime", "halyard", "stone_fall", "boat_knock", "apple_drop"};
	return Names;
}

double Air::Rate(const std::string& Name, const Place& P)
{
	const double Dry = 1 - In(0.05, 0.35, P.Rain), Calm = 1 - In(0.45, 0.85, P.Wind), Day = Hours(P.Hour, 6, 19.5), Night = 1 - Hours(P.Hour, 5.5, 20, 0.7), Out = P.Indoors ? 0.0 : 1.0;
	const double Woods = In(0.05, 0.6, P.Trees), Safe = 1 - In(0.15, 0.7, P.Danger);
	if (Name == "songbird") return Out * Safe * Dry * (0.02 + 0.30 * Woods) * (Hours(P.Hour, 4.8, 8, 0.6) * 1.0 + 0.35 * Day) * (1 - 0.5 * P.Fog);
	if (Name == "woodpecker") return Out * Safe * Dry * 0.022 * Woods * Day;
	if (Name == "owl") return Out * Safe * Dry * 0.028 * Woods * Night;
	if (Name == "cicada") return Out * Safe * Dry * Calm * 0.05 * Woods * Hours(P.Hour, 11, 16.5);
	if (Name == "cricket") return Out * Dry * Calm * 0.30 * Night * (1 - 0.8 * P.Paved) * (1 - 0.6 * P.Built);
	if (Name == "frog") return Out * Calm * 0.30 * In(0.03, 0.2, P.Water) * std::max(Night, 0.35 * P.Wet) * (1 - In(0.6, 0.95, P.Rain));
	if (Name == "leaf_rustle") return Out * 0.05 * Woods * (0.4 + P.Wind);
	if (Name == "twig") return Out * 0.012 * Woods * (0.5 + Night);
	if (Name == "tree_creak") return Out * 0.09 * Woods * In(0.35, 0.9, P.Wind);
	if (Name == "shutter") return 0.05 * In(0.1, 0.4, P.Built) * In(0.4, 0.9, P.Wind);
	if (Name == "sign_creak") return Out * 0.05 * std::max(In(0.2, 0.6, P.Paved), P.Site == "motel" ? 1.0 : 0.0) * In(0.25, 0.7, P.Wind);
	if (Name == "can_roll") return Out * 0.03 * In(0.3, 0.7, P.Paved) * In(0.4, 0.8, P.Wind);
	if (Name == "drip") return 0.35 * In(0.25, 0.8, P.Wet) * (P.Indoors ? 1.0 : 0.6 * In(0.1, 0.5, P.Built + 0.4 * Woods)) * (P.Indoors ? 1 : 1 - In(0.2, 0.6, P.Rain));
	// what each of the outer places sounds like, so you know where you are with your eyes shut
	if (Name == "chain_clang") return P.Site == "works" ? 0.03 + 0.10 * P.Wind : 0;                   // a hoist chain against a girder
	if (Name == "wind_chime") return P.Site == "village" ? Out * 0.16 * In(0.08, 0.5, P.Wind) : 0;    // somebody's porch
	if (Name == "halyard") return P.Site == "airfield" || P.Site == "station" ? Out * 0.22 * In(0.08, 0.5, P.Wind) : 0;   // the rope on an empty flagpole
	if (Name == "stone_fall") return P.Site == "quarry" ? Out * (0.018 + 0.03 * P.Rain) : 0;
	if (Name == "boat_knock") return P.Site == "landing" ? Out * (0.06 + 0.16 * P.Wind) : 0;          // a boat against the jetty
	if (Name == "apple_drop") return P.Site == "orchard" ? Out * (0.025 + 0.05 * P.Wind) : 0;
	if (Name == "water_lap") return Out * 0.45 * In(0.08, 0.3, P.Water) * (0.5 + P.Wind);
	return 0;
}

double Air::Roll()
{
	Dice = Dice * 1664525u + 1013904223u;
	return ((Dice >> 8) & 0xFFFFu) / 65536.0;
}

void Air::Clear() { Singers.clear(); Next.clear(); QuietUntil = 0; }

void Air::Listen(const Place& P, const std::vector<std::pair<double, double>>& Crowd, double Now, std::vector<Voice>& Out)
{
	const auto Near = [&](double X, double Z, double R) { for (const auto& C : Crowd) if (std::hypot(C.first - X, C.second - Z) < R) return true; return false; };
	const bool Quiet = Now < QuietUntil;

	// insects and frogs keep to their own spot. Walk up to one and it stops: so does anything else that walks
	for (size_t I = 0; I < Singers.size();)
	{
		Singer& S = Singers[I];
		const double Far = std::hypot(S.X - P.X, S.Z - P.Z);
		if (Now > S.Until || Far > Reach(S.Name) * 1.7) { Singers[I] = Singers.back(); Singers.pop_back(); continue; }
		if (Near(S.X, S.Z, S.Name == "frog" ? 8 : 6) || Far < 2.5 || Quiet) S.Next = std::max(S.Next, Now + 5 + 6 * Roll());
		else if (Now >= S.Next)
		{
			Out.push_back({S.Name, S.X, S.Y, S.Z});
			S.Next = Now + (S.Name == "cricket" ? 1.5 + 1.3 * Roll() : S.Name == "frog" ? 1.8 + 3.5 * Roll() : 9 + 5 * Roll());
		}
		++I;
	}

	for (const std::string& Name : VoiceNames())
	{
		const double R = Rate(Name, P);
		auto It = Next.find(Name);
		// times are drawn from the rate now, so a change of place is heard within a few seconds
		if (It == Next.end()) It = Next.emplace(Name, R > 0 ? Now - std::log(1 - Roll() * 0.999) / R : Now + 3).first;
		if (R <= 1e-4) { It->second = Now + 3 + 3 * Roll(); continue; }
		It->second = std::min(It->second, Now + 5 / R);
		if (Now < It->second) continue;
		It->second = Now - std::log(1 - Roll() * 0.999) / R;
		const double A = TURN * Roll(), D = Reach(Name) * (0.35 + 0.65 * std::sqrt(Roll())), X = P.X + std::cos(A) * D, Z = P.Z + std::sin(A) * D;
		if (Sits(Name))
		{
			int32_t Same = 0;
			for (const Singer& S : Singers) Same += S.Name == Name ? 1 : 0;
			if (Same < (Name == "cricket" ? 5 : Name == "frog" ? 4 : 2)) Singers.push_back({Name, X, P.Y + Above(Name), Z, Now, Now + 40 + 80 * Roll()});
			continue;
		}
		const bool Alive = Name == "songbird" || Name == "woodpecker" || Name == "owl";
		if (Alive && (Quiet || Near(X, Z, 12))) continue;
		Out.push_back({Name, X, P.Y + Above(Name), Z});
	}
}

double Fireflies(const Place& P)
{
	return P.Indoors ? 0 : Hours(P.Hour, 20.5, 25.5, 0.8) * (1 - In(0.05, 0.25, P.Rain)) * (1 - In(0.4, 0.75, P.Wind)) * (1 - 0.95 * In(0.1, 0.5, P.Paved)) * std::max(In(0.05, 0.4, P.Trees), In(0.02, 0.15, P.Water));
}
double Butterflies(const Place& P)
{
	return P.Indoors ? 0 : Hours(P.Hour, 9, 17) * (1 - In(0.02, 0.15, P.Rain)) * (1 - In(0.35, 0.65, P.Wind)) * (1 - In(0.05, 0.4, P.Paved)) * (1 - 0.6 * In(0.4, 1.0, P.Trees)) * (1 - 0.8 * P.Fog);
}

Drift Wander(Mote Kind, int32_t I, double Cx, double Cz, double R, double Now)
{
	const uint32_t N = static_cast<uint32_t>(I), K = static_cast<uint32_t>(Kind) * 977 + 13;
	const double A = Hash01(N, K), B = Hash01(N, K + 1), C = Hash01(N, K + 2), D = Hash01(N, K + 3), T = Now * (0.7 + 0.6 * D) + C * 400;
	Drift Out;
	if (Kind == Mote::Fly)   // a cloud of them about a body
	{
		const auto At = [&](double Q) { return V3{R * (0.6 * std::sin(Q * 3.1 + A * 9) + 0.5 * std::sin(Q * 7.3 + B * 9)), R * (0.5 + 0.45 * std::sin(Q * 4.3 + C * 9)), R * (0.6 * std::cos(Q * 2.7 + B * 9) + 0.5 * std::sin(Q * 6.1 + D * 9))}; };
		const V3 P = At(T), Q = At(T + 0.02);
		return {Cx + P.X, 0.15 + P.Y, Cz + P.Z, std::atan2(Q.X - P.X, Q.Z - P.Z), 0};
	}
	// spots stay put in the world and the ones near you are shown, so they do not follow you about: a grid that wraps
	const double Span = R * 2, Hx = A * Span, Hz = B * Span;
	const double Px = Cx + (Hx - Cx) - Span * std::floor((Hx - Cx) / Span + 0.5), Pz = Cz + (Hz - Cz) - Span * std::floor((Hz - Cz) / Span + 0.5);
	const double Slow = Kind == Mote::Firefly ? 0.35 : 0.8, Wide = Kind == Mote::Firefly ? 1.6 : 2.4;
	const auto At = [&](double Q) { return V3{Wide * (std::sin(Q * Slow + A * 9) + 0.4 * std::sin(Q * Slow * 2.7 + B * 9)), 0, Wide * (std::cos(Q * Slow * 0.8 + B * 9) + 0.4 * std::sin(Q * Slow * 2.3 + C * 9))}; };
	const V3 P = At(T), Q = At(T + 0.05);
	Out.X = Px + P.X; Out.Z = Pz + P.Z;
	Out.Yaw = std::atan2(Q.X - P.X, Q.Z - P.Z);
	if (Kind == Mote::Firefly)
	{
		Out.Up = 0.5 + 1.1 * C + 0.35 * std::sin(T * 0.6);
		const double Beat = T * 0.33 - std::floor(T * 0.33);   // a slow swell of light, then dark
		Out.Beat = Beat < 0.35 ? std::sin(Beat / 0.35 * 3.14159) : 0;
	}
	else
	{
		Out.Up = 0.45 + 0.7 * C + 0.18 * std::sin(T * 5.3) + 0.2 * std::sin(T * 1.7);
		Out.Beat = 0.25 + 0.95 * std::fabs(std::sin(T * 11));
	}
	return Out;
}
}
