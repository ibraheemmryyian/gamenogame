// The small HUD answers around the prompt, name tags and the death screen, as plain C++.
// Wording follows client/src/main.js and ui/screens.js.
#pragma once

#include <string>

namespace z1::hud
{
// the folders' prompt line: whether it gets the E keycap, and the words without a typed "E: "
struct PromptParts { bool Cap = false; std::string Text; };
PromptParts SplitPrompt(const std::string& Line);

// what you are doing with a thing that takes a moment: "Eating canned beans"
std::string UseLabel(const std::string& Kind, const std::string& Name);

// which of your own noises means a use of this kind of item has started
bool StartsUse(const std::string& Sound, const std::string& Kind);

float TagAlpha(float Distance);                  // names fade with distance

// a bed on the death screen: "bedroll, 120 m north-east"; close by, just its name
std::string WakeLabel(const std::string& Name, double Distance, double BearingDegrees);
}
