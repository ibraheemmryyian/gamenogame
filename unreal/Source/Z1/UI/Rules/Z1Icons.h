// Belt pictures as a few thick strokes in a unit square (x right, y down), so the HUD needs no textures.
#pragma once

#include <string>
#include <vector>

namespace z1::hud
{
struct Stroke { float X0, Y0, X1, Y1, Width; };     // Width is a share of the square too
// a picture for any item: by name where one is worth it, else by kind; never empty
std::vector<Stroke> Icon(const std::string& Id, const std::string& Kind);
}
