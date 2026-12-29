#include "Z1Profile.h"
#include <algorithm>
#include <cstdio>

namespace z1::profile
{
namespace
{
	// the engine's show flags: 0 hides, 2 gives the say back to the game
	Step ShowFlagStep(const char* Name, const char* What)
	{
		return {Name, std::string("ShowFlag.") + What + " 0", std::string("ShowFlag.") + What + " 2"};
	}

	std::string ScaleCommand(double Percent)
	{
		char Text[64];
		std::snprintf(Text, sizeof(Text), "r.ScreenPercentage %.0f", Percent);
		return Text;
	}
}

std::vector<Step> Steps(double Scale)
{
	return {
		{"everything on", "", ""},
		ShowFlagStep("clouds", "Cloud"),
		ShowFlagStep("fog in the air", "VolumetricFog"),
		ShowFlagStep("sun and lamp shadows", "DynamicShadows"),
		ShowFlagStep("bounced light (Lumen)", "LumenGlobalIllumination"),
		ShowFlagStep("reflections", "LumenReflections"),
		ShowFlagStep("ambient occlusion", "AmbientOcclusion"),
		ShowFlagStep("bloom", "Bloom"),
		ShowFlagStep("motion blur", "MotionBlur"),
		ShowFlagStep("lamps and room lights", "PointLights"),
		ShowFlagStep("trees, plants and other copies", "InstancedStaticMeshes"),
		ShowFlagStep("people and zombies", "SkeletalMeshes"),
		ShowFlagStep("see-through things (rain, stars, glass)", "Translucency"),
		{"sharpness (drawn at half instead)", ScaleCommand(50.0), ScaleCommand(Scale)},
		{"everything on again", "", ""},
	};
}

void Run::Start(double Scale, std::vector<std::string>& Commands)
{
	Stop(Commands);
	List = Steps(Scale);
	Frames.clear();
	Typical.clear();
	Waited = Counted = 0.0;
	At = 0;
}

const std::string& Run::Now() const
{
	static const std::string None;
	return Running() ? List[static_cast<size_t>(At)].Name : None;
}

void Run::Stop(std::vector<std::string>& Commands)
{
	if (Running() && !List[static_cast<size_t>(At)].Back.empty()) Commands.push_back(List[static_cast<size_t>(At)].Back);
	At = -1;
}

bool Run::Tick(double Seconds, std::vector<std::string>& Commands)
{
	if (!Running()) return false;
	if (Waited < SETTLE)
	{
		Waited += Seconds;
		return false;
	}
	Frames.push_back(Seconds);
	Counted += Seconds;
	if (Counted < MEASURE) return false;

	// the middle frame, so a hitch does not count
	std::sort(Frames.begin(), Frames.end());
	Typical.push_back(Frames[Frames.size() / 2] * 1000.0);
	Frames.clear();
	Waited = Counted = 0.0;
	if (!List[static_cast<size_t>(At)].Back.empty()) Commands.push_back(List[static_cast<size_t>(At)].Back);
	if (++At >= static_cast<int>(List.size()))
	{
		At = -1;
		return true;
	}
	if (!List[static_cast<size_t>(At)].Off.empty()) Commands.push_back(List[static_cast<size_t>(At)].Off);
	return false;
}

std::string Run::Report() const
{
	if (Typical.size() < 2 || Typical.size() != List.size()) return "not finished\n";
	const double First = Typical.front(), Last = Typical.back();
	const double All = (First + Last) * 0.5;
	char Line[160];
	std::snprintf(Line, sizeof(Line), "whole frame %.1f ms (%.0f fps); 16.7 ms is 60 fps; measured twice %.1f and %.1f\n",
		All, All > 0.0 ? 1000.0 / All : 0.0, First, Last);
	std::string Text = Line;
	for (size_t I = 1; I + 1 < List.size(); ++I)
	{
		std::snprintf(Line, sizeof(Line), "  %-40s %5.1f ms\n", List[I].Name.c_str(), std::max(0.0, All - Typical[I]));
		Text += Line;
	}
	return Text;
}
}
