#include "Z1WildModels.h"
#include "Z1WildShape.h"

#include <algorithm>
#include <cmath>

namespace z1::wild
{
using namespace shape;
namespace
{
	/** a four-legged body in numbers, cm: joints, then the thickness of everything */
	struct Plan
	{
		V3 Chest, Middle, Rump, Withers;          // x, height; Y holds the radius
		double Flat;
		V3 NeckLow, NeckHigh, Skull, Nose;        // the same
		V3 Shoulder, Knee, Hip, Hock;
		double ForeTop, ForeKnee, HindTop, HindHock, Cannon, Foot;
		bool Hoofed;
		double Ear, EarWide, EarOut;              // length, width, how far they stick out sideways 0..1
		double Tail, TailRoot, TailFull, TailDrop; // length, thickness at the root and at its fullest, how steeply it hangs
		double Cell;                              // size of the triangles nearest to you
		double Walk, Run;
	};
	const Plan& PlanOf(Beast K)
	{
		static const Plan Plans[] = {
			// deer
			{{25, 17.5, 80}, {-4, 15.2, 81}, {-35, 16, 85}, {14, 9, 88}, 1.25, {36, 12, 88}, {60, 7.2, 119}, {66, 7.3, 124}, {88, 3.3, 115},
				{29, 9, 78}, {30, 9, 42}, {-34, 9, 84}, {-45, 9, 43}, 8.2, 2.5, 12.5, 2.8, 1.7, 2.4, true, 17, 6.5, 0.9, 15, 3.2, 4.4, 1.1, 2.3, 95, 330},
			// boar
			{{24, 23.5, 54}, {-5, 21, 51}, {-34, 18.5, 50}, {16, 15, 68}, 1.28, {38, 18.5, 54}, {55, 14, 49}, {62, 12, 47}, {93, 5.2, 34},
				{27, 11, 48}, {28, 11, 24}, {-34, 10, 48}, {-42, 10, 25}, 9.5, 3.7, 13, 3.9, 2.9, 3.5, true, 12, 8, 0.55, 20, 1.4, 1.2, 1.3, 2.4, 60, 190},
			// rabbit
			{{8, 5.6, 10.5}, {0, 6.8, 11.5}, {-8, 7.6, 11}, {3, 4, 14}, 1.08, {11, 4.8, 13.5}, {15, 3.9, 18}, {17, 4.3, 19.5}, {22, 2.5, 18},
				{8.5, 3.6, 9}, {9.5, 3.6, 5}, {-7, 4.4, 10}, {-13, 4.6, 3.2}, 2.7, 1.3, 5.6, 1.6, 1.1, 1.5, false, 11.5, 3.2, 0.25, 5, 2.6, 2.7, -0.4, 0.95, 26, 120},
			// fox
			{{18, 9, 29}, {-1, 7.6, 30}, {-19, 7.8, 30}, {10, 5.5, 32}, 1.2, {24, 7, 33}, {31, 5.4, 40}, {35, 6, 42}, {49, 1.8, 38.5},
				{19, 5, 28}, {20, 5, 14}, {-19, 5, 29}, {-26, 5, 12.5}, 4.4, 1.7, 6, 1.8, 1.5, 2, false, 9.5, 5.5, 0.35, 40, 3, 6.4, 0.55, 1.25, 52, 190},
			// dog
			{{21, 13.6, 46}, {-1, 11, 48}, {-23, 11.4, 48.5}, {12, 8, 52.5}, 1.22, {29, 10, 53}, {40, 7.8, 65}, {45, 8.3, 68}, {63, 3.7, 63},
				{23, 7.5, 44}, {24, 7.5, 23}, {-23, 7.5, 46}, {-32, 7.5, 19}, 6.6, 2.7, 8.6, 2.7, 2.1, 3.1, false, 10.5, 6, 0.4, 36, 3.2, 3.6, 0.7, 1.7, 72, 230},
			// rat
			{{5, 2.6, 4.5}, {0, 3.2, 4.8}, {-5, 3.3, 4.6}, {0, 2.4, 6}, 1.1, {8, 2.4, 5}, {10, 2.1, 5.2}, {11.4, 2.1, 5.3}, {15.6, 0.8, 4.3},
				{5.2, 1.9, 3.6}, {5.8, 1.9, 1.7}, {-4.6, 2.1, 3.8}, {-7, 2.2, 1.3}, 1.3, 0.55, 2.1, 0.6, 0.45, 0.6, false, 2.1, 1.9, 0.7, 19, 0.55, 0.45, 1.3, 0.5, 8, 26}};
		return Plans[static_cast<int32_t>(K)];
	}

	struct Coat { Paint Back, Flank, Belly, Limb, Dark, Mark; };
	Coat CoatOf(Beast K, int32_t Variant)
	{
		switch (K)
		{
		case Beast::Deer: return Variant ? Coat{{0.105, 0.072, 0.046}, {0.165, 0.118, 0.078}, {0.36, 0.32, 0.26}, {0.15, 0.105, 0.068}, {0.018, 0.015, 0.013, 0.5}, {0.62, 0.58, 0.5}}
			: Coat{{0.135, 0.070, 0.034}, {0.225, 0.122, 0.058}, {0.44, 0.36, 0.26}, {0.195, 0.112, 0.060}, {0.018, 0.015, 0.013, 0.5}, {0.66, 0.61, 0.52}};
		case Beast::Boar: return {{0.030, 0.023, 0.018}, {0.058, 0.043, 0.032}, {0.075, 0.058, 0.045}, {0.024, 0.019, 0.016}, {0.045, 0.030, 0.027, 0.55}, {0.105, 0.080, 0.058}};
		case Beast::Rabbit: return {{0.150, 0.110, 0.072}, {0.205, 0.160, 0.110}, {0.52, 0.48, 0.42}, {0.19, 0.145, 0.095}, {0.030, 0.022, 0.018, 0.5}, {0.74, 0.71, 0.66}};
		case Beast::Fox: return {{0.250, 0.082, 0.024}, {0.360, 0.130, 0.036}, {0.60, 0.56, 0.50}, {0.022, 0.017, 0.015}, {0.014, 0.012, 0.011, 0.45}, {0.68, 0.65, 0.60}};
		case Beast::Dog: return Variant ? Coat{{0.024, 0.021, 0.019}, {0.050, 0.041, 0.034}, {0.17, 0.115, 0.066}, {0.155, 0.100, 0.055}, {0.010, 0.009, 0.009, 0.4}, {0.19, 0.125, 0.07}}
			: Coat{{0.120, 0.080, 0.046}, {0.185, 0.128, 0.075}, {0.33, 0.265, 0.185}, {0.21, 0.150, 0.092}, {0.012, 0.010, 0.010, 0.4}, {0.30, 0.235, 0.16}};
		default: return {{0.058, 0.047, 0.037}, {0.085, 0.070, 0.056}, {0.20, 0.175, 0.15}, {0.26, 0.165, 0.14, 0.7}, {0.012, 0.010, 0.010, 0.4}, {0.27, 0.17, 0.145, 0.7}};
		}
	}
	int32_t Sides(int32_t Lod) { return Lod == 0 ? 12 : (Lod == 1 ? 7 : 4); }
	double Coarse(int32_t Lod) { return Lod == 0 ? 1.0 : (Lod == 1 ? 2.1 : 4.2); }

	Painter BodyLook(Beast K, const Plan& P, const Coat& C)
	{
		return [K, P, C](const V3& A, const V3& N)
		{
			const double Side = std::fabs(A.Y) / (P.Middle.Y / P.Flat);
			Paint Out = Mix(C.Flank, C.Back, Smooth(0.25, 0.95, N.Z));
			Out = Mix(Out, C.Belly, Smooth(-0.25, -0.75, N.Z) * Smooth(1.0, 0.4, Side));
			const double Streak = 0.80 + 0.40 * Noise({A.X * 0.22, A.Y * 0.9, A.Z * 0.9}) + 0.16 * (Noise({A.X * 0.05, A.Y * 0.12, A.Z * 0.12}) - 0.5);
			if (K == Beast::Deer) Out = Mix(Out, C.Mark, Smooth(-46, -50, A.X) * Smooth(74, 80, A.Z));                    // the white behind
			if (K == Beast::Boar) Out = Mix(Out, C.Back, Smooth(66, 76, A.Z));                                           // the crest
			if (K == Beast::Rabbit) Out = Mix(Out, C.Mark, Smooth(-14, -16, A.X));
			if (K == Beast::Dog) Out = Mix(Out, C.Back, 0.7 * Smooth(50, 58, A.Z) * Smooth(26, 16, std::fabs(A.X)));      // a saddle
			return Paint{Out.R * Streak, Out.G * Streak, Out.B * Streak, Out.Rough};
		};
	}
	Painter HeadLook(Beast K, const Plan& P, const Coat& C)
	{
		return [K, P, C](const V3& A, const V3& N)
		{
			const double Along = (A.X - P.Skull.X) / std::max(0.1, P.Nose.X - P.Skull.X);
			const double Throat = Smooth(-0.1, -0.8, N.Z) * (A.X > P.NeckLow.X ? 1.0 : 0.0);
			Paint Out = Mix(C.Flank, C.Back, Smooth(0.2, 0.9, N.Z) * 0.8);
			Out = Mix(Out, C.Belly, Throat);
			if (K == Beast::Fox) Out = Mix(Out, C.Mark, Smooth(0.15, 0.4, Along) * Smooth(0.25, -0.25, N.Z));
			if (K == Beast::Deer) Out = Mix(Out, C.Mark, 0.8 * Smooth(0.72, 0.85, Along) * Smooth(1.0, 0.9, Along));
			if (K == Beast::Dog) Out = Mix(Out, C.Back, Smooth(0.25, 0.7, Along) * 0.85);
			if (K == Beast::Boar) Out = Mix(Out, C.Dark, Smooth(0.8, 1.0, Along));
			const double Tip = K == Beast::Boar ? 1.12 : 1.03;
			Out = Mix(Out, C.Dark, Smooth(Tip - 0.08, Tip, Along));                                                    // the nose
			// the eye: a dark, wet spot on the side of the skull
			const V3 Eye{P.Skull.X + (P.Nose.X - P.Skull.X) * 0.27, 0, P.Skull.Z + P.Skull.Y * 0.30};
			const double E = std::hypot(A.X - Eye.X, A.Z - Eye.Z), R = P.Skull.Y * (K == Beast::Boar ? 0.10 : (K == Beast::Rabbit || K == Beast::Rat ? 0.20 : 0.15));
			if (std::fabs(N.Y) > 0.5) Out = Mix(Out, Paint{0.006, 0.004, 0.003, 0.06}, Smooth(R * 1.25, R * 0.85, E));
			const double Streak = 0.85 + 0.30 * Noise({A.X * 0.5, A.Y * 1.4, A.Z * 1.4});
			return Paint{Out.R * Streak, Out.G * Streak, Out.B * Streak, Out.Rough};
		};
	}

	void Antlers(Mesh& M, const Plan& P, int32_t Lod, const V3& O)
	{
		const Painter Horn = Plain({0.17, 0.125, 0.08, 0.6}, 0.25, 0.6);
		const int32_t S = Lod == 0 ? 7 : 4;
		for (const double Y : {-1.0, 1.0})
		{
			const V3 B{P.Skull.X - 2, Y * 3.4, P.Skull.Z + 6};
			Tube(M, {{B, 1.7, 1.7}, {Add(B, {-6, Y * 7, 10}), 1.45, 1.45}, {Add(B, {-8, Y * 16, 22}), 1.25, 1.25}, {Add(B, {0, Y * 22, 35}), 1.0, 1.0}, {Add(B, {8, Y * 21, 47}), 0.35, 0.35}}, S, Horn, O);
			if (Lod == 2) continue;
			Tube(M, {{Add(B, {-2, Y * 3, 4}), 1.1, 1.1}, {Add(B, {8, Y * 6, 9}), 0.8, 0.8}, {Add(B, {14, Y * 6, 16}), 0.25, 0.25}}, S, Horn, O);
			Tube(M, {{Add(B, {-8, Y * 15, 21}), 1.0, 1.0}, {Add(B, {-1, Y * 13, 30}), 0.7, 0.7}, {Add(B, {3, Y * 11, 37}), 0.25, 0.25}}, S, Horn, O);
			Tube(M, {{Add(B, {-3, Y * 20, 31}), 0.9, 0.9}, {Add(B, {-9, Y * 26, 39}), 0.6, 0.6}, {Add(B, {-10, Y * 29, 45}), 0.25, 0.25}}, S, Horn, O);
		}
	}
}

const Frame& FrameOf(Beast Kind)
{
	static const auto Build = []
	{
		std::vector<Frame> Out;
		for (int32_t I = 0; I < static_cast<int32_t>(Beast::Count); ++I)
		{
			const Plan& P = PlanOf(static_cast<Beast>(I));
			Frame F;
			F.Neck = {P.NeckLow.X, 0, P.NeckLow.Z};
			F.Tail = {P.Rump.X - P.Rump.Y * 0.85, 0, P.Rump.Z + P.Rump.Y * 0.45};
			F.Shoulder = P.Shoulder; F.Knee = P.Knee; F.Hip = P.Hip; F.Hock = P.Hock;
			F.Stand = P.Middle.Z; F.Side = P.Chest.Y / P.Flat; F.Hoof = P.Shoulder.Z;
			F.WalkStride = P.Walk; F.RunStride = P.Run; F.TailLong = P.Tail; F.TailDrop = P.TailDrop;
			Out.push_back(F);
		}
		return Out;
	};
	static const std::vector<Frame> Frames = Build();
	return Frames[static_cast<int32_t>(Kind)];
}

Mesh BeastPart(Beast Kind, Part What, int32_t Variant, int32_t Lod)
{
	const Plan& P = PlanOf(Kind);
	const Coat C = CoatOf(Kind, Variant);
	const Frame& F = FrameOf(Kind);
	const double Cell = P.Cell * Coarse(Lod);
	const int32_t S = Sides(Lod);
	const auto At = [](const V3& Q) { return V3{Q.X, 0, Q.Z}; };
	Mesh M;
	const Painter LimbLook = [C, P](const V3& A, const V3& N)
	{
		const double High = Smooth(P.Knee.Z * 1.05, P.Shoulder.Z * 0.95, A.Z);
		Paint Out = Mix(C.Limb, C.Flank, High);
		if (P.Hoofed) Out = Mix(C.Dark, Out, Smooth(P.Foot * 1.3, P.Foot * 1.7, A.Z));
		const double Streak = (0.82 + 0.36 * Noise({A.X * 0.8, A.Y * 0.8, A.Z * 0.25})) * (1.0 - 0.18 * Smooth(0.2, 0.9, N.X));
		return Paint{Out.R * Streak, Out.G * Streak, Out.B * Streak, Out.Rough};
	};

	switch (What)
	{
	case Part::Body:
	{
		const double Y = P.Shoulder.Y * 0.55;
		std::vector<Blob> B = {
			{At(P.Chest), At(P.Middle), P.Chest.Y, P.Middle.Y}, {At(P.Middle), At(P.Rump), P.Middle.Y, P.Rump.Y},
			{At(P.Withers), At(P.Chest), P.Withers.Y, P.Chest.Y * 0.8}, {At(P.Chest), At(P.NeckLow), P.Chest.Y * 0.92, P.NeckLow.Y}};
		for (const double Q : {-1.0, 1.0})  // the muscle over each leg
		{
			B.push_back({{P.Shoulder.X - 1, Q * Y, P.Shoulder.Z + P.ForeTop * 0.9}, {P.Shoulder.X, Q * P.Shoulder.Y * 0.8, P.Shoulder.Z - P.ForeTop * 0.4}, P.ForeTop * 1.05, P.ForeTop * 0.8});
			B.push_back({{P.Hip.X, Q * Y, P.Hip.Z + P.HindTop * 0.1}, {P.Hip.X + P.HindTop * 0.25, Q * P.Hip.Y * 0.8, P.Hip.Z - P.HindTop * 0.7}, P.HindTop * 0.95, P.HindTop * 0.7});
		}
		Melt(M, B, P.Flat, Cell, P.Middle.Y * 0.45, BodyLook(Kind, P, C));
		if (Kind == Beast::Boar && Lod < 2)  // bristles along the back
		{
			const Painter Hair = Plain({0.022, 0.017, 0.014}, 0.4, 0.8);
			for (int32_t I = 0; I < 15; ++I)
			{
				const double T = I / 14.0, X = 34 - 58 * T, Z = 78 + 6 * std::sin(T * 2.6) - 12 * T;
				Tube(M, {{{X, 0, Z - 5}, 3.2, 1.1}, {{X - 3, 0, Z + 2}, 2.2, 0.6}, {{X - 7, 0, Z + 6 - 2 * T}, 0.3, 0.15}}, 4, Hair);
			}
		}
		break;
	}
	case Part::Head:
	{
		const V3 O = F.Neck;
		const double Up = P.Skull.Y;
		const V3 Muzzle{P.Skull.X + (P.Nose.X - P.Skull.X) * 0.45, 0, P.Skull.Z + (P.Nose.Z - P.Skull.Z) * 0.45};
		std::vector<Blob> B = {{At(P.NeckLow), At(P.NeckHigh), P.NeckLow.Y, P.NeckHigh.Y}, {At(P.NeckHigh), At(P.Skull), P.NeckHigh.Y, Up},
			{At(P.Skull), Muzzle, Up * 0.92, (Up + P.Nose.Y) * 0.50}, {Muzzle, At(P.Nose), (Up + P.Nose.Y) * 0.50, P.Nose.Y},
			{{Muzzle.X - Up * 0.4, 0, Muzzle.Z - Up * 0.45}, {P.Nose.X - P.Nose.Y * 1.2, 0, P.Nose.Z - P.Nose.Y * 0.8}, Up * 0.42, P.Nose.Y * 0.72}};
		for (const double Q : {-1.0, 1.0}) B.push_back({{P.Skull.X + Up * 0.35, Q * Up * 0.55, P.Skull.Z + Up * 0.32}, {P.Skull.X + Up * 0.75, Q * Up * 0.5, P.Skull.Z + Up * 0.18}, Up * 0.34, Up * 0.26});  // brows
		Melt(M, B, 1.12, Cell * 0.62, Up * 0.42, HeadLook(Kind, P, C), O);
		const Painter EarLook = [C, Kind](const V3& A, const V3& N)
		{
			Paint Out = N.X > 0.2 ? Mix(C.Flank, C.Belly, 0.55) : C.Back;
			if (Kind == Beast::Fox && N.X <= 0.2) Out = C.Limb;
			const double G = 0.85 + 0.3 * Noise(Mul(A, 0.9));
			return Paint{Out.R * G, Out.G * G, Out.B * G, Out.Rough};
		};
		for (const double Q : {-1.0, 1.0})
		{
			const V3 Root{P.Skull.X - Up * 0.45, Q * Up * 0.55, P.Skull.Z + Up * 0.55};
			const bool Flop = Kind == Beast::Dog && Variant == 0;  // one kind of dog has ears that fold over
			const V3 Dir = Unit({-0.25, Q * P.EarOut, Kind == Beast::Boar ? 0.8 : 1.0});
			const V3 Mid = Add(Root, Mul(Dir, P.Ear * 0.5)), Tip = Flop ? Add(Mid, {P.Ear * 0.45, Q * P.Ear * 0.2, -P.Ear * 0.1}) : Add(Root, Mul(Dir, P.Ear));
			Tube(M, {{Root, P.EarWide * 0.22, P.EarWide * 0.38}, {Add(Root, Mul(Dir, P.Ear * 0.28)), P.EarWide * 0.13, P.EarWide * 0.52}, {Mid, P.EarWide * 0.10, P.EarWide * 0.46}, {Tip, P.EarWide * 0.03, P.EarWide * 0.06}}, std::max(4, S - 3), EarLook, O);
		}
		if (Kind == Beast::Deer && Variant == 0) Antlers(M, P, Lod, O);
		if (Kind == Beast::Boar && Lod < 2)
		{
			const Painter Ivory = Plain({0.62, 0.55, 0.42, 0.45}, 0.1);
			for (const double Q : {-1.0, 1.0}) Tube(M, {{{84, Q * 4.2, 35}, 1.1, 1.1}, {{87, Q * 7, 38}, 0.9, 0.9}, {{86, Q * 8, 43}, 0.2, 0.2}}, 6, Ivory, O);
		}
		break;
	}
	case Part::Tail:
	{
		const bool Brush = Kind == Beast::Fox, Bob = Kind == Beast::Rabbit;
		const Painter Look = [C, Kind, P](const V3& A, const V3& N)
		{
			Paint Out = Mix(C.Flank, C.Back, Smooth(-0.2, 0.8, N.Z));
			const double T = Len(A) / P.Tail;
			if (Kind == Beast::Fox) Out = Mix(Out, C.Mark, Smooth(0.74, 0.86, T));
			if (Kind == Beast::Deer || Kind == Beast::Rabbit) Out = Mix(Out, C.Mark, Smooth(0.4, -0.3, N.Z));
			if (Kind == Beast::Rat) Out = C.Mark;
			const double G = 0.82 + 0.36 * Noise(Mul(A, 0.7));
			return Paint{Out.R * G, Out.G * G, Out.B * G, Out.Rough};
		};
		std::vector<Ring> R;
		const int32_t N = Lod == 0 ? 8 : 4;
		for (int32_t I = 0; I <= N; ++I)
		{
			const double T = static_cast<double>(I) / N, Bend = P.TailDrop * (1.0 - 0.45 * T);
			const V3 Q{-P.Tail * T * std::cos(Bend), 0, -P.Tail * T * std::sin(Bend)};
			double W = P.TailRoot + (P.TailFull - P.TailRoot) * std::sin(std::min(1.0, T * 1.5) * 1.5708);
			W *= T > (Brush ? 0.7 : 0.55) ? std::max(0.12, std::sqrt(std::max(0.0, 1.0 - std::pow((T - (Brush ? 0.7 : 0.55)) / (Brush ? 0.3 : 0.45), 2.0)))) : 1.0;
			R.push_back({Q, W, W * (Kind == Beast::Deer ? 1.25 : 0.95)});
		}
		if (Bob) { Melt(M, {{{-2, 0, 0}, {-3.4, 0, 1.4}, P.TailFull, P.TailFull * 0.9}}, 1, Cell, 1, Look); break; }
		Tube(M, R, std::max(4, S - 3), Look);
		break;
	}
	case Part::ForeUpper:
	{
		const V3 O = P.Shoulder, K = P.Knee, D = Sub(K, O);
		Tube(M, {{Add(O, {-1, 0, P.ForeTop * 0.5}), P.ForeTop * 0.85, P.ForeTop * 0.45}, {Add(O, Mul(D, 0.10)), P.ForeTop, P.ForeTop * 0.58}, {Add(O, Mul(D, 0.38)), P.ForeTop * 0.66, P.ForeTop * 0.44},
			{Add(O, Mul(D, 0.7)), P.ForeKnee * 1.12, P.ForeKnee * 0.95}, {Add(O, Mul(D, 0.93)), P.ForeKnee * 1.05, P.ForeKnee}, {Add(O, Mul(D, 1.05)), P.ForeKnee * 0.8, P.ForeKnee * 0.8}}, S, LimbLook, O);
		break;
	}
	case Part::HindUpper:
	{
		const V3 O = P.Hip, H = P.Hock, D = Sub(H, O);
		const V3 Stifle = Add(O, {P.HindTop * 0.75, 0, D.Z * 0.52});
		Tube(M, {{Add(O, {-1, 0, P.HindTop * 0.45}), P.HindTop * 0.8, P.HindTop * 0.42}, {Add(O, {0, 0, D.Z * 0.12}), P.HindTop, P.HindTop * 0.52}, {Add(O, {P.HindTop * 0.38, 0, D.Z * 0.36}), P.HindTop * 0.78, P.HindTop * 0.46},
			{Stifle, P.HindTop * 0.46, P.HindTop * 0.33}, {Add(Mul(Stifle, 0.45), Mul(H, 0.55)), P.HindHock * 1.35, P.HindHock * 1.0}, {H, P.HindHock * 1.05, P.HindHock * 0.8}, {Add(H, {0, 0, -P.HindHock * 0.8}), P.HindHock * 0.7, P.HindHock * 0.62}}, S, LimbLook, O);
		break;
	}
	case Part::ForeLower:
	case Part::HindLower:
	{
		const bool Hind = What == Part::HindLower;
		const V3 O = Hind ? P.Hock : P.Knee;
		const double Top = Hind ? P.HindHock * 0.95 : P.ForeKnee * 0.95, X = O.X + (Hind ? O.Z * 0.14 : 0.0), Paw = P.Foot;
		const double Long = Kind == Beast::Rabbit && Hind ? 6.5 : (P.Hoofed ? Paw * 0.8 : Paw * 1.5);
		std::vector<Ring> R = {{O, Top, Top * 0.85}, {{O.X + (X - O.X) * 0.35, O.Y, O.Z * 0.66}, P.Cannon * 1.05, P.Cannon * 0.9}, {{X, O.Y, O.Z * 0.24 + Paw * 0.8}, P.Cannon * 1.05, P.Cannon * 0.92},
			{{X + Long * 0.1, O.Y, Paw * 1.55}, Paw * 0.95, Paw * 0.85}, {{X + Long * 0.42, O.Y, Paw * 0.85}, Paw * 1.0 + Long * 0.24, Paw * 0.98}, {{X + Long * 0.5, O.Y, 0.0}, Paw * 1.02 + Long * 0.30, Paw * 1.05}};
		Tube(M, R, S, LimbLook, O);
		break;
	}
	default: break;
	}
	return M;
}

// ------------------------------------------------------------------------------------------------ birds
namespace
{
	struct Feather
	{
		double Length, Span, Girth, Chord, Beak, Neck, TailLong;   // cm; Neck lifts the head
		Paint Back, Belly, Head, Wing, WingTip, BeakTint, Legs, Tail;
	};
	const Feather& FeatherOf(Bird K)
	{
		static const Feather All[] = {
			{21, 38, 3.2, 7.5, 2.6, 0.6, 6, {0.016, 0.016, 0.022, 0.35}, {0.020, 0.022, 0.030, 0.4}, {0.014, 0.018, 0.020, 0.3}, {0.030, 0.024, 0.020, 0.5}, {0.018, 0.015, 0.014, 0.5}, {0.30, 0.22, 0.05, 0.5}, {0.20, 0.09, 0.05, 0.6}, {0.020, 0.017, 0.017, 0.5}},
			{47, 94, 6.6, 18, 6.2, 1.2, 17, {0.0085, 0.0085, 0.0105, 0.32}, {0.0085, 0.0085, 0.0100, 0.45}, {0.0080, 0.0080, 0.0100, 0.35}, {0.0085, 0.0085, 0.0115, 0.35}, {0.0070, 0.0070, 0.0090, 0.4}, {0.010, 0.010, 0.010, 0.3}, {0.010, 0.010, 0.010, 0.5}, {0.0080, 0.0080, 0.0100, 0.4}},
			{33, 66, 5.6, 13, 2.2, 1.6, 11, {0.215, 0.235, 0.270, 0.7}, {0.235, 0.250, 0.285, 0.75}, {0.075, 0.088, 0.110, 0.45}, {0.265, 0.285, 0.315, 0.7}, {0.050, 0.055, 0.065, 0.6}, {0.035, 0.032, 0.032, 0.4}, {0.32, 0.07, 0.06, 0.6}, {0.110, 0.120, 0.140, 0.6}},
			{55, 86, 8.4, 14, 5.2, 4.2, 9, {0.140, 0.115, 0.090, 0.6}, {0.370, 0.360, 0.340, 0.7}, {0.010, 0.060, 0.030, 0.22}, {0.190, 0.165, 0.140, 0.6}, {0.075, 0.062, 0.052, 0.6}, {0.44, 0.34, 0.05, 0.4}, {0.52, 0.16, 0.03, 0.5}, {0.030, 0.026, 0.024, 0.5}}};
		return All[static_cast<int32_t>(K)];
	}
	Painter PlumageLook(Bird K, const Feather& F, double HeadX)
	{
		return [K, F, HeadX](const V3& A, const V3& N)
		{
			Paint Out = Mix(F.Belly, F.Back, Smooth(-0.35, 0.35, N.Z));
			const double T = A.X / HeadX;
			if (K == Bird::Duck) Out = Mix(Out, Paint{0.13, 0.055, 0.032, 0.65}, Smooth(0.18, 0.42, T) * Smooth(0.80, 0.70, T));        // chestnut breast
			if (K == Bird::Duck) Out = Mix(Out, Paint{0.62, 0.61, 0.58, 0.7}, Smooth(0.70, 0.735, T) * Smooth(0.80, 0.765, T));          // white collar
			if (K == Bird::Pigeon) Out = Mix(Out, Paint{0.05, 0.10, 0.075, 0.25}, Smooth(0.42, 0.62, T) * Smooth(0.86, 0.72, T));        // green neck
			Out = Mix(Out, F.Head, Smooth(0.76, 0.84, T));
			if (K == Bird::Starling) { const double Dot1 = Noise(Mul(A, 1.6)); Out = Mix(Out, Paint{0.30, 0.25, 0.17, 0.6}, Smooth(0.72, 0.82, Dot1) * 0.8); }
			const double G = 0.88 + 0.24 * Noise(Mul(A, 0.6));
			return Paint{Out.R * G, Out.G * G, Out.B * G, Out.Rough};
		};
	}
	void Eyes(Mesh& M, const V3& At, double Wide, double R)
	{
		for (const double Q : {-1.0, 1.0}) Melt(M, {{{At.X, Q * Wide, At.Z}, {At.X + R * 0.1, Q * Wide, At.Z}, R, R}}, 1, R * 0.8, 0.1, Plain({0.004, 0.004, 0.004, 0.08}, 0));
	}
	/** one wing, stretched out along +Y (Side 1) or -Y, about the shoulder */
	void WingSheet(Mesh& M, const Feather& F, double Side, int32_t Lod)
	{
		const int32_t Along = Lod == 0 ? 12 : 5, Across = Lod == 0 ? 5 : 2;
		std::vector<std::vector<V3>> G;
		for (int32_t J = 0; J <= Across; ++J)
		{
			std::vector<V3> Row;
			for (int32_t I = 0; I <= Along; ++I)
			{
				const double T = static_cast<double>(I) / Along, C = static_cast<double>(J) / Across;
				const double Lead = F.Chord * (0.42 + 0.22 * std::sin(T * 3.0) - 0.62 * T * T);
				const double Chord = F.Chord * (1.0 - 0.18 * T) * (T > 0.72 ? std::sqrt(std::max(0.03, 1.0 - std::pow((T - 0.72) / 0.29, 2.0))) : 1.0);
				// the hand's feathers part at the tip
				const double Finger = Lod == 0 && T > 0.7 && J == Across ? (I % 2 ? 0.16 : 0.0) * F.Chord : 0.0;
				Row.push_back({Lead - Chord * C + Finger, Side * T * F.Span * 0.47, F.Girth * 0.22 * std::sin(C * 2.2) * (1.0 - 0.6 * T)});
			}
			G.push_back(Row);
		}
		Sheet(M, G, [F](const V3& A, const V3& N)
		{
			const double T = std::fabs(A.Y) / (F.Span * 0.47);
			Paint Out = Mix(F.Wing, F.WingTip, Smooth(0.55, 0.85, T));
			if (N.Z < 0) Out = Mix(Out, F.Belly, 0.35);
			const double Barb = 0.86 + 0.28 * Noise({A.X * 0.25, A.Y * 1.1, 0});
			return Paint{Out.R * Barb, Out.G * Barb, Out.B * Barb, Out.Rough};
		});
	}
	void TailFan(Mesh& M, const Feather& F, const V3& Root, double Spread, double Drop, int32_t Lod)
	{
		std::vector<std::vector<V3>> G;
		const int32_t N = Lod == 0 ? 6 : 2;
		for (int32_t J = 0; J <= 2; ++J)
		{
			std::vector<V3> Row;
			for (int32_t I = 0; I <= N; ++I)
			{
				const double A = (static_cast<double>(I) / N - 0.5) * Spread, R = F.TailLong * J / 2.0 * (1.0 - 0.10 * std::fabs(A)), W = F.Girth * 0.5 * (static_cast<double>(I) / N - 0.5) * 2.0;
				Row.push_back({Root.X - R * std::cos(A) * std::cos(Drop), W + R * std::sin(A), Root.Z - R * std::sin(Drop)});
			}
			G.push_back(Row);
		}
		Sheet(M, G, Plain(F.Tail, 0.25, 0.5));
	}
}

V3 WingJoint(Bird Kind)
{
	const Feather& F = FeatherOf(Kind);
	return {F.Length * 0.10, F.Girth * 0.62, F.Girth * 0.35};
}

Mesh BirdShape(Bird Kind, BirdPart What, int32_t Lod)
{
	const Feather& F = FeatherOf(Kind);
	const double G = F.Girth, L = F.Length, Cell = G * (Lod == 0 ? 0.17 : (Lod == 1 ? 0.34 : 0.7));
	Mesh M;
	if (What == BirdPart::LeftWing || What == BirdPart::RightWing) { WingSheet(M, F, What == BirdPart::LeftWing ? 1.0 : -1.0, Lod); return M; }
	const bool Rest = What == BirdPart::Folded;
	const bool Afloat = Rest && Kind == Bird::Duck;
	// flying: stretched level about the middle. At rest: tipped up on its legs, about the ground (a duck: about the water line)
	const double Up = Rest ? (Afloat ? G * 0.30 : G * 2.0) : 0, Tip = Rest && !Afloat ? 0.42 : 0.03, Lift = Rest ? F.Neck + G * 0.55 : F.Neck * 0.25;
	const auto On = [&](double X, double Z) { return V3{X * std::cos(Tip) - Z * std::sin(Tip), 0, Up + X * std::sin(Tip) + Z * std::cos(Tip)}; };
	const V3 Breast = On(L * 0.10, 0), Mid = On(-L * 0.08, 0), Vent = On(-L * 0.27, G * 0.1), Nape = Add(On(L * 0.25, G * 0.25), {Rest ? -G * 0.2 : 0, 0, Lift * 0.55}), Head = Add(On(L * (Rest ? 0.28 : 0.36), G * 0.3), {0, 0, Lift});
	const double Hr = G * (Kind == Bird::Duck ? 0.52 : 0.56);
	Melt(M, {{Breast, Mid, G, G * 0.97}, {Mid, Vent, G * 0.97, G * 0.40}, {Breast, Nape, G * 0.86, Hr * 0.86}, {Nape, Head, Hr * 0.86, Hr}, {Head, Add(Head, {Hr * 0.7, 0, -Hr * 0.15}), Hr * 0.9, Hr * 0.42}},
		Kind == Bird::Duck ? 0.92 : 1.08, Cell, G * 0.45, PlumageLook(Kind, F, Head.X + Hr * 0.4));
	const V3 Bill = Add(Head, {Hr * 0.75, 0, -Hr * 0.12});
	if (Kind == Bird::Duck) Tube(M, {{Bill, 1.3, 1.5}, {Add(Bill, {F.Beak * 0.5, 0, -0.9}), 0.7, 1.45}, {Add(Bill, {F.Beak, 0, -1.2}), 0.35, 1.6}}, 6, Plain(F.BeakTint, 0.05));
	else Tube(M, {{Bill, Hr * 0.30, Hr * 0.26}, {Add(Bill, {F.Beak * 0.6, 0, -Hr * 0.06}), Hr * 0.21, Hr * 0.16}, {Add(Bill, {F.Beak, 0, -Hr * 0.22}), Hr * 0.04, Hr * 0.03}}, 6, Plain(F.BeakTint, 0.05));
	if (Lod == 0) Eyes(M, Add(Head, {Hr * 0.35, 0, Hr * 0.18}), Hr * 0.82, Hr * 0.17);
	TailFan(M, F, Add(Vent, {G * 0.15, 0, 0}), Rest ? 0.35 : 1.0, Rest ? (Afloat ? -0.25 : -Tip + 0.75) : 0.02, Lod);
	if (Rest)
	{
		const Painter Closed = [F, L](const V3& A, const V3&) { const Paint Out = Mix(F.WingTip, F.Wing, Smooth(-L * 0.42, -L * 0.16, A.X)); const double Q = 0.8 + 0.4 * Noise({A.X * 0.35, A.Y, A.Z * 1.4}); return Paint{Out.R * Q, Out.G * Q, Out.B * Q, Out.Rough}; };
		for (const double Q : {-1.0, 1.0})
		{
			const V3 A = On(L * 0.13, G * 0.25), B = On(-L * 0.40, G * 0.38);
			Melt(M, {{{A.X, Q * G * 0.72, A.Z}, {(A.X + B.X) / 2, Q * G * 0.70, (A.Z + B.Z) / 2}, G * 0.36, G * 0.42}, {{(A.X + B.X) / 2, Q * G * 0.70, (A.Z + B.Z) / 2}, {B.X, Q * G * 0.20, B.Z}, G * 0.42, G * 0.12}}, 1, Cell * 1.1, G * 0.2, Closed);
			if (!Afloat && Lod < 2)
			{
				const V3 Hip = On(-L * 0.02, -G * 0.7);
				Tube(M, {{{Hip.X, Q * G * 0.4, Hip.Z + G * 0.3}, G * 0.26, G * 0.22}, {{Hip.X - G * 0.12, Q * G * 0.42, G * 0.75}, G * 0.10, G * 0.10}, {{Hip.X + G * 0.1, Q * G * 0.45, G * 0.10}, G * 0.075, G * 0.075}, {{Hip.X + G * 0.55, Q * G * 0.5, 0.05}, G * 0.05, G * 0.18}}, 5, Plain(F.Legs, 0.1));
			}
		}
	}
	return M;
}
}
