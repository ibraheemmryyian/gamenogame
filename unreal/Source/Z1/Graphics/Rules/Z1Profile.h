// What each part of the picture costs on the player's own machine. z1.Profile switches one thing off at a time, times
// the frames with and without it, and writes the difference down. This file is the order of it and the arithmetic;
// plain C++.
#pragma once
#include <string>
#include <vector>

namespace z1::profile
{
struct Step
{
	std::string Name;
	std::string Off;   // console command that switches the thing off
	std::string Back;  // and the one that puts it back
};

/** the first and last are "everything on", to show how much the measurement wandered */
std::vector<Step> Steps(double Scale);

constexpr double SETTLE = 1.5;   // seconds after a switch before frames are counted
constexpr double MEASURE = 3.0;  // seconds of frames for each

class Run
{
public:
	/** Scale: the screen percentage in force, to put back afterwards */
	void Start(double Scale, std::vector<std::string>& Commands);
	bool Running() const { return At >= 0; }
	/** one frame of this many seconds; adds the console commands to run now. True on the frame it finishes. */
	bool Tick(double Seconds, std::vector<std::string>& Commands);
	/** stops early and puts back whatever is switched off */
	void Stop(std::vector<std::string>& Commands);
	const std::string& Now() const;
	/** one line for each thing: milliseconds a frame it costs */
	std::string Report() const;

private:
	std::vector<Step> List;
	std::vector<double> Frames;  // seconds, of the step being measured
	std::vector<double> Typical; // milliseconds, of each step done
	double Waited = 0.0, Counted = 0.0;
	int At = -1;
};
}
