#include "Z1CityBreak.h"
#include <algorithm>
#include <cmath>

namespace z1::city
{
namespace
{
	constexpr double BreakDeg = 57.29577951308232;
}

std::vector<Leaf> HangDoors(const World& Map, const std::vector<Plan>& Plans)
{
	std::vector<Leaf> Out;
	for (const Plan& P : Plans)
	{
		const Building& B = Map.Buildings[P.Id];
		const Part Usual = P.Type == "warehouse" || P.Type == "barn" || P.Type == "barracks" ? Part::DoorSteel : P.Type == "apartment" || P.Type == "house" || P.Type == "cabin" ? Part::DoorPanel : Part::DoorShop;
		for (int32_t Side = 0; Side < 4; ++Side)
		{
			const Frame F = P.Side(Side);
			for (int32_t Fl = 0; Fl < P.Floors; ++Fl) for (int32_t S = 0; S < P.Len(Side); ++S)
			{
				if (!IsDoor(P.Kind(Side, Fl, S))) continue;
				int32_t X, Z;
				P.Cell(Side, S, X, Z);
				Leaf L;
				L.Building = P.Id;
				L.Node = Map.BNode(B, Fl, X, Z);
				L.Dir = Side;
				L.What = Usual == Part::DoorShop && Side != P.Face ? Part::DoorSteel : Usual;
				L.Variant = static_cast<uint8_t>(static_cast<int32_t>(P.Seed >> 6) % Info(L.What).Variants);
				// the second leaf of a pair hangs on the other jamb. Both open inwards, so the pavement stays clear
				const bool bRight = S > 0 && IsDoor(P.Kind(Side, Fl, S - 1));
				const V3 At = F.At(bRight ? S + 0.93 : S + 0.07, Fl * FLOOR_H + 0.005, P.Look.How == Facade::Curtain ? -0.03 : P.Look.Glass);
				L.X = P.X0 + At.X;
				L.Y = P.BaseY + At.Y;
				L.Z = P.Z0 + At.Z;
				L.Yaw = std::atan2(F.Oz, F.Ox) * BreakDeg + (bRight ? 180.0 : 0.0);
				L.Way = bRight ? 1.0 : -1.0;
				L.Wide = 98.0 + Hash(P.Seed, static_cast<uint32_t>(S)) % 25;
				// it can only lie down where nothing stands behind it
				const int32_t In = Map.Neighbor(L.Node, (Side + 2) % 4);
				L.bFlat = Hash(P.Seed, static_cast<uint32_t>(S), 71) % 3 != 0 && In >= 0 && Map.BOf[In] == P.Id && !(Map.Flags[In] & Nf::BLOCKED) && !(Map.Flags[L.Node] & Nf::BLOCKED) && Map.EdgeKind(L.Node, (Side + 2) % 4) == Edge::OPEN;
				Notice(L, Map);
				Settle(L);
				Out.push_back(L);
			}
		}
	}
	return Out;
}

bool Notice(Leaf& L, const World& Map)
{
	const uint8_t Now = Map.EdgeKind(L.Node, L.Dir);
	if (Now == Edge::DOOR) { L.bOpen = false; L.bBroken = false; }
	else if (Now == Edge::DOOR_OPEN) L.bOpen = true;  // boards nailed over it leave it as it was
	return std::fabs(L.Turned - (L.bOpen ? L.Wide : 0.0)) > 0.1 || (L.Fallen > 0) != L.bBroken;
}

void Settle(Leaf& L)
{
	L.Turned = L.bBroken && L.bFlat ? 0.0 : L.bOpen ? L.Wide : 0.0;
	L.Fallen = L.bBroken ? 1.0 : 0.0;
	L.FallSpeed = L.Shake = 0.0;
}

bool Swing(Leaf& L, double Dt)
{
	Dt = std::min(Dt, 0.05);
	L.Beat += Dt;
	L.Shake = L.Shake < 0.02 ? 0.0 : L.Shake * std::exp(-7.0 * Dt);
	bool bBusy = L.Shake > 0.0;
	const double Goal = L.bBroken && L.bFlat ? 0.0 : L.bOpen ? L.Wide : 0.0, Short = Goal - L.Turned;
	if (std::fabs(Short) > 0.3)
	{
		// quick off the latch, slower as it comes round; kicked in, it flies
		const double Speed = std::clamp(std::fabs(Short) * (L.bBroken ? 16.0 : 7.0), 30.0, L.bBroken ? 900.0 : 330.0);
		L.Turned += std::copysign(std::min(std::fabs(Short), Speed * Dt), Short);
		bBusy = true;
	}
	else L.Turned = Goal;
	if (!L.bBroken) { L.Fallen = L.FallSpeed = 0.0; }
	else if (L.Fallen < 1.0)
	{
		// tips slowly, then drops, and bounces once off the floor
		L.FallSpeed += (L.bFlat ? 1.2 + 9.0 * std::max(0.0, L.Fallen) : 14.0) * Dt;
		L.Fallen += L.FallSpeed * Dt;
		if (L.Fallen >= 1.0)
		{
			if (L.FallSpeed > 1.2) { L.Fallen = 0.999; L.FallSpeed *= -0.22; }
			else L.Fallen = 1.0;
		}
		bBusy = true;
	}
	return bBusy;
}

Placed Pose(const Leaf& L)
{
	Placed P{L.What, L.Variant, L.X, L.Y, L.Z, L.Yaw + L.Way * L.Turned + L.Shake * 2.2 * std::sin(L.Beat * 58.0), 1, 1, 1, L.Building};
	if (L.Fallen <= 0.0) return P;
	if (L.bFlat)
	{
		// top inwards. A leaf hung on the right jamb already faces in
		P.Pitch = (L.Way > 0 ? -90.0 : 90.0) * L.Fallen;
		P.Y += 0.045 * L.Fallen;  // it lies on its handle
	}
	else
	{
		P.Roll = -6.0 * L.Fallen;  // the free edge down on the floor
		P.Y += 0.095 * L.Fallen;
	}
	return P;
}

void Burst(std::vector<Shard>& Out, V3 At, double Ox, double Oz, double FloorIn, double FloorOut, double Away, uint32_t Seed)
{
	Dice D(Seed);
	for (int32_t I = 0; I < 34; ++I)
	{
		const double S = D.Range(-0.45, 0.45), Up = D.Range(SILL_H + 0.05, WIN_TOP - 0.05);
		// most go the way the blow went
		const double Out1 = (D.Chance(0.8) ? Away : -Away) * D.Range(0.4, 2.6);
		Shard Q;
		Q.P = {At.X + Oz * S, At.Y + Up, At.Z - Ox * S};
		const double Side = S * 1.6 + D.Range(-0.5, 0.5);
		Q.V = {Ox * Out1 + Oz * Side, D.Range(-0.4, 1.3), Oz * Out1 - Ox * Side};
		Q.Yaw = D.Range(0, 360);
		Q.Pitch = D.Range(0, 360);
		Q.Roll = D.Range(0, 360);
		Q.Spin = D.Range(200, 900) * (D.Chance(0.5) ? 1 : -1);
		Q.Size = 0.35 + 1.25 * D.Next() * D.Next();
		Q.Floor = (Out1 > 0 ? FloorOut : FloorIn) + 0.012;
		Q.Left = D.Range(2.2, 4.0);
		Out.push_back(Q);
	}
}

void Splinter(std::vector<Shard>& Out, const Leaf& L, uint32_t Seed)
{
	Dice D(Seed);
	// in from the edge's middle; the leaf runs from its hinge towards the other jamb
	const double Ox = DIR_X[L.Dir], Oz = DIR_Z[L.Dir], Along = L.Way > 0 ? -0.43 : 0.43;
	for (int32_t I = 0; I < 16; ++I)
	{
		const double In = D.Range(0.8, 3.4), Side = D.Range(-1.0, 1.0);
		Shard Q;
		Q.P = {L.X + Oz * Along * D.Range(0.6, 1.9), L.Y + D.Range(0.4, 1.7), L.Z - Ox * Along * D.Range(0.6, 1.9)};
		Q.V = {-Ox * In + Oz * Side, D.Range(0.2, 2.2), -Oz * In - Ox * Side};
		Q.Yaw = D.Range(0, 360);
		Q.Pitch = D.Range(-40, 40);
		Q.Spin = D.Range(200, 700) * (D.Chance(0.5) ? 1 : -1);
		Q.Size = D.Range(0.5, 1.6);
		Q.Floor = L.Y + 0.01;
		Q.Left = D.Range(4.0, 9.0);
		Q.bWood = true;
		Out.push_back(Q);
	}
}

bool Fly(Shard& S, double Dt)
{
	Dt = std::min(Dt, 0.05);
	S.Left -= Dt;
	if (S.Left <= 0) return false;
	if (S.P.Y <= S.Floor && S.V.Y <= 0)
	{
		S.P.Y = S.Floor;
		if (S.V.Y < -1.6) { S.V.Y *= -0.18; S.V.X *= 0.45; S.V.Z *= 0.45; S.Spin *= 0.4; }
		else { S.V = {0, 0, 0}; S.Spin = 0; S.Pitch = S.Roll = 0; }  // lies flat
		if (S.V.Y <= 0) return true;
	}
	S.V.Y -= 9.8 * Dt;
	S.P = {S.P.X + S.V.X * Dt, S.P.Y + S.V.Y * Dt, S.P.Z + S.V.Z * Dt};
	S.Pitch += S.Spin * Dt;
	S.Roll += S.Spin * 0.6 * Dt;
	return true;
}

Mesh ShardMesh(bool bWood)
{
	Brush B;
	if (bWood)
	{
		B.Use(Skin::RawWood, {0.17f, 0.115f, 0.065f}, 0.2);
		B.Bar({-0.08, 0, 0}, {0.08, 0.004, 0.006}, 0.016, 0.007);
	}
	else
	{
		B.Use(Skin::Spandrel, {0.19f, 0.235f, 0.225f}, 0.05, 0.05, 1.0);
		for (const double Up : {1.0, -1.0}) B.Tri({-0.05, 0, -0.03}, {0.06, 0, -0.012}, {-0.012, 0, 0.062}, {0, Up, 0});
	}
	return std::move(B.M);
}

void Spilled(const Plan& P, const World& Map, int32_t Side, int32_t Floor, int32_t S, std::vector<Placed>& Out)
{
	const uint32_t H = Hash(P.Seed, static_cast<uint32_t>(Floor * 131 + S), static_cast<uint32_t>(Side) + 600u);
	const Frame F = P.Side(Side);
	const V3 In = F.At(S + 0.5, Floor * FLOOR_H + 0.012, -0.75), Down = F.At(S + 0.5, 0, P.Look.Stand + 0.5 + 0.12 * std::min(Floor, 6));
	Out.push_back({Part::GlassSpill, static_cast<uint8_t>(H & 1), P.X0 + In.X, P.BaseY + In.Y, P.Z0 + In.Z, static_cast<double>(H % 360), 1, 1, 1, P.Id});
	const double X = P.X0 + Down.X, Z = P.Z0 + Down.Z;
	if (Map.BOf[Map.GroundCell(X, Z)] < 0) Out.push_back({Part::GlassSpill, static_cast<uint8_t>(H >> 9 & 1), X, Map.HeightAt(X, Z) + 0.02, Z, static_cast<double>((H >> 10) % 360), 1, 1, 1, P.Id});
}

void DoorLeaves(const Plan& P, const World& Map, std::vector<Placed>& Out)
{
	for (const Leaf& L : HangDoors(Map, {P})) Out.push_back(Pose(L));
}
}
