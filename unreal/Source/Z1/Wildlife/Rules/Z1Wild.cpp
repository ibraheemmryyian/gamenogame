#include "Z1Wild.h"

#include <algorithm>
#include <cmath>

namespace z1::wild
{
namespace
{
	constexpr double PI_ = 3.14159265358979323846, TWO_PI = 2 * PI_, CM = 100.0;

	double Lerp(double A, double B, double T) { return A + (B - A) * T; }
	double Clamp01(double T) { return std::clamp(T, 0.0, 1.0); }
	double Smooth(double T) { T = Clamp01(T); return T * T * (3 - 2 * T); }
	double Wrap(double A) { A = std::fmod(A, TWO_PI); return A > PI_ ? A - TWO_PI : (A < -PI_ ? A + TWO_PI : A); }
	double Frac(double A) { return A - std::floor(A); }
	/** Unreal's yaw (from +X towards +Y, which is the game's z) for a game yaw (0 looks along +z) */
	double UeYaw(double GameYaw) { return PI_ / 2 - GameYaw; }
	V3 Plus(const V3& A, const V3& B) { return {A.X + B.X, A.Y + B.Y, A.Z + B.Z}; }
	V3 Times(const V3& A, double S) { return {A.X * S, A.Y * S, A.Z * S}; }
}

double Hash01(uint32_t A, uint32_t B)
{
	uint32_t H = A * 374761393u + B * 668265263u + 1274126177u;
	H = (H ^ (H >> 13)) * 1274126177u;
	H = (H ^ (H >> 15)) * 2246822519u;
	return ((H ^ (H >> 16)) & 0xFFFFFFu) / static_cast<double>(0x1000000);
}

V3 Axes::Turn(const V3& P) const { return Plus(Plus(Times(X, P.X), Times(Y, P.Y)), Times(Z, P.Z)); }
V3 Axes::At(const V3& P) const { return Plus(O, Turn(P)); }
Axes Axes::operator*(const Axes& Inner) const { return {Turn(Inner.X), Turn(Inner.Y), Turn(Inner.Z), At(Inner.O)}; }

Axes Turned(double Yaw, double Pitch, double Roll, const V3& O, double Scale)
{
	const double Cy = std::cos(Yaw), Sy = std::sin(Yaw), Cp = std::cos(Pitch), Sp = std::sin(Pitch), Cr = std::cos(Roll), Sr = std::sin(Roll);
	const auto Go = [&](const V3& P)
	{
		const V3 A{P.X, P.Y * Cr + P.Z * Sr, -P.Y * Sr + P.Z * Cr};
		const V3 B{A.X * Cp - A.Z * Sp, A.Y, A.X * Sp + A.Z * Cp};
		return Times(V3{B.X * Cy - B.Y * Sy, B.X * Sy + B.Y * Cy, B.Z}, Scale);
	};
	return {Go({1, 0, 0}), Go({0, 1, 0}), Go({0, 0, 1}), O};
}

// ------------------------------------------------------------------------------------------------ animals

void Herd::Hear(const std::vector<int32_t>& L, double Now)
{
	std::map<int32_t, Animal> Next;
	for (size_t I = 0; I + 6 < L.size(); I += 7)
	{
		if (L[I + 1] < 0 || L[I + 1] >= static_cast<int32_t>(Beast::Count) || L[I + 5] < 0 || L[I + 5] > 6) continue;
		const auto Known = Animals.find(L[I]);
		Animal A = Known == Animals.end() ? Animal() : Known->second;
		const double X = L[I + 2] / 10.0, Z = L[I + 3] / 10.0, Yaw = L[I + 4] / 100.0;
		A.Kind = static_cast<Beast>(L[I + 1]);
		if (Known == Animals.end() || std::hypot(A.X - X, A.Z - Z) > 8)   // new, or too far off to walk it back
		{
			A.Id = L[I]; A.X = X; A.Z = Z; A.Yaw = Yaw;
			A.Size = 0.88 + 0.2 * Hash01(static_cast<uint32_t>(A.Id), 1);
			A.Variant = Hash01(static_cast<uint32_t>(A.Id), 2) < (A.Kind == Beast::Deer ? 0.28 : 0.5) ? 0 : 1;   // most deer have no antlers
			A.Phase = Hash01(static_cast<uint32_t>(A.Id), 3);
		}
		A.State = static_cast<Doing>(L[I + 5]);
		A.Tx = X; A.Tz = Z; A.Tyaw = Yaw; A.Tspeed = L[I + 6] / 10.0; A.Heard = Now;
		Next.emplace(L[I], A);
	}
	Animals.swap(Next);
}

void Herd::Update(double Now, double Dt, const Height& Ground)
{
	Dt = std::clamp(Dt, 0.0, 0.1);
	for (auto& Pair : Animals)
	{
		Animal& A = Pair.second;
		const Frame& F = FrameOf(A.Kind);
		// carry on from where the server last put it, and close in on that smoothly
		const double Age = std::min(Now - A.Heard, 0.35), Ox = A.X, Oz = A.Z;
		const double Wx = A.Tx + std::sin(A.Tyaw) * A.Tspeed * Age, Wz = A.Tz + std::cos(A.Tyaw) * A.Tspeed * Age;
		A.X += std::sin(A.Yaw) * A.Speed * Dt; A.Z += std::cos(A.Yaw) * A.Speed * Dt;
		const double K = 1 - std::exp(-Dt * 6);
		A.X += (Wx - A.X) * K; A.Z += (Wz - A.Z) * K;
		A.Yaw = Wrap(A.Yaw + Wrap(A.Tyaw - A.Yaw) * (1 - std::exp(-Dt * 7)));
		A.Speed += (A.Tspeed - A.Speed) * (1 - std::exp(-Dt * 8));

		const double Moved = std::hypot(A.X - Ox, A.Z - Oz), Gallop = Clamp01((A.Speed - 2.2 * F.Stand / 80) / (2.5 * F.Stand / 80));
		const double Stride = Lerp(F.WalkStride, F.RunStride, Gallop) * A.Size / CM;
		A.Phase = Frac(A.Phase + std::min(Moved, 1.0) / Stride);
		A.Stepped += Moved;
		if (A.Stepped > Stride * 0.5)
		{
			A.Stepped = 0;
			if (A.Speed > 0.5 && F.Stand > 25) Footfalls.push_back({A.Kind, A.X, A.Y, A.Z, A.Speed});
		}
		for (int32_t S = 0; S < 7; ++S)
		{
			const double Want = static_cast<int32_t>(A.State) == S ? 1 : 0;
			A.Mood[S] += (Want - A.Mood[S]) * (1 - std::exp(-Dt * (S == 5 ? 2.2 : 6)));
		}
		// looking about while it stands
		const double Beat = Now * 0.23 + Hash01(static_cast<uint32_t>(A.Id), 5) * 40, Glance = Hash01(static_cast<uint32_t>(A.Id), static_cast<uint32_t>(std::floor(Beat))) - 0.5;
		const double LookTo = A.State == Doing::Alert || A.State == Doing::Threat || A.Speed > 1.5 ? 0 : Glance * (A.State == Doing::Graze ? 0.7 : 1.3);
		A.Look += (LookTo - A.Look) * (1 - std::exp(-Dt * 3));
		if (Ground)
		{
			const double Half = F.Shoulder.X * A.Size / CM, Fx = std::sin(A.Yaw) * Half, Fz = std::cos(A.Yaw) * Half;
			const double Front = Ground(A.X + Fx, A.Z + Fz), Back = Ground(A.X - Fx, A.Z - Fz);
			A.Y = (Front + Back) / 2;
			A.Slope += (std::clamp(std::atan2(Front - Back, 2 * Half), -0.7, 0.7) - A.Slope) * (1 - std::exp(-Dt * 10));
		}
	}
}

namespace
{
	/** one leg of a gait: how far the upper part swings (forward is positive) and how much the lower part folds */
	struct Leg { double Swing = 0, Fold = 0; };
	Leg Stride(double Phase, double Duty, double Reach, double Lift)
	{
		Phase = Frac(Phase);
		if (Phase < Duty) return {Reach * (1 - 2 * Phase / Duty), 0};                                    // on the ground, carried backwards
		const double T = (Phase - Duty) / (1 - Duty);
		return {Reach * (2 * Smooth(T) - 1), Lift * std::sin(PI_ * std::pow(T, 0.8))};                   // in the air, folded, swung forward
	}

	void Limbs(const Axes& Body, const Frame& F, const Leg (&L)[4], const double (&Splay)[4], Piece (&Out)[PIECES])
	{
		for (int32_t I = 0; I < 4; ++I)   // 0 left fore, 1 right fore, 2 left hind, 3 right hind
		{
			const bool Hind = I >= 2;
			const double Side = I % 2 ? -1 : 1;
			V3 Top = Hind ? F.Hip : F.Shoulder, Joint = Hind ? F.Hock : F.Knee;
			Top.Y *= Side; Joint.Y *= Side;
			const Axes Upper = Body * Turned(0, L[I].Swing, Splay[I] * Side, Top);
			const Axes Lower = Upper * Turned(0, Hind ? L[I].Fold * 0.75 : -L[I].Fold, 0, {Joint.X - Top.X, Joint.Y - Top.Y, Joint.Z - Top.Z});
			Out[3 + I * 2] = {Hind ? Part::HindUpper : Part::ForeUpper, Upper};
			Out[4 + I * 2] = {Hind ? Part::HindLower : Part::ForeLower, Lower};
		}
	}
	/** how far down the head has to turn for the nose to reach the ground, or as near as it gets */
	double ToGround(Beast Kind)
	{
		switch (Kind)
		{
		case Beast::Deer: return -1.62;
		case Beast::Boar: return -0.42;
		case Beast::Rabbit: return -0.75;
		case Beast::Fox: return -1.12;
		case Beast::Dog: return -1.35;
		default: return -0.25;
		}
	}
}

void Pose(const Animal& A, double Now, Piece (&Out)[PIECES])
{
	const Frame& F = FrameOf(A.Kind);
	const uint32_t Id = static_cast<uint32_t>(A.Id);
	const double* M = A.Mood;
	const double Graze = M[0], Alert = M[2], Threat = M[4], Rest = M[5], Bite = M[6], T = Now + Hash01(Id, 9) * 20, H = F.Hoof;
	const double Fast = Clamp01((A.Speed - 2.2 * F.Stand / 80) / (2.5 * F.Stand / 80)), Go = Clamp01(A.Speed / 0.35), P = A.Phase;
	const bool Hops = A.Kind == Beast::Rabbit;

	// the gait: a walk puts the feet down one by one, a gallop bunches the hind pair and then the fore pair
	const double WalkAt[4] = {0.25, 0.75, 0.0, 0.5}, RunAt[4] = {0.50, 0.62, 0.0, 0.10}, HopAt[4] = {0.52, 0.60, 0.0, 0.0};
	const double WalkReach = std::asin(std::min(0.7, F.WalkStride * 0.62 / (2 * H))), RunReach = std::asin(std::min(0.86, F.RunStride * 0.27 / (2 * H)));
	Leg L[4];
	for (int32_t I = 0; I < 4; ++I)
	{
		const Leg W = Hops ? Stride(P + HopAt[I], 0.45, WalkReach, 0.8) : Stride(P + WalkAt[I], 0.62, WalkReach, 0.75);
		const Leg R = Stride(P + (Hops ? HopAt[I] : RunAt[I]), 0.27, std::max(RunReach, 0.62), 1.75);
		L[I].Swing = Go * Lerp(W.Swing, R.Swing, Fast);
		L[I].Fold = Go * Lerp(W.Fold, R.Fold, Fast);
	}
	double Bob = Go * Lerp(0.012 * std::cos(4 * PI_ * P), 0.085 * std::sin(TWO_PI * P - 0.6), Fast) * H;
	if (Hops) Bob = Go * 0.55 * H * std::fabs(std::sin(PI_ * P + 0.4));
	double Pitch = Go * Fast * 0.11 * std::sin(TWO_PI * P + 0.9);

	// lying down: folded legs, chest on the ground
	const double Down = Smooth(Rest), Sink = Down * (F.Stand - F.Side * 1.24);
	const double Crouch = Threat * 0.10 * H;
	const double Breath = 0.004 * F.Stand * std::sin(T * (1.5 + 3 * Fast));
	for (int32_t I = 0; I < 4; ++I)
	{
		const bool Hind = I >= 2;
		L[I].Swing = Lerp(L[I].Swing, Hind ? 1.5 : 1.2, Down) + (Hind ? 0.10 : 0.06) * Threat * (I % 2 ? 1 : -1);
		L[I].Fold = Lerp(L[I].Fold, Hind ? 0.7 : 2.8, Down) + Threat * 0.25;
	}
	Pitch -= Graze * (1 - Go) * (A.Kind == Beast::Deer ? 0.075 : 0.03);
	Pitch -= Threat * 0.07;

	const Axes Body = Turned(UeYaw(A.Yaw), A.Slope + Pitch, 0, {A.X * CM, A.Z * CM, A.Y * CM + (Bob - Sink - Crouch + Breath) * A.Size}, A.Size);
	Out[0] = {Part::Body, Body};

	double Nod = Graze * (1 - Go) * (ToGround(A.Kind) + 0.05 * std::sin(T * 7.5) * (std::sin(T * 0.9) > -0.3 ? 1 : 0));   // tearing and chewing
	Nod += Alert * 0.14 + Threat * (A.Kind == Beast::Boar ? -0.22 : -0.38) - Rest * 0.18;
	Nod += Go * (1 - Fast) * 0.05 * std::sin(4 * PI_ * P) - Fast * Go * (0.20 + 0.10 * std::sin(TWO_PI * P));
	if (A.Kind == Beast::Dog && Threat > 0.3) Nod += Threat * 0.16 * std::max(0.0, std::sin(T * 13)) * (std::sin(T * 1.7) > 0 ? 1 : 0);              // barking
	Nod += Bite * (-0.25 + 0.30 * std::sin(T * 15));
	Out[1] = {Part::Head, Body * Turned(A.Look * (1 - 0.6 * Graze), Nod - A.Slope * 0.6, 0.12 * A.Look, F.Neck)};

	double Lift = Fast * 0.75, Wag = 0.25 * std::sin(T * 1.3) + 0.12 * std::sin(T * 3.1);
	if (A.Kind == Beast::Deer) { Lift = -(Fast * 2.0 + Alert * 0.5); Wag = 0.3 * std::sin(T * 9) * (std::sin(T * 0.7) > 0.6 ? 1 : 0); }                  // the white flag goes up
	else if (A.Kind == Beast::Dog) { Lift = -(0.5 * Threat + 0.7 * Fast); Wag *= 1 + Threat; }
	else if (A.Kind == Beast::Boar) { Lift = -(1.4 * Threat + 1.0 * Fast); Wag = 0.4 * std::sin(T * 6); }
	else Lift = -0.45 * Fast;
	// a long tail lies along the ground, not in it
	const double Above = Body.At(F.Tail).Z - A.Y * CM - 1.0 * A.Size, Most = std::asin(std::clamp(Above / (F.TailLong * A.Size), -0.2, 1.0)) + A.Slope;
	Lift = std::min(Lift, Most - F.TailDrop * 0.95);
	Out[2] = {Part::Tail, Body * Turned(Wag, Lift, 0, F.Tail)};   // it points backwards, so turning the nose down lifts it

	const double Straight[4] = {0, 0, 0, 0};
	Limbs(Body, F, L, Straight, Out);
}

void PoseDead(Beast Kind, double X, double Y, double Z, double Yaw, double Size, bool Eaten, Piece (&Out)[PIECES])
{
	const Frame& F = FrameOf(Kind);
	// on its side: the body's middle comes down to half its own width
	const double Flat = Eaten ? 0.62 : 0.94;
	const Axes Lie = Turned(UeYaw(Yaw), 0, PI_ / 2 * 0.97, {X * CM, Z * CM, Y * CM + F.Side * Flat * Size}, Size);
	Axes Body = Lie * Axes{{1, 0, 0}, {0, Flat, 0}, {0, 0, 1}, {0, 0, -F.Stand}};
	Out[0] = {Part::Body, Body};
	Out[1] = {Part::Head, Body * Turned(0.10, -0.25, 0.2, F.Neck)};
	Out[2] = {Part::Tail, Body * Turned(-0.2, 0.3, 0, F.Tail)};
	const Leg L[4] = {{0.55, 0.35}, {0.20, 0.9}, {-0.30, 0.25}, {0.15, 0.55}};
	const double Splay[4] = {-0.10, -0.18, -0.06, -0.16};
	Limbs(Body, F, L, Splay, Out);
}

// ------------------------------------------------------------------------------------------------ birds

void Flocks::Set(const Birds& In)
{
	Birds B = In;
	const auto Known = All.find(B.Id);
	if (B.State == Flock::Fly)
	{
		const bool Seen = Known != All.end() && Known->second.State != Flock::Fly;
		B.Was = Seen ? Known->second.State : Flock::Feed;
		B.WasLine = Seen && Known->second.Line;
		B.R0 = Seen ? Known->second.R : 3;
	}
	All[B.Id] = B;
}

V3 Middle(const Birds& B, double Now)
{
	if (B.State != Flock::Fly) return {B.X, B.Y, B.Z};
	static const double Climb[] = {14, 16, 13, 12};   // BIRDS.up in shared/wildlife.js
	const double K = Clamp01((Now - B.Start) / std::max(0.1, B.Seconds)), E = K * K * (3 - 2 * K);
	const double Up = Climb[static_cast<int32_t>(B.Kind)] * std::min(1.0, std::hypot(B.X - B.X0, B.Z - B.Z0) / 60);
	return {B.X0 + (B.X - B.X0) * E, B.Y0 + (B.Y - B.Y0) * E + Up * 4 * K * (1 - K), B.Z0 + (B.Z - B.Z0) * E};
}

namespace
{
	struct Sit { V3 At; double Yaw = 0; bool Folded = true; double Pitch = 0, Bank = 0; };   // game space, from the flock's middle

	/** a bird's own place while the flock is not on its way anywhere */
	Sit Place(const Birds& B, Flock State, double R, bool Line, int32_t I, double Now)
	{
		const uint32_t Id = static_cast<uint32_t>(B.Id), N = static_cast<uint32_t>(I);
		const double A = Hash01(Id, N * 7 + 1), C = Hash01(Id, N * 7 + 2), D = Hash01(Id, N * 7 + 3);
		Sit S;
		switch (State)
		{
		case Flock::Perch:
			if (Line) { S.At = {(B.Count > 1 ? 2.0 * I / (B.Count - 1) - 1 : 0) * R + (A - 0.5) * 0.18, 0, 0}; S.Yaw = (Hash01(Id, 77) < 0.5 ? 0 : PI_) + (C - 0.5) * 1.2; }
			else { const double T = TWO_PI * A, Q = R * std::sqrt(C); S.At = {std::cos(T) * Q, (D - 0.55) * 2.6, std::sin(T) * Q}; S.Yaw = TWO_PI * D; }
			S.Yaw += 0.5 * std::floor(2 * Hash01(N + Id, static_cast<uint32_t>(Now * 0.4 + A * 10)));                    // shifting about
			break;
		case Flock::Feed:
		{
			// a few hops, a peck, a few hops
			const double Beat = Now * (0.55 + 0.3 * A) + C * 50, Step = std::floor(Beat), Part = Beat - Step;
			const auto Spot = [&](double K) { const uint32_t Q = static_cast<uint32_t>(static_cast<int64_t>(K) & 0xFFFF); const double T = TWO_PI * A + (Hash01(N + Id, Q) - 0.5) * 0.9; return V3{std::cos(T), 0, std::sin(T)}; };
			const V3 P = Spot(Step), Q = Spot(Step + 1);
			const double Go = Smooth(Part * 3.2), Rr = R * std::sqrt(C) + 0.3;
			S.At = {Lerp(P.X, Q.X, Go) * Rr, 0, Lerp(P.Z, Q.Z, Go) * Rr};
			S.Yaw = std::atan2(Q.X - P.X, Q.Z - P.Z);
			if (Part < 0.32) S.At.Y = 0.05 * std::fabs(std::sin(Part / 0.32 * PI_ * 3));
			else S.Pitch = -0.75 * std::pow(std::max(0.0, std::sin((Part - 0.32) * PI_ * 6)), 2.0) * (D > 0.25 ? 1 : 0);
			break;
		}
		case Flock::Swim:
		{
			const double T = TWO_PI * A + Now * 0.035 * (D > 0.5 ? 1 : -1), Q = R * (0.25 + 0.75 * C);
			S.At = {std::cos(T) * Q + 0.5 * std::sin(Now * 0.21 + D * 9), 0.012 * std::sin(Now * 1.7 + A * 9), std::sin(T) * Q + 0.5 * std::cos(Now * 0.17 + C * 9)};
			S.Yaw = D > 0.5 ? -T : PI_ - T;
			break;
		}
		default:   // circling
		{
			const double Turn = Hash01(Id, 5) > 0.5 ? 1 : -1, Q = std::max(4.0, R) * (0.65 + 0.6 * A), T = TWO_PI * C + Turn * Now * 6.2 / Q;
			S.At = {std::cos(T) * Q, (D - 0.5) * 6 + 0.8 * std::sin(Now * 0.4 + A * 7), std::sin(T) * Q};
			S.Yaw = Turn > 0 ? -T : PI_ - T;
			S.Bank = 0.38 * Turn;
			S.Folded = false;
			break;
		}
		}
		return S;
	}
}

Wing PoseBird(const Birds& B, int32_t I, double Now, const Height& Ground)
{
	const uint32_t Id = static_cast<uint32_t>(B.Id), N = static_cast<uint32_t>(I);
	static const double Rate[] = {11.0, 3.9, 6.8, 8.5};   // wing beats a second
	const double Beats = Rate[static_cast<int32_t>(B.Kind)] * (0.92 + 0.16 * Hash01(Id, N * 7 + 4)), Size = 0.93 + 0.14 * Hash01(Id, N * 7 + 5);
	Sit S;
	V3 P;
	double Climb = 0, Beat = 0;
	if (B.State == Flock::Fly)
	{
		// each leaves a moment after the one before, crosses in a loose, churning bunch, and settles on its own spot
		const double Late = Hash01(Id, N * 7 + 6) * (B.Up ? 0.45 : 1.6), Long = std::max(0.8, B.Seconds - Late);
		const auto Where = [&](double Time)
		{
			const double K = Clamp01((Time - B.Start - Late) / Long), Loose = std::sin(PI_ * std::pow(K, 0.7));
			Birds Q = B;
			Q.Start = B.Start + Late; Q.Seconds = Long;
			const V3 Mid = Middle(Q, Time);
			const Sit From = Place(B, B.Was, B.R0, B.WasLine, I, B.Start), To = Place(B, B.To, B.R, B.Line, I, B.Start + B.Seconds);
			const double W = B.Kind == Bird::Starling ? 1.5 : 1.0, Sx = Hash01(Id, N * 11 + 1) * TWO_PI, Sy = Hash01(Id, N * 11 + 2) * TWO_PI, Reach = 1.2 + std::sqrt(static_cast<double>(B.Count)) * 0.75;
			const V3 Swirl{Reach * std::sin(Time * 1.1 * W + Sx), Reach * 0.45 * std::sin(Time * 1.7 * W + Sy), Reach * std::cos(Time * 0.9 * W + Sx + Sy)};
			return V3{Mid.X + Lerp(From.At.X, To.At.X, Smooth(K)) + Swirl.X * Loose, Mid.Y + Lerp(From.At.Y, To.At.Y, Smooth(K)) + Swirl.Y * Loose, Mid.Z + Lerp(From.At.Z, To.At.Z, Smooth(K)) + Swirl.Z * Loose};
		};
		P = Where(Now);
		const double E = 0.08;
		const V3 Q = Where(Now + E);
		const double Vx = (Q.X - P.X) / E, Vy = (Q.Y - P.Y) / E, Vz = (Q.Z - P.Z) / E, Flat = std::hypot(Vx, Vz), K = (Now - B.Start - Late) / Long;
		if (K <= 0) { S = Place(B, B.Was, B.R0, B.WasLine, I, B.Start); }
		else if (K >= 1) { S = Place(B, B.To, B.R, B.Line, I, B.Start + B.Seconds); }
		else
		{
			S.Folded = false;
			S.Yaw = Flat > 0.2 ? std::atan2(Vx, Vz) : Hash01(Id, N) * TWO_PI;
			S.Pitch = std::clamp(std::atan2(Vy, Flat + 2), -0.5, 0.9) + (K > 0.9 ? 0.5 * (K - 0.9) * 10 : 0);       // braking as it lands
			S.Bank = 0.25 * std::sin(Now * 1.3 + Hash01(Id, N * 3) * 9);
			Climb = Clamp01(Vy / 3 + (B.Up ? 1.2 - K * 4 : 0.2));
			const double T = Frac(Now * Beats + Hash01(Id, N * 13)), Glide = std::sin(Now * 0.9 + Hash01(Id, N * 5) * 9) > 0.55 && Climb < 0.3 && K < 0.85 ? 1 : 0;
			Beat = Glide > 0 ? 0.12 : Lerp(0.55, 0.95, Climb) * std::sin(TWO_PI * T) + 0.15;
		}
	}
	else
	{
		S = Place(B, B.State, B.R, B.Line, I, Now);
		P = {B.X + S.At.X, B.Y + S.At.Y, B.Z + S.At.Z};
		if (!S.Folded)
		{
			// soaring, with a few lazy beats now and then
			const double Work = Clamp01(std::sin(Now * 0.6 + Hash01(Id, N * 5) * 9) * 4 - 2.4);
			Beat = 0.18 + Work * 0.5 * std::sin(TWO_PI * (Now * Beats * 0.8 + Hash01(Id, N * 13)));
		}
		if (B.State == Flock::Feed && Ground) P.Y = Ground(P.X, P.Z) + S.At.Y;
	}
	if (!S.Folded && Ground) P.Y = std::max(P.Y, Ground(P.X, P.Z) + 0.35);
	Wing W;
	W.Folded = S.Folded;
	W.Beat = Beat;
	W.At = Turned(UeYaw(S.Yaw), S.Pitch, S.Bank, {P.X * CM, P.Z * CM, P.Y * CM}, Size);
	return W;
}
}
