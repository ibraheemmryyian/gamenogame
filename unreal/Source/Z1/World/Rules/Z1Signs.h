// Finger posts that lead to the places out in the country. Worked out from the road lines alone: at each junction,
// one arm per way out, naming what lies that way by road and how far. Look only: nothing collides with a post.
// Plain C++.
#pragma once
#include "Z1Roads.h"
#include <string>
#include <vector>

namespace z1::signs
{
struct Place
{
	std::string Name;
	double X = 0, Z = 0;  // game space
	double R = 0;         // half the side of its ground: no sign for it once you are there
};
/** one arm: the unit way it points, and what it says */
struct Arm
{
	double Dx = 0, Dz = 0;
	std::vector<std::string> Lines;  // "Millbrook 240 m", nearest first
};
struct Post
{
	double X = 0, Z = 0;
	std::vector<Arm> Arms;
};

/** no post stands inside the box Skip (x0, z0, x1, z1): the city has no room and its own streets are not for finding places */
std::vector<Post> Build(const std::vector<roads::Line>& Roads, const std::vector<Place>& Places, const double (&Skip)[4]);

/** "240 m" or "1.3 km" */
std::string Distance(double Metres);
}
