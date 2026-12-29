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
	const Rgb Pastels[] = {{0.330f, 0.205f, 0.130f}, {0.225f, 0.270f, 0.215f}, {0.360f, 0.290f, 0.150f}, {0.180f, 0.235f, 0.285f}, {0.350f, 0.320f, 0.260f}, {0.300f, 0.150f, 0.120f}};
	const Rgb Sidings[] = {{0.400f, 0.385f, 0.340f}, {0.185f, 0.235f, 0.250f}, {0.330f, 0.290f, 0.185f}, {0.170f, 0.205f, 0.150f}, {0.240f, 0.095f, 0.065f}, {0.280f, 0.275f, 0.265f}};
	const Rgb Slates[] = {{0.060f, 0.062f, 0.068f}, {0.085f, 0.060f, 0.048f}, {0.055f, 0.068f, 0.058f}, {0.095f, 0.090f, 0.085f}};
	const char* const FoodShops[] = {"BUTCHER", "CORNER MARKET", "SUNRISE DINER", "BAKERY", "FRUIT & VEG", "PIZZA", "LIQUOR", "NOODLE HOUSE", "DELI", "24 HOUR MARKET", "COFFEE", "GROCERY",
		"SEAFOOD", "DONUTS", "CHICKEN SHACK", "TEA ROOM", "KEBAB HOUSE", "ICE CREAM", "MINI MART", "TAQUERIA", "CHEESE & WINE", "CANDY", "SOUP KITCHEN", "PANTRY", "THE BLUE PLATE", "BURGERS", "SPICE SHOP", "FROZEN FOODS"};
	const char* const ToolShops[] = {"HARDWARE", "LOCKSMITH", "PAINT & TOOLS", "AUTO PARTS", "CITY TOOL", "PLUMBING SUPPLY", "LUMBER & NAILS", "BIKE REPAIR", "ELECTRICAL", "FIX IT SHOP", "HOME & GARDEN", "TOOL HIRE"};
	const char* const Pumps[] = {"ROUTE 9 FUEL", "NORTH FUEL", "GAS & GO", "LAST STOP FUEL"};

	template <size_t N> const Rgb& Pick(const Rgb (&List)[N], uint32_t H) { return List[H % N]; }
}

Frame Plan::Side(int32_t Way) const
{
	switch (Way)
	{
	case 0: return {static_cast<double>(W), 0, 0, -1, 0, 0, -1};
	case 1: return {static_cast<double>(W), 0, static_cast<double>(D), 0, -1, 1, 0};
	case 2: return {0, 0, static_cast<double>(D), 1, 0, 0, 1};
	default: return {0, 0, 0, 0, 1, -1, 0};
	}
}

void Plan::Cell(int32_t Way, int32_t S, int32_t& X, int32_t& Z) const
{
	switch (Way)
	{
	case 0: X = W - 1 - S; Z = 0; break;
	case 1: X = W - 1; Z = D - 1 - S; break;
	case 2: X = S; Z = D - 1; break;
	default: X = 0; Z = S; break;
	}
}

bool Draws(const std::string& Type)
{
	for (const char* T : {"hospital", "apartment", "office", "tower", "highrise", "store", "hardware", "police", "warehouse", "house", "cabin", "barn", "barracks", "gas"})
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
	L.Accent = Pick(Accents, static_cast<uint32_t>(P.Rank) * 2u + static_cast<uint32_t>(P.Id) + (H >> 8 & 1u));  // neighbours differ
	L.Trim = {Skin::Stone, Pick(Stones, H >> 12)};
	L.Base = {Skin::Stone, Pick(Stones, H >> 16)};
	if (P.Type == "apartment")
	{
		L.Parapet = 0.7 + 0.1 * (H3 % 5);
		switch ((P.Rank + P.Rank / 6 * 2) % 6)
		{
		case 0:  // a brick walk-up
			L.Wall = {Skin::Brick, Pick(Bricks, H2)};
			L.Cornice = L.Belt = L.Lintels = L.Sash = true;
			break;
		case 1:  // painted plaster, a frame round every window
			L.Wall = {Skin::Stucco, Pick(Pastels, H2)};
			L.Trim = {Skin::Paint, {0.390f, 0.370f, 0.320f}};
			L.Belt = L.bSurrounds = L.Sash = true;
			L.bShutters = H3 >> 3 & 1;
			L.StoneFloors = P.Floors > 2 ? 1 : 0;
			L.Parapet = 0.45;
			break;
		case 2:  // a brown stone house front with round heads
			L.Wall = {Skin::Stone, H2 & 1 ? Rgb{0.185f, 0.105f, 0.072f} : Rgb{0.225f, 0.165f, 0.115f}};
			L.Trim = L.Base = {Skin::Stone, H2 & 1 ? Rgb{0.215f, 0.130f, 0.092f} : Rgb{0.275f, 0.215f, 0.155f}};
			L.Cornice = L.Belt = L.bArches = L.bQuoins = L.Sash = true;
			break;
		case 3:  // a slab of the sixties, balconies up its face
			L.How = Facade::Grid;
			L.Wall = H2 & 1 ? Finish{Skin::Concrete, Pick(Stones, H2 >> 3)} : Finish{Skin::Stucco, Pick(Stuccos, H2 >> 3)};
			L.Trim = {Skin::Concrete, Stones[1]};
			L.Piers = 4;
			L.bBalconies = true;
			L.Parapet = 0.9;
			break;
		case 4:  // buff brick with piers that run up through a stepped top
			L.Wall = {Skin::Brick, H2 & 1 ? Rgb{0.310f, 0.235f, 0.150f} : Rgb{0.255f, 0.205f, 0.155f}};
			L.Trim = {Skin::Stone, Stones[2]};
			L.Piers = 5;
			L.Belt = L.bStepped = L.Sash = true;
			L.StoneFloors = P.Floors > 2 ? 1 : 0;
			L.Parapet = 1.0;
			break;
		default:  // red brick and white frames under a slate top
			L.Wall = {Skin::Brick, Bricks[H2 % 3]};
			L.Trim = {Skin::Paint, {0.390f, 0.375f, 0.330f}};
			L.Belt = L.bSurrounds = L.bQuoins = L.Sash = true;
			L.Cover = {Skin::Shingle, Pick(Slates, H3 >> 4)};
			L.Mansard = 2.5;
			L.Parapet = 0.0;
			break;
		}
	}
	else if (P.Type == "store" || P.Type == "hardware")
	{
		L.How = Facade::Shop;
		L.Shopfront = (P.Rank + (P.Type == "hardware" ? 1 : 0)) % 4;
		L.Wall = L.Shopfront == 2 || H3 % 3 == 0 ? Finish{Skin::Stucco, Pick(Stuccos, H2)} : Finish{Skin::Brick, Pick(Bricks, H2)};
		L.Cornice = L.Lintels = true;
		L.Parapet = 1.1 + 0.1 * (H3 >> 4 & 3);
		L.Sign = P.Type == "store" ? FoodShops[P.Rank % std::size(FoodShops)] : ToolShops[P.Rank % std::size(ToolShops)];
	}
	else if (P.Type == "office")
	{
		L.bBusiness = true;
		L.Belt = true;
		L.Parapet = 1.0;
		switch (P.Rank % 3)
		{
		case 0:
			L.Wall = {Skin::Concrete, Pick(Stones, H2)};
			L.Piers = 4;
			break;
		case 1:
			L.How = Facade::Bands;
			L.Wall = {Skin::Stucco, Pick(Stuccos, H2)};
			L.StoneFloors = 1;
			break;
		default:
			L.Wall = {Skin::Brick, Pick(Bricks, H2)};
			L.bArches = L.Cornice = L.bQuoins = true;
			break;
		}
	}
	else if (P.Type == "house")
	{
		const uint32_t Kind = H2 % 4;
		L.Wall = Kind == 0 ? Finish{Skin::Brick, Pick(Bricks, H3)} : Kind == 1 ? Finish{Skin::Stucco, Pick(Pastels, H3)} : Finish{Skin::Clapboard, Pick(Sidings, H3 + static_cast<uint32_t>(P.Rank))};
		L.Trim = {Skin::Paint, {0.400f, 0.390f, 0.350f}};
		L.Base = {Skin::Brick, Bricks[1]};
		L.Frame = {0.390f, 0.380f, 0.345f};
		L.Cover = {Skin::Shingle, Pick(Slates, H3 >> 5)};
		L.bSurrounds = L.Sash = true;
		L.bShutters = H3 >> 8 & 1;
		L.Belt = P.Floors > 1 && Kind == 0;
		L.Pitch = 0.62;
		L.Parapet = 0.0;
	}
	else if (P.Type == "cabin" || P.Type == "barn")
	{
		const bool bBarn = P.Type == "barn";
		L.How = bBarn ? Facade::Shed : Facade::Punched;
		L.Wall = {Skin::Clapboard, bBarn ? (H2 & 1 ? Rgb{0.190f, 0.040f, 0.026f} : Rgb{0.150f, 0.115f, 0.085f}) : (H2 & 1 ? Rgb{0.115f, 0.066f, 0.036f} : Rgb{0.090f, 0.070f, 0.052f})};
		L.Trim = {Skin::Boards, bBarn ? Rgb{0.360f, 0.350f, 0.310f} : Rgb{0.150f, 0.095f, 0.055f}};
		L.Base = {Skin::Stone, Stones[3]};
		L.Frame = bBarn ? Frames[2] : Frames[3];
		L.Cover = bBarn ? Finish{Skin::Ribbed, {0.150f, 0.120f, 0.100f}} : Finish{Skin::Shingle, Slates[H3 % 3]};
		L.bSurrounds = true;
		L.Pitch = bBarn ? 0.75 : 0.7;
		L.Parapet = 0.0;
	}
	else if (P.Type == "barracks")
	{
		L.Wall = {Skin::Clapboard, {0.120f, 0.130f, 0.082f}};
		L.Trim = {Skin::Paint, {0.085f, 0.092f, 0.060f}};
		L.Base = {Skin::Concrete, Stones[1]};
		L.Frame = {0.055f, 0.060f, 0.042f};
		L.Accent = {0.045f, 0.052f, 0.032f};
		L.Cover = {Skin::Ribbed, {0.110f, 0.115f, 0.090f}};
		L.bSurrounds = true;
		L.Pitch = 0.22;
		L.Parapet = 0.0;
	}
	else if (P.Type == "gas")
	{
		L.How = Facade::Shop;
		L.Shopfront = 1;
		L.Wall = {Skin::Stucco, {0.390f, 0.375f, 0.330f}};
		L.Lintels = false;
		L.Parapet = 1.0;
		L.Sign = Pumps[P.Rank % std::size(Pumps)];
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
		L.Wall = {Skin::Concrete, {0.360f, 0.350f, 0.315f}};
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
		if (P.Rank % 3 == 1) L.Wall = {Skin::Brick, Pick(Bricks, H2 >> 5)};
		L.Base = {Skin::Brick, Pick(Bricks, H2 >> 3)};
		L.Pitch = 0.2;
		L.Parapet = 0.0;
	}
	else if (P.Type == "highrise")
	{
		L.How = Facade::Grid;
		L.Wall = H2 % 3 == 0 ? Finish{Skin::Brick, Pick(Bricks, H2 >> 4)} : H2 % 3 == 1 ? Finish{Skin::Stucco, Pick(Stuccos, H2 >> 4)} : Finish{Skin::Concrete, Pick(Stones, H2 >> 4)};
		L.Piers = 3 + static_cast<int32_t>(H3 % 2);
		L.bBalconies = true;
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
	if (P.Type == "tower") L.bBusiness = true;
	if (L.How == Facade::Curtain) L.Glass = 0.03;
	return L;
}

/** what a building looks like because of where it stands: every place outside town has a character of its own */
static void Settle(Plan& P)
{
	Style& L = P.Look;
	const std::string &At = P.Site, &Type = P.Type;
	const Rgb Cream{0.390f, 0.375f, 0.325f}, Rust{0.150f, 0.070f, 0.040f}, Galvanised{0.230f, 0.235f, 0.230f};
	if (At == "millbrook")
	{
		if (Type == "store") L.Sign = P.SiteRank ? "MILLBROOK BAKERY" : "GENERAL STORE";
		if (Type == "hardware") { L.Sign = "FEED & SEED"; L.Shopfront = 3; }
		if (Type == "gas") L.Sign = "MILLBROOK FUEL";
		if (Type == "police") L.Sign = "MILLBROOK POLICE";
		if (Type == "barn") L.Painted = "HAY & OATS";
	}
	else if (At == "airfield")
	{
		static const char* const Hangars[] = {"HANGAR 1", "HANGAR 2", "HANGAR 3", "HANGAR 4"};
		if (Type == "warehouse")
		{
			L.Over = Cap::Barrel;
			L.bBigDoors = true;
			L.Wall = {Skin::Ribbed, P.SiteRank & 1 ? Rgb{0.170f, 0.205f, 0.200f} : Galvanised};
			L.Cover = {Skin::Ribbed, {0.215f, 0.220f, 0.215f}};
			L.Painted = Hangars[P.SiteRank % 4];
		}
		if (Type == "police")  // the control tower
		{
			L.Wall = {Skin::Stucco, Cream};
			L.Trim = L.Base = {Skin::Concrete, Stones[1]};
			L.StoneFloors = 0;
			L.Cornice = L.Lintels = false;
			L.Accent = {0.260f, 0.050f, 0.015f};
			L.Sign = "CUTLER AIRFIELD";
			L.Parapet = 0.35;
		}
		if (Type == "gas") L.Sign = "AVIATION FUEL";
		if (Type == "barracks") { L.Wall = {Skin::Clapboard, {0.330f, 0.325f, 0.290f}}; L.Trim = {Skin::Paint, {0.045f, 0.075f, 0.105f}}; L.Accent = {0.045f, 0.075f, 0.105f}; }
	}
	else if (At == "ironworks")
	{
		if (Type == "warehouse")
		{
			L.Wall = {Skin::Brick, P.SiteRank & 1 ? Bricks[4] : Bricks[1]};
			L.Base = {Skin::Brick, Bricks[4]};
			L.Over = P.W * P.D >= 390 ? Cap::Sawtooth : Cap::Gable;
			L.Cover = {Skin::Ribbed, Rust};
			L.Painted = P.SiteRank == 0 ? "HARLOW IRONWORKS" : P.SiteRank == 3 ? "ROLLING MILL" : P.SiteRank == 2 ? "FOUNDRY" : nullptr;
		}
		if (Type == "hardware") { L.Sign = "TOOL STORE"; L.Shopfront = 0; }
		if (Type == "apartment")
		{
			L = Style{};
			L.Wall = {Skin::Brick, Bricks[1]};
			L.Trim = L.Base = {Skin::Stone, Stones[1]};
			L.bArches = L.Cornice = L.Belt = L.Sash = true;
			L.RoofSign = "HARLOW";
		}
	}
	else if (At == "orchard")
	{
		if (Type == "barn")
		{
			L.Wall = {Skin::Clapboard, P.SiteRank ? Rgb{0.330f, 0.310f, 0.255f} : Rgb{0.200f, 0.042f, 0.028f}};
			L.Painted = P.SiteRank ? "CIDER" : "SUNFIELD ORCHARDS";
		}
		if (Type == "house") { L.Wall = {Skin::Clapboard, P.SiteRank ? Rgb{0.330f, 0.290f, 0.185f} : Rgb{0.400f, 0.390f, 0.350f}}; L.Accent = {0.030f, 0.080f, 0.045f}; L.bShutters = true; }
	}
	else if (At == "motel")
	{
		if (Type == "apartment")
		{
			L = Style{};
			L.How = Facade::Grid;
			L.Wall = {Skin::Stucco, {0.375f, 0.300f, 0.215f}};
			L.Trim = {Skin::Paint, {0.050f, 0.190f, 0.190f}};
			L.Base = {Skin::Stone, Stones[1]};
			L.Accent = {0.050f, 0.170f, 0.175f};
			L.Frame = {0.330f, 0.320f, 0.285f};
			L.bGallery = true;
			L.Parapet = 0.5;
			L.RoofSign = P.SiteRank == 0 ? "GREYFIELD MOTEL" : nullptr;
		}
		if (Type == "store") { L.Sign = "MOTEL DINER"; L.Shopfront = 2; }
		if (Type == "gas") L.Sign = "GREYFIELD FUEL";
	}
	else if (At == "blackwater")
	{
		if (Type == "cabin") { const Rgb Boats[] = {{0.120f, 0.165f, 0.180f}, {0.225f, 0.225f, 0.210f}, {0.190f, 0.070f, 0.045f}, {0.110f, 0.090f, 0.070f}}; L.Wall.Tint = Boats[P.SiteRank % 4]; L.Trim = {Skin::Paint, {0.340f, 0.335f, 0.300f}}; }
		if (Type == "store") { L.Sign = "BAIT & TACKLE"; L.Shopfront = 3; L.Wall = {Skin::Clapboard, {0.150f, 0.190f, 0.200f}}; }
		if (Type == "barn") { L.Wall = {Skin::Clapboard, {0.130f, 0.175f, 0.190f}}; L.Painted = "BOATS & MOORINGS"; }
	}
	else if (At == "quarry")
	{
		if (Type == "warehouse") { L.Wall = {Skin::Ribbed, P.SiteRank ? Rust : Galvanised}; L.Cover = {Skin::Ribbed, Rust}; L.Painted = P.SiteRank ? "CRUSHER" : "STONECUT QUARRY"; }
		if (Type == "hardware") { L.Sign = "BLASTING STORE"; L.Shopfront = 1; L.Wall = {Skin::Concrete, Stones[1]}; }
	}
	else if (At == "station")
	{
		if (Type == "police")
		{
			L.Wall = {Skin::Concrete, Stones[1]};
			L.Trim = L.Base = {Skin::Concrete, Stones[3]};
			L.StoneFloors = 0;
			L.Cornice = L.Lintels = false;
			L.Piers = 4;
			L.Accent = {0.040f, 0.075f, 0.120f};
			L.Sign = "KESTREL STATION";
		}
		if (Type == "warehouse") { L.Wall = {Skin::Ribbed, Galvanised}; L.Painted = "GENERATORS"; }
	}
	else if (At == "lumber" && Type == "barn") L.Painted = "PINEFALL LUMBER";
	else if (At == "farm" && Type == "barn") L.Painted = P.SiteRank ? "GRAIN" : "ALDOUS FARM";
	else if (At == "raiders" && Type == "warehouse") { L.Wall = {Skin::Ribbed, Rust}; L.Painted = "DOGS EAT FIRST"; }
	else if (At == "military" && Type == "warehouse") { L.Wall = {Skin::Ribbed, {0.120f, 0.130f, 0.082f}}; L.Painted = "MOTOR POOL"; }
}

Plan Survey(const World& Map, const Building& B)
{
	Plan P;
	P.Id = B.Id; P.W = B.W; P.D = B.D; P.Floors = B.Floors; P.Face = B.Face; P.Seed = B.Seed; P.Type = B.Type;
	P.Site = B.Site;
	for (const Building& Other : Map.Buildings)
	{
		if (Other.Id >= B.Id || Other.Type != B.Type) continue;
		++P.Rank;
		P.SiteRank += Other.Site == B.Site;
	}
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
	Settle(P);
	return P;
}
}
