// Interface logic as plain C++: bearings, the loudness scale, wording, inventory moves, vitals.
// Port of godot/ui/logic.gd, itself client/src/ui/logic.js, and tested against the same cases.
#pragma once

#include "Z1HudData.gen.h"

#include <optional>
#include <string>
#include <vector>

namespace z1::hud
{
constexpr float StripMax = 450.f;

const data::ItemRow* FindItem(const std::string& Id);
float NoiseRadius(const std::string& Kind, float Fallback = 10.f);
std::string SoundLabel(const std::string& Kind);

// compass bearing in degrees: 0 = north (-z), 90 = east (+x); Yaw in the server's radians
double Bearing(double Yaw);
double BearingTo(double X0, double Z0, double X1, double Z1);
double Turn(double A, double B);                 // signed B - A in (-180, 180]
std::string CompassName(double Degrees);
double StripPos(double Metres);                  // 0..1 along the loudness strip, square-root scale
std::string Roughly(double Metres);
std::string Clock(double Hour);

struct Threat { double Level = 0; int Index = 0; const char* Word = "Quiet"; };
Threat ThreatLevel(double AwakeNear, double AwakeFar, double Agitation);

struct Slot { std::string Id; int Count = 0; std::string Meta; bool Empty() const { return Id.empty(); } };
using Inventory = std::vector<Slot>;
double WeightOf(const Inventory& Inv);
// the server's `move` rules: merge equal stacks, else swap whole stacks. nullopt if illegal. Count < 0 = all.
std::optional<Inventory> MoveItem(const Inventory& Inv, int From, int To, int Count = -1);

struct You { double Hp = 100, Food = 100, Water = 100, Infection = 0, Bleed = 0, Weight = 0, Stamina = 100, Loudness = 0; };
struct Vital { std::string Id, Text, Help; double Value = -1; int Severity = 1; };   // Value < 0 = no bar
std::vector<Vital> Vitals(const You& Y);         // only problems, worst first

std::string PromptText(const std::string& Verb, const std::string& Name);
std::string KeyLabel(const std::string& Code);   // "KeyW" -> "W"
std::string DeathHeadline(double Days);
std::string DeathLine(const std::string& By, int Kills);
}
