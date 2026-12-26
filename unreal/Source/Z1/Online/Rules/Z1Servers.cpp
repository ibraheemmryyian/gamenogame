#include "Z1Servers.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace z1::servers
{
namespace
{
std::string Lower(std::string S)
{
	for (char& C : S) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
	return S;
}
bool Digits(const std::string& S)
{
	return !S.empty() && std::all_of(S.begin(), S.end(), [](char C) { return C >= '0' && C <= '9'; });
}
// at most Max bytes, never half a UTF-8 character
std::string Cut(const std::string& S, size_t Max)
{
	if (S.size() <= Max) return S;
	size_t N = Max;
	while (N > 0 && (static_cast<unsigned char>(S[N]) & 0xC0) == 0x80) --N;
	return S.substr(0, N);
}
}

Address ParseAddress(const std::string& Text)
{
	size_t A = 0, B = Text.size();
	while (A < B && std::isspace(static_cast<unsigned char>(Text[A]))) ++A;
	while (B > A && std::isspace(static_cast<unsigned char>(Text[B - 1]))) --B;
	std::string S = Text.substr(A, B - A);
	if (S.empty() || S.size() > 200) return {};
	for (const char C : S) if (std::isspace(static_cast<unsigned char>(C))) return {};

	bool Secure = false;
	const std::string Low = Lower(S);
	auto Starts = [&Low](const char* P) { return Low.rfind(P, 0) == 0; };
	if (Starts("ws://")) S = S.substr(5);
	else if (Starts("wss://")) { S = S.substr(6); Secure = true; }
	else if (Starts("http://")) S = S.substr(7);
	else if (Starts("https://")) { S = S.substr(8); Secure = true; }
	else if (S.find("://") != std::string::npos) return {};

	const std::string Host = Lower(S.substr(0, S.find_first_of("/?#")));
	if (Host.empty()) return {};
	std::string Name = Host, Port;
	if (Host[0] == '[')
	{
		const size_t End = Host.find(']');
		if (End == std::string::npos || End < 2) return {};
		Name = Host.substr(0, End + 1);
		const std::string After = Host.substr(End + 1);
		if (!After.empty())
		{
			if (After[0] != ':') return {};
			Port = After.substr(1);
		}
		for (size_t I = 1; I < End; ++I)
		{
			const char C = Host[I];
			if (!std::isxdigit(static_cast<unsigned char>(C)) && C != ':' && C != '.') return {};
		}
	}
	else
	{
		const size_t Colon = Host.find(':');
		if (Colon != std::string::npos)
		{
			Name = Host.substr(0, Colon);
			Port = Host.substr(Colon + 1);
		}
		if (Name.empty()) return {};
		for (const char C : Name) if (!std::isalnum(static_cast<unsigned char>(C)) && C != '.' && C != '-' && C != '_') return {};
	}
	std::string Kept;
	if (!Port.empty())
	{
		if (!Digits(Port) || Port.size() > 5) return {};
		const int N = std::atoi(Port.c_str());
		if (N > 65535) return {};
		if (N != (Secure ? 443 : 80)) Kept = ":" + std::to_string(N);
	}
	const std::string Full = Name + Kept;
	return {true, (Secure ? "https://" : "http://") + Full, Full, (Secure ? "wss://" : "ws://") + Full + "/ws"};
}

bool Favourites::Has(const std::string& Origin) const
{
	return std::any_of(List.begin(), List.end(), [&Origin](const Saved& F) { return F.Origin == Origin; });
}

bool Favourites::Add(const std::string& Origin, const std::string& Name)
{
	if (!ParseAddress(Origin).Ok || Has(Origin)) return false;
	List.insert(List.begin(), {Origin, Cut(Name, 40)});
	if (List.size() > MaxSaved) List.resize(MaxSaved);
	return true;
}

void Favourites::Remove(const std::string& Origin)
{
	List.erase(std::remove_if(List.begin(), List.end(), [&Origin](const Saved& F) { return F.Origin == Origin; }), List.end());
}

bool Favourites::Rename(const std::string& Origin, const std::string& Name)
{
	for (Saved& F : List)
	{
		if (F.Origin != Origin || Name.empty() || F.Name == Cut(Name, 40)) continue;
		F.Name = Cut(Name, 40);
		return true;
	}
	return false;
}

std::string Favourites::Write() const
{
	std::string Out;
	for (const Saved& F : List)
	{
		std::string Name = F.Name;
		for (char& C : Name) if (C == '\t' || C == '\n' || C == '\r') C = ' ';
		Out += F.Origin + "\t" + Name + "\n";
	}
	return Out;
}

void Favourites::Read(const std::string& Text)
{
	List.clear();
	size_t At = 0;
	while (At < Text.size() && List.size() < MaxSaved)
	{
		size_t End = Text.find('\n', At);
		if (End == std::string::npos) End = Text.size();
		std::string Line = Text.substr(At, End - At);
		At = End + 1;
		if (!Line.empty() && Line.back() == '\r') Line.pop_back();
		const size_t Tab = Line.find('\t');
		const std::string Origin = Line.substr(0, Tab);
		if (!ParseAddress(Origin).Ok || Has(Origin)) continue;
		List.push_back({Origin, Tab == std::string::npos ? std::string() : Cut(Line.substr(Tab + 1), 40)});
	}
}

std::string PlayersText(const Info& I)
{
	return I.MaxPlayers ? std::to_string(I.Players) + " / " + std::to_string(I.MaxPlayers) : std::to_string(I.Players) + " playing";
}

std::string Facts(const Info* I)
{
	if (!I) return "Checking";
	if (!I->Ok) return "Not answering (" + I->Why + ")";
	std::string Out = PlayersText(*I);
	if (I->Ms >= 0) Out += "   " + std::to_string(I->Ms) + " ms";
	if (I->Locked) Out += "   password";
	return Out;
}
}
