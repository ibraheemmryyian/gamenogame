#include "Z1Prefs.h"
#include "Z1HudData.gen.h"

namespace z1::settings
{
namespace detail
{
	const std::map<std::string, Value>& Defaults()
	{
		static const std::map<std::string, Value> D = {
			{"name", ""}, {"sens", 1.0}, {"fov", 70.0}, {"volume", 0.8}, {"music", 0.8}, {"invert", 0.0}, {"quality", "high"}, {"view", "third"},
			{"window", "fullscreen"}, {"vsync", 1.0}, {"fps_cap", 0.0}, {"render_scale", 0.67}, {"msaa", 2.0}, {"fxaa", 1.0}, {"shadows", "medium"},
			{"ssao", 1.0}, {"glow", 1.0}, {"motion_blur", 1.0}, {"view_distance", 1.0}, {"brightness", 1.0},
			{"head_bob", 1.0}, {"shoulder", "right"}, {"aim_sens", 0.7},
			{"sfx", 1.0}, {"ambience", 1.0}, {"ui_volume", 0.5}, {"mute_unfocused", 1.0},
			{"toggle_crouch", 1.0}, {"toggle_aim", 0.0},
		};
		return D;
	}

	std::map<std::string, Value> Preset(const std::string& Quality)
	{
		if (Quality == "low") return {{"render_scale", 0.5}, {"msaa", 0.0}, {"fxaa", 1.0}, {"shadows", "low"}, {"ssao", 0.0}, {"glow", 0.0}, {"motion_blur", 0.0}, {"view_distance", 0.5}};
		if (Quality == "medium") return {{"render_scale", 0.59}, {"msaa", 2.0}, {"fxaa", 1.0}, {"shadows", "low"}, {"ssao", 1.0}, {"glow", 1.0}, {"view_distance", 0.75}};
		if (Quality == "high") return {{"render_scale", 0.67}, {"msaa", 2.0}, {"fxaa", 1.0}, {"shadows", "medium"}, {"ssao", 1.0}, {"glow", 1.0}, {"view_distance", 1.0}};
		return {};
	}
}

const Value& Default(const std::string& Key)
{
	static const Value None;
	const auto Found = detail::Defaults().find(Key);
	return Found == detail::Defaults().end() ? None : Found->second;
}

Store::Store() { ResetAll(); }

void Store::ResetAll() { Values = detail::Defaults(); Binds.clear(); }

const Value& Store::Get(const std::string& Key) const
{
	const auto Found = Values.find(Key);
	return Found == Values.end() ? Default(Key) : Found->second;
}

std::vector<std::string> Store::Set(const std::string& Key, const Value& V)
{
	const auto Found = Values.find(Key);
	if (Found == Values.end() || Found->second.IsText != V.IsText || Found->second == V) return {};
	Found->second = V;
	std::vector<std::string> ChangedKeys;
	if (Key == "quality")
	{
		for (const auto& Part : detail::Preset(V.Text))
		{
			Values[Part.first] = Part.second;
			ChangedKeys.push_back(Part.first);
		}
	}
	ChangedKeys.push_back(Key);
	return ChangedKeys;
}

std::string Store::KeyFor(const std::string& Action) const
{
	const auto Found = Binds.find(Action);
	if (Found != Binds.end()) return Found->second;
	for (const data::KeyRow& Row : data::Keys) if (Action == Row.Action) return Row.Code;
	return {};
}

std::string Store::Rebind(const std::string& Action, const std::string& Code)
{
	std::string Lost;
	for (const data::KeyRow& Row : data::Keys)
	{
		if (Action != Row.Action && KeyFor(Row.Action) == Code)
		{
			Lost = Row.Action;
			Binds[Lost] = "";
		}
	}
	Binds[Action] = Code;
	return Lost;
}
}
