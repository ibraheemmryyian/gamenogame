#include "Z1Events.h"

#include <algorithm>
#include <cmath>

namespace z1::events
{
bool LegPos(const std::vector<Leg>& Legs, double At, Spot& Out)
{
	double T = std::max(0.0, At);
	for (size_t I = 0; I < Legs.size(); ++I)
	{
		const Leg& L = Legs[I];
		const bool Last = I + 1 == Legs.size();
		if (T <= L.Dur || Last)
		{
			const double K = L.Dur > 0 ? std::min(1.0, T / L.Dur) : 1.0;
			Out.X = L.X0 + (L.X1 - L.X0) * K;
			Out.Z = L.Z0 + (L.Z1 - L.Z0) * K;
			Out.Yaw = std::atan2(L.X1 - L.X0, L.Z1 - L.Z0);
			Out.Leg = static_cast<int>(I);
			Out.Done = T >= L.Dur && Last;
			return true;
		}
		T -= L.Dur;
	}
	return false;
}

double PrySeconds(const std::string& Kind) { return Kind == "drop" ? 6.0 : (Kind == "stash" ? 8.0 : 0.0); }

News Store::Set(Event E, double Now, bool Quiet)
{
	E.Recv = Now;
	const auto Old = All.find(E.Id);
	const bool Had = Old != All.end();
	News N;
	if (!Quiet && !(Had && Old->second.Text == E.Text))
	{
		const std::string& S = E.Text;
		const bool Bad = S.find("went down") != std::string::npos || S.find("siren") != std::string::npos
			|| S.find("broke the ceasefire") != std::string::npos;
		N.Say = true;
		N.Toll = !Had;
		N.Tone = Bad ? "bad" : (Had ? "" : "warn");
	}
	const int Id = E.Id;
	All[Id] = std::move(E);
	return N;
}

void Store::Welcome(const std::vector<Event>& List, double Now)
{
	All.clear();
	for (const Event& E : List) Set(E, Now, true);
}

const Event* Store::Find(int Id) const
{
	const auto Found = All.find(Id);
	return Found == All.end() ? nullptr : &Found->second;
}

bool Store::Heli(const Event& E, double Now, Spot& Out) const
{
	if (E.Legs.empty()) return false;
	const double At = E.At + (Now - E.Recv);
	Spot Q;
	if (At < 0 || !LegPos(E.Legs, At, Q) || (Q.Done && !E.Crash)) return false;
	Out = Q;
	return true;
}

std::vector<Mark> Store::Marks(double Now) const
{
	std::vector<Mark> Out;
	for (const auto& Pair : All)
	{
		const Event& E = Pair.second;
		const std::string Key = std::to_string(E.Id);
		if (E.Kind == "drop")
		{
			if (!E.Open) Out.push_back({Key, E.Phase == "down" ? (E.Crash ? "Wreck" : "Crate") : "Supply drop", E.X, E.Z, E.R, 0, true, false});
			Spot Q;
			if (E.Phase != "down" && Heli(E, Now, Q)) Out.push_back({"h" + Key, "Helicopter", Q.X, Q.Z, 0, 0, true, true});
		}
		else if (E.Kind == "herd") Out.push_back({Key, "Herd", E.X, E.Z, E.R, HerdShow, true, false});
		else if (E.Kind == "truce") Out.push_back({Key, "Ceasefire", E.X, E.Z, E.R, 0, false, false});
		else if (E.Kind == "stash" && !E.Open) Out.push_back({Key, "Lockbox, floor " + std::to_string(E.Floor), E.X, E.Z, 0, 0, false, false});
	}
	return Out;
}

Target Store::Reach(double Px, double Py, double Pz, double CamX, double CamZ, double DirX, double DirZ) const
{
	Target Best;
	double Nearest = PryReach;
	for (const auto& Pair : All)
	{
		const Event& E = Pair.second;
		if (PrySeconds(E.Kind) <= 0 || E.Open || (E.Kind == "drop" && E.Phase != "down")) continue;
		const double D = std::hypot(E.X - Px, E.Z - Pz);
		if (D > Nearest || std::fabs(E.Y - Py) > 1.8) continue;
		const double Dx = E.X - CamX, Dz = E.Z - CamZ;
		double L = std::hypot(Dx, Dz);
		if (L == 0) L = 1;
		if ((Dx * DirX + Dz * DirZ) / L < 0.35 && D > 1) continue;
		Nearest = D;
		Best = {true, E.Id, E.Kind, E.Kind == "stash" ? "Lockbox" : (E.Crash ? "Crate in the wreck" : "Supply crate")};
	}
	return Best;
}

void Follow(Flight& F, const Event& E, double Now)
{
	if (E.Kind != "drop") return;
	if (!E.Legs.empty()) { F.Legs = E.Legs; F.At = E.At; F.LegTime = Now; }
	else if (E.Crash && F.Legs.empty() && (E.Phase == "down" || E.Phase == "open"))
	{
		F.Legs = {{E.X - 1, E.Z, E.X, E.Z, 1}};
		F.At = 30;
		F.LegTime = Now;
	}
}

Pose Fly(const Flight& F, double Now, bool Crash)
{
	constexpr double Cruise = 55, Low = 28, Dive = 7;
	Pose P;
	const double At = F.At + (Now - F.LegTime);
	Spot Q;
	if (F.Flown) { P.Gone = true; return P; }
	if (At < 0 || !LegPos(F.Legs, At, Q)) return P;
	if (Q.Done && !Crash) { P.Gone = true; return P; }
	const double Left = F.Legs.front().Dur - At;
	P.Visible = true;
	P.X = Q.X; P.Z = Q.Z; P.Yaw = Q.Yaw; P.Alt = Cruise; P.Pitch = 0.07;
	if (!Crash)
	{
		const double Near = std::fabs(Left) / 9;
		P.Alt = Low + (Cruise - Low) * std::min(1.0, Near * Near);
		if (Left > 0 && Left < 9) P.Pitch = 0.16;
	}
	else if (Left < Dive)
	{
		const double K = std::max(0.0, Left) / Dive;
		P.Alt = 2.2 + (Cruise - 2.2) * K * K;
		P.Pitch = 0.35 * (1 - K);
		P.Roll = 1.1 * (1 - K);
	}
	if (Crash && Left <= 0) { P.Alt = 0.4; P.Pitch = 0.3; P.Roll = 1.25; P.Wrecked = true; }
	return P;
}

void Pry::Start(int NewId, const std::string& Kind, double Seconds)
{
	Id = NewId;
	Label = Kind == "stash" ? "Forcing the lockbox" : "Prying the crate open";
	Dur = Seconds > 0 ? Seconds : (PrySeconds(Kind) > 0 ? PrySeconds(Kind) : 6.0);
	T = 0;
}

bool Pry::Step(double Dt, double Speed)
{
	if (!Active()) return false;
	T += Dt;
	if (T >= Dur || (Speed > 2.2 && T > 0.15)) Stop();
	return Active();
}
}
