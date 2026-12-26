// Every player setting, its default, and the picture presets, as plain C++.
// Port of the tables in godot/ui/game_settings.gd. Values are numbers or short words.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace z1::settings
{
struct Value
{
	bool IsText = false;
	double Number = 0;
	std::string Text;
	Value() = default;
	Value(double N) : Number(N) {}
	Value(const char* S) : IsText(true), Text(S) {}
	Value(std::string S) : IsText(true), Text(std::move(S)) {}
	bool operator==(const Value& O) const { return IsText == O.IsText && (IsText ? Text == O.Text : Number == O.Number); }
};

class Store
{
public:
	Store();
	void ResetAll();
	const Value& Get(const std::string& Key) const;
	double Number(const std::string& Key) const { return Get(Key).Number; }
	bool Flag(const std::string& Key) const { return Get(Key).Number != 0; }
	const std::string& Text(const std::string& Key) const { return Get(Key).Text; }
	// Returns the keys that changed (a picture preset changes several). Unknown keys and wrong types change nothing.
	std::vector<std::string> Set(const std::string& Key, const Value& V);
	const std::map<std::string, Value>& All() const { return Values; }

	// key bindings by action; codes are the web game's ("KeyW", "ShiftLeft"), "" = no key
	std::string KeyFor(const std::string& Action) const;
	// put an action on a key; whoever had it gives it up. Returns that action, or "".
	std::string Rebind(const std::string& Action, const std::string& Code);
	void ResetKeys() { Binds.clear(); }
	const std::map<std::string, std::string>& Changed() const { return Binds; }

private:
	std::map<std::string, Value> Values;
	std::map<std::string, std::string> Binds;
};

const Value& Default(const std::string& Key);
}
