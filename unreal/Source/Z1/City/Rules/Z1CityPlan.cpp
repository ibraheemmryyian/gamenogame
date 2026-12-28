#include "Z1CityPlan.h"
#include <algorithm>
#include <iterator>

namespace z1::city
{
namespace
{
	const Rgb Bricks[] = {{0.205f, 0.072f, 0.042f}, {0.150f, 0.058f, 0.040f}, {0.260f, 0.120f, 0.066f}, {0.235f, 0.165f, 0.105f}, {0.115f, 0.052f, 0.042f}};
	const Rgb Stones[] = {{0.300f, 0.270f, 0.215f}, {0.230f, 0.225f, 0.210f}, {0.340f, 0.300f, 0.235f}, {0.170f, 0.165f, 0.160f}};
	const Rgb Stuccos[] = {{0.360f, 0.315f, 0.230f}, {0.300f, 0.300f, 0.275f}, {0.330f, 0.245f, 0.170f}, {0.200f, 0.250f, 0.240f}, {0.390f, 0.360f, 0.310f}};
	const Rgb Frames[] = {{0.050f, 0.055f, 0.050f}, {0.028f, 0.040f, 0.034f}, {0.330f, 0.310f, 0.270f}, {0.110f, 0.048f, 0.034f}, {0.045f, 0.060f, 0.080f}};
	const Rgb Accents[] = {{0.150f, 0.020f, 0.016f}, {0.018f, 0.062f, 0.045f}, {0.022f, 0.040f, 0.090f}, {0.200f, 0.120f, 0.030f}, {0.050f, 0.050f, 0.055f}, {0.110f, 0.040f, 0.090f}};
	const char* const FoodShops[] = {"CORNER MARKET", "DELI", "GROCERY", "BAKERY", "SUNRISE DINER", "LIQUOR", "PIZZA", "BUTCHER", "24 HOUR MARKET", "FRUIT & VEG", "NOODLE HOUSE", "COFFEE"};
	const char* const ToolShops[] = {"HARDWARE", "CITY TOOL", "PAINT & TOOLS", "LUMBER & NAILS", "LOCKSMITH", "AUTO PARTS"};

	template <size_t N> const Rgb& Pick(const Rgb (&List)[N], uint32_t H) { return List[H % N]; }
}

Frame Plan::Side(int32_t Side) const
{
	switch (Side)
	{
	case 0: return {static_cast<double>(W), 0, 0, -1, 0, 0, -1};
	case 1: return {static_cast<double>(W), 0, static_cast<double>(D), 0, -1, 1, 0};
	case 2: return {0, 0, static_cast<double>(D), 1, 0, 0, 1};
	default: return {0, 0, 0, 0, 1, -1, 0};
	}
}

void Plan::Cell(int32_t Side, int32_t S, int32_t& X, int32_t& Z) const
{
	switch (Side)
	{
	case 0: X = W - 1 - S; Z = 0; break;
	case 1: X = W - 1; Z = D - 1 - S; break;
	case 2: X = S; Z = D - 1; break;
	default: X = 0; Z = S; break;
	}
}

bool Draws(const std::string& Type)
{
	for (const char* T : {"hospital", "apartment", "office", "tower", "highrise", "store", "hardware", "police", "warehouse"})
	{
		if (Type == T) return true;
	}
	return false;
}

static Style Dress(const Plan& P)
{
	Style L;
	const uint32_t H = Hash(P.Seed, 11), H2 = Hash(P.Seed, 12), H3 = Hash(P.Seed, 13);
	L.Frame = Pick(Frames, H >> 4);
	L.Accent = Pick(Accents, static_cast<uint32_t>(P.Id) * 2u + (H >> 8 & 1u));  // neighbours differ
	L.Trim = {Skin::Stone, Pick(Stones, H >> 12)};
	L.Base = {Skin::Stone, Pick(Stones, H >> 16)};
	if (P.Type == "apartment")
	{
		L.Wall = {Skin::Brick, Pick(Bricks, H2)};
		L.Cornice = L.Belt = L.Lintels = L.Sash = true;
		L.Parapet = 0.7 + 0.1 * (H3 % 5);
	}
	else if (P.Type == "store" || P.Type == "hardware")
	{
		L.How = Facade::Shop;
		L.Wall = H3 % 3 == 0 ? Finish{Skin::Stucco, Pick(Stuccos, H2)} : Finish{Skin::Brick, Pick(Bricks, H2)};
		L.Cornice = L.Lintels = true;
		L.Parapet = 1.1 + 0.1 * (H3 >> 4 & 3);
		L.Sign = P.Type == "store" ? FoodShops[H2 % std::size(FoodShops)] : ToolShops[H2 % std::size(ToolShops)];
	}
	else if (P.Type == "office")
	{
		L.Wall = {Skin::Concrete, Pick(Stones, H2)};
		L.Piers = 4;
		L.Belt = true;
		L.Parapet = 1.0;
	}
	else if (P.Type == "police")
	{
		L.Wall = {Skin::Brick, Bricks[1]};
		L.Trim = L.Base = {Skin::Stone, Stones[2]};
		L.StoneFloors = 1;
		L.Cornice = L.Belt = L.Lintels = true;
		L.Frame = Frames[0];
		L.Accent = Accents[2];
		L.Parapet = 1.0;
		L.Sign = "POLICE";
	}
	else if (P.Type == "hospital")
	{
		L.How = Facade::Bands;
		L.Wall = {Skin::Stucco, {0.410f, 0.400f, 0.360f}};
		L.Trim = {Skin::Concrete, Stones[1]};
		L.Accent = {0.260f, 0.018f, 0.014f};
		L.StoneFloors = 1;
		L.Parapet = 1.2;
		L.Sign = "HOSPITAL";
	}
	else if (P.Type == "warehouse")
	{
		L.How = Facade::Shed;
		L.Wall = {Skin::Ribbed, H2 % 2 ? Rgb{0.150f, 0.180f, 0.180f} : Rgb{0.200f, 0.130f, 0.080f}};
		L.Base = {Skin::Brick, Pick(Bricks, H2 >> 3)};
		L.Pitch = 0.2;
		L.Parapet = 0.0;
	}
	else if (P.Type == "highrise")
	{
		L.How = Facade::Grid;
		L.Wall = H2 % 3 == 0 ? Finish{Skin::Brick, Pick(Bricks, H2 >> 4)} : H2 % 3 == 1 ? Finish{Skin::Stucco, Pick(Stuccos, H2 >> 4)} : Finish{Skin::Concrete, Pick(Stones, H2 >> 4)};
		L.Piers = 3 + static_cast<int32_t>(H3 % 2);
		L.StoneFloors = 2;
		L.Belt = true;
		L.Parapet = 1.1;
	}
	else  // tower
	{
		const uint32_t Kind = H2 % 5;
		L.How = Kind < 3 ? Facade::Curtain : Kind == 3 ? Facade::Bands : Facade::Grid;
		const Rgb Tinted[] = {{0.018f, 0.030f, 0.038f}, {0.035f, 0.030f, 0.022f}, {0.016f, 0.034f, 0.030f}, {0.040f, 0.046f, 0.052f}};
		L.Wall = L.How == Facade::Curtain ? Finish{Skin::Spandrel, Tinted[H3 % 4]} : Finish{L.How == Facade::Bands ? Skin::Concrete : Skin::Stone, Pick(Stones, H3)};
		L.Frame = H3 >> 5 & 1 ? Rgb{0.120f, 0.125f, 0.130f} : Rgb{0.030f, 0.030f, 0.032f};
		L.Trim = {Skin::Metal, L.Frame};
		L.StoneFloors = 2;
		L.Piers = L.How == Facade::Grid ? 2 : 0;
		L.Parapet = 1.4;
	}
	if (L.How == Facade::Curtain) L.Glass = 0.03;
	return L;
}

Plan Survey(const World& Map, const Building& B)
{
	Plan P;
	P.Id = B.Id; P.W = B.W; P.D = B.D; P.Floors = B.Floors; P.Face = B.Face; P.Seed = B.Seed; P.Type = B.Type;
	P.X0 = B.Cx - MAP_HALF; P.Z0 = B.Cz - MAP_HALF; P.BaseY = B.BaseY;
	for (int32_t Side = 0; Side < 4; ++Side)
	{
		const int32_t N = P.Len(Side);
		P.Kinds[Side].resize(static_cast<size_t>(N) * B.Floors);
		for (int32_t F = 0; F < B.Floors; ++F)
		{
			for (int32_t S = 0; S < N; ++S)
			{
				int32_t X, Z;
				P.Cell(Side, S, X, Z);
				P.Kinds[Side][F * N + S] = Map.EdgeKind(Map.BNode(B, F, X, Z), Side);
			}
		}
		const Frame Fr = P.Side(Side);
		for (int32_t S = 0; S < N; ++S)
		{
			const V3 At = Fr.At(S + 0.5, 0, 0.45);
			P.Ground[Side].push_back(static_cast<float>(Map.HeightAt(P.X0 + At.X, P.Z0 + At.Z) - B.BaseY));
		}
		for (int32_t S = 0; S <= N; S += 2)
		{
			const V3 At = Fr.At(S, 0, 0.5);
			P.Drop = std::max(P.Drop, B.BaseY - Map.HeightAt(P.X0 + At.X, P.Z0 + At.Z) + 0.1);
		}
	}
	P.Look = Dress(P);
	return P;
}
}
