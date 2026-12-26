#include "Z1HudLogic.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace z1::hud
{
namespace detail
{
	constexpr double Pi = 3.14159265358979323846;
	double PosMod(double A, double B) { const double M = std::fmod(A, B); return M < 0 ? M + B : M; }
	std::string Lower(std::string S) { for (char& C : S) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C))); return S; }
	bool Starts(const std::string& S, const std::string& Lead) { return S.rfind(Lead, 0) == 0; }
	std::string Plural(int N, const char* One) { return std::to_string(N) + " " + One + (N == 1 ? "" : "s"); }
}

const data::ItemRow* FindItem(const std::string& Id)
{
	for (const data::ItemRow& Row : data::Items) if (Id == Row.Id) return &Row;
	return nullptr;
}

float NoiseRadius(const std::string& Kind, float Fallback)
{
	for (const data::NoiseRow& Row : data::Noise) if (Kind == Row.Kind) return Row.Radius;
	return Fallback;
}

std::string SoundLabel(const std::string& Kind)
{
	for (const data::TextRow& Row : data::SoundLabels) if (Kind == Row.Key) return Row.Text;
	return {};
}

double Bearing(double Yaw) { return detail::PosMod(180.0 - Yaw * 180.0 / detail::Pi, 360.0); }
double BearingTo(double X0, double Z0, double X1, double Z1) { return Bearing(std::atan2(X1 - X0, Z1 - Z0)); }

double Turn(double A, double B)
{
	const double D = detail::PosMod(B - A + 540.0, 360.0) - 180.0;
	return std::fabs(D + 180.0) < 1e-9 ? 180.0 : D;
}

std::string CompassName(double Degrees)
{
	static const char* const Names[] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
	return Names[static_cast<int>(std::lround(detail::PosMod(Degrees, 360.0) / 45.0)) % 8];
}

double StripPos(double Metres) { return std::sqrt(std::clamp(Metres, 0.0, static_cast<double>(StripMax)) / StripMax); }

std::string Roughly(double Metres)
{
	if (Metres < 12) return "close";
	const double Step = Metres < 40 ? 5.0 : (Metres < 150 ? 10.0 : 50.0);
	return std::to_string(static_cast<int>(std::lround(Metres / Step) * static_cast<long>(Step))) + " m";
}

std::string Clock(double Hour)
{
	const int M = static_cast<int>(std::floor(detail::PosMod(Hour, 24.0) * 60.0 + 1e-6));
	char Buffer[16];
	std::snprintf(Buffer, sizeof Buffer, "%02d:%02d", M / 60, M % 60);
	return Buffer;
}

Threat ThreatLevel(double AwakeNear, double AwakeFar, double Agitation)
{
	const double V = std::min(1.0, AwakeNear / 14.0) + std::min(0.5, AwakeFar / 120.0) + Agitation * 0.7;
	static const char* const Words[] = {"Quiet", "Stirring", "Swarming"};
	const int I = V >= 0.75 ? 2 : (V >= 0.16 ? 1 : 0);
	return {std::min(1.0, V), I, Words[I]};
}

double WeightOf(const Inventory& Inv)
{
	double W = 0;
	for (const Slot& S : Inv)
	{
		if (S.Empty()) continue;
		const data::ItemRow* Item = FindItem(S.Id);
		if (Item) W += static_cast<double>(Item->Weight) * S.Count;
	}
	return W;
}

std::optional<Inventory> MoveItem(const Inventory& Inv, int From, int To, int Count)
{
	const int Size = static_cast<int>(Inv.size());
	if (From < 0 || From >= Size || To < 0 || To >= Size || From == To || Inv[From].Empty()) return std::nullopt;
	const Slot A = Inv[From], B = Inv[To];
	const int Cnt = Count < 0 ? A.Count : std::clamp(Count, 1, A.Count);
	Inventory Out = Inv;
	const data::ItemRow* Item = FindItem(A.Id);
	const int Max = Item ? Item->Stack : 1;
	if (B.Empty())
	{
		Out[To] = {A.Id, Cnt, A.Meta};
		if (Cnt == A.Count) Out[From] = Slot();
		else Out[From].Count = A.Count - Cnt;
		return Out;
	}
	if (B.Id == A.Id && Max > 1)
	{
		const int K = std::min(Cnt, Max - B.Count);
		if (K <= 0) return std::nullopt;
		Out[To].Count = B.Count + K;
		if (K == A.Count) Out[From] = Slot();
		else Out[From].Count = A.Count - K;
		return Out;
	}
	if (Cnt != A.Count) return std::nullopt;
	std::swap(Out[From], Out[To]);
	return Out;
}

std::vector<Vital> Vitals(const You& Y)
{
	std::vector<Vital> All;
	if (Y.Bleed > 0) All.push_back({"bleed", "Bleeding", "Bandage it", -1, 3});
	if (Y.Hp < 95) All.push_back({"hp", Y.Hp < 25 ? "Badly hurt" : (Y.Hp < 60 ? "Wounded" : "Bruised"), "", Y.Hp / 100.0, Y.Hp < 25 ? 3 : (Y.Hp < 60 ? 2 : 1)});
	if (Y.Infection > 0) All.push_back({"infection", Y.Infection > 60 ? "Fever" : "Infected", "Antibiotics", 1.0 - Y.Infection / 100.0, Y.Infection > 60 ? 3 : 2});
	if (Y.Water < 40) All.push_back({"water", Y.Water < 12 ? "Parched" : "Thirsty", "", Y.Water / 100.0, Y.Water < 12 ? 3 : 1});
	if (Y.Food < 35) All.push_back({"food", Y.Food < 10 ? "Starving" : "Hungry", "", Y.Food / 100.0, Y.Food < 10 ? 3 : 1});
	if (Y.Weight > data::MaxWeight) All.push_back({"weight", "Overloaded", "You are slower", -1, 2});
	std::stable_sort(All.begin(), All.end(), [](const Vital& L, const Vital& R) { return L.Severity > R.Severity; });
	return All;
}

std::string PromptText(const std::string& Verb, const std::string& Name)
{
	if (Verb.empty()) return Name;
	for (const char* Lead : {"Take", "Talk to", "Steal", "Search", "Feed", "Climb through"})
	{
		if (!detail::Starts(Verb, Lead)) continue;
		std::string N = Name;
		for (const char* Thing : {"Broken window", "Abandoned car", "Body"})
		{
			const std::string T = Thing;
			if (detail::Starts(N, T)) { N = "the " + detail::Lower(T) + N.substr(T.size()); break; }
		}
		return Verb + " " + N;
	}
	return Verb + " the " + detail::Lower(Name);
}

std::string KeyLabel(const std::string& Code)
{
	if (detail::Starts(Code, "Key")) return Code.substr(3);
	if (detail::Starts(Code, "Digit")) return Code.substr(5);
	if (Code == "ShiftLeft") return "Shift";
	if (Code == "Escape") return "Esc";
	return Code;
}

std::string DeathHeadline(double Days)
{
	int Whole = static_cast<int>(std::floor(Days));
	int Hours = static_cast<int>(std::lround((Days - Whole) * 24));
	std::string Lasted;
	if (Whole) Lasted = detail::Plural(Whole, "day") + (Hours ? " and " + detail::Plural(Hours, "hour") : "");
	else Lasted = Hours ? detail::Plural(Hours, "hour") : "less than an hour";
	return "You lasted " + Lasted;
}

std::string DeathLine(const std::string& By, int Kills)
{
	const std::string Count = Kills ? std::to_string(Kills) : "none";
	std::string Line = By.empty() ? "Nobody saw what happened." : "Killed by " + By + ".";
	Line += By == "the dead" ? " You put down " + Count + " of them first." : " You put down " + Count + " of the dead.";
	return Line;
}
}
