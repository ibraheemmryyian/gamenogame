#include "Z1HudExtras.h"
#include "Z1HudLogic.h"

#include <algorithm>
#include <cctype>

namespace z1::hud
{
namespace
{
	std::string Lower(std::string S)
	{
		for (char& C : S) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
		return S;
	}
	bool Begins(const std::string& S, const char* With) { return S.rfind(With, 0) == 0; }
}

PromptParts SplitPrompt(const std::string& Line)
{
	if (Begins(Line, "E: ")) return {true, Line.substr(3)};
	// these folders name the act without the key; anything else is advice, not a press
	for (const char* Act : {"Open the door", "Close the door", "Talk to ", "Pry open"})
		if (Begins(Line, Act)) return {true, Line};
	return {false, Line};
}

std::string UseLabel(const std::string& Kind, const std::string& Name)
{
	const char* Doing = Kind == "food" ? "Eating " : (Kind == "drink" ? "Drinking " : "Using ");
	return Doing + Lower(Name);
}

bool StartsUse(const std::string& Sound, const std::string& Kind)
{
	if (Sound == "eat") return Kind == "food";
	if (Sound == "drink") return Kind == "drink";
	return Sound == "bandage" && (Kind == "med" || Kind == "repair" || Kind == "note");
}

float TagAlpha(float Distance) { return std::clamp(1.4f - Distance / 40.f, 0.25f, 1.f); }

std::string WakeLabel(const std::string& Name, double Distance, double BearingDegrees)
{
	std::string Out = Lower(Name);
	if (Distance > 12) Out += ", " + Roughly(Distance) + " " + CompassName(BearingDegrees);
	return Out;
}
}
