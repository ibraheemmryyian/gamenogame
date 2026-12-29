#include "Z1Gesture.h"

namespace z1::player
{
	namespace
	{
		using E = GestureEase;

		/** a key: first person grip, its rotation, left hand; third person hands and tool; torso; camera */
		struct GestureShape
		{
			Vec3 grip, rot, left, handR, handL, tool;
		};
		struct GestureBody
		{
			double lean, twist, dip, camPitch, camYaw, camRoll, camDrop, carry;
		};
		GestureKey At(double t, E ease, const GestureShape& s, const GestureBody& b)
		{
			GesturePose p;
			p.grip = s.grip; p.rot = s.rot; p.left = s.left; p.handR = s.handR; p.handL = s.handL; p.tool = s.tool;
			p.lean = b.lean; p.twist = b.twist; p.dip = b.dip; p.camPitch = b.camPitch; p.camYaw = b.camYaw;
			p.camRoll = b.camRoll; p.camDrop = b.camDrop; p.carry = b.carry;
			return { t, p, ease };
		}

		std::vector<GestureDef> Build()
		{
			std::vector<GestureDef> all(static_cast<size_t>(GestureKind::Count));
			auto set = [&all](GestureKind k) -> GestureDef& { return all[static_cast<size_t>(k)]; };

			// felling: the axe goes out to the right and comes round level into the trunk, then has to be worked free
			{
				GestureDef& g = set(GestureKind::Fell);
				const GestureShape wind{ { .36, -.12, -.30 }, { .35, -1.15, 1.45 }, { .05, -.18, -.36 }, { .38, 1.22, -.12 }, { .14, 1.20, .05 }, { .25, -2.0, 1.45 } };
				const GestureShape bite{ { .06, -.14, -.50 }, { .12, .45, 1.45 }, { -.12, -.18, -.46 }, { .06, 1.08, .46 }, { -.12, 1.06, .40 }, { .05, .30, 1.45 } };
				const GestureShape wrench{ { .10, -.15, -.47 }, { .20, .30, 1.30 }, { -.09, -.18, -.44 }, { .10, 1.08, .42 }, { -.09, 1.06, .37 }, { .12, .15, 1.30 } };
				g.keys = {
					At(.30, E::Smooth, wind, { .05, .75, .06, .8, 3.5, -1.5, .01, 0 }),
					At(.45, E::In, bite, { .22, -.35, .11, -1.2, -3.0, 1.8, .03, 0 }),
					At(.60, E::Linear, bite, { .22, -.35, .11, -.8, -2.5, 1.4, .03, 0 }),
					At(.74, E::Out, wrench, { .16, -.12, .07, -.2, -1.0, .5, .02, 0 }),
				};
				g.sounds = { { .30, "swing_heavy" } };
				g.seconds = 1.0; g.impact = .45; g.hitStop = .07; g.kick = 1.0; g.leftOnTool = true; g.tool = "axe";
			}
			// splitting: both hands high over the head, straight down the grain
			{
				GestureDef& g = set(GestureKind::Split);
				const GestureShape high{ { .09, .02, -.33 }, { 2.15, .08, 3.14 }, { -.02, -.04, -.33 }, { .08, 1.92, .02 }, { -.06, 1.90, .06 }, { 2.3, 0, 3.14 } };
				const GestureShape low{ { .03, -.14, -.52 }, { -.28, .10, 3.14 }, { -.07, -.25, -.42 }, { .06, .80, .52 }, { -.08, .80, .47 }, { -.6, 0, 3.14 } };
				g.keys = {
					At(.34, E::Smooth, high, { -.12, 0, 0, 3.5, 0, 0, -.02, 0 }),
					At(.48, E::In, low, { .55, 0, .22, -5.5, 0, 0, .09, 0 }),
					At(.66, E::Linear, low, { .55, 0, .22, -4.5, 0, 0, .09, 0 }),
				};
				g.sounds = { { .34, "swing_heavy" } };
				g.seconds = 1.0; g.impact = .48; g.hitStop = .08; g.kick = 1.25; g.leftOnTool = true; g.tool = "axe";
			}
			// cutting a length off: a slanted chop from the right shoulder
			{
				GestureDef& g = set(GestureKind::CrossCut);
				const GestureShape up{ { .29, -.01, -.29 }, { 1.75, -.55, .75 }, { .07, -.12, -.33 }, { .30, 1.66, -.02 }, { .12, 1.58, .08 }, { 1.9, -.8, .8 } };
				const GestureShape down{ { .00, -.18, -.50 }, { .12, .45, .85 }, { -.14, -.24, -.42 }, { -.02, .86, .50 }, { -.17, .88, .43 }, { -.35, .5, .9 } };
				g.keys = {
					At(.32, E::Smooth, up, { -.05, .45, 0, 2.0, 2.0, -1.0, 0, 0 }),
					At(.46, E::In, down, { .45, -.25, .16, -3.5, -2.0, 1.5, .06, 0 }),
					At(.62, E::Linear, down, { .45, -.25, .16, -2.8, -1.5, 1.2, .06, 0 }),
				};
				g.sounds = { { .32, "swing_mid" } };
				g.seconds = 1.0; g.impact = .46; g.hitStop = .06; g.kick = .85; g.leftOnTool = true; g.tool = "axe";
			}
			// sharpening: short strokes down the point while the other hand holds the log
			{
				GestureDef& g = set(GestureKind::Whittle);
				const GestureShape back{ { .18, -.12, -.36 }, { .75, .55, .5 }, { -.13, -.21, -.43 }, { .24, 1.22, .24 }, { -.16, .92, .42 }, { .6, .6, .5 } };
				const GestureShape down{ { .02, -.22, -.48 }, { -.25, .75, .5 }, { -.13, -.21, -.43 }, { .03, .93, .48 }, { -.16, .92, .42 }, { -.4, .8, .5 } };
				g.keys = {
					At(.18, E::Smooth, back, { .35, 0, .14, -7.0, 0, 0, .06, 0 }),
					At(.36, E::In, down, { .42, -.1, .16, -8.5, -.5, .5, .07, 0 }),
					At(.58, E::Out, back, { .35, 0, .14, -7.0, 0, 0, .06, 0 }),
					At(.76, E::In, down, { .42, -.1, .16, -8.5, -.5, .5, .07, 0 }),
				};
				g.sounds = { { .76, "chop" } };
				g.seconds = 1.0; g.impact = .36; g.hitStop = .03; g.kick = .35; g.tool = "axe";
			}
			// opening a doorway or a window in a wall: level blows at chest height
			{
				GestureDef& g = set(GestureKind::Cleave);
				const GestureShape wind{ { .33, -.07, -.29 }, { .90, -.85, 1.15 }, { .07, -.15, -.34 }, { .34, 1.40, -.06 }, { .12, 1.36, .08 }, { .9, -1.5, 1.2 } };
				const GestureShape bite{ { .07, -.12, -.52 }, { .10, .35, 1.25 }, { -.11, -.16, -.47 }, { .07, 1.26, .47 }, { -.11, 1.23, .41 }, { .05, .25, 1.3 } };
				g.keys = {
					At(.30, E::Smooth, wind, { 0, .55, .02, .8, 2.5, -1.0, 0, 0 }),
					At(.45, E::In, bite, { .14, -.25, .05, -1.2, -2.2, 1.2, .01, 0 }),
					At(.62, E::Linear, bite, { .14, -.25, .05, -.9, -1.8, 1.0, .01, 0 }),
				};
				g.sounds = { { .30, "swing_heavy" } };
				g.seconds = 1.0; g.impact = .45; g.hitStop = .07; g.kick = .9; g.leftOnTool = true; g.tool = "axe";
			}
			// anyone else's blow, one handed: seen on other people
			{
				GestureDef& g = set(GestureKind::Strike);
				const GestureShape up{ { .28, -.03, -.30 }, { 1.6, -.4, -.6 }, { -.18, -.18, -.40 }, { .38, 1.62, -.04 }, { -.14, 1.18, .30 }, { 1.9, -.6, 0 } };
				const GestureShape down{ { -.06, -.20, -.50 }, { .1, .6, .7 }, { -.18, -.20, -.38 }, { -.06, 1.00, .52 }, { -.20, 1.10, .24 }, { -.3, .7, .4 } };
				g.keys = {
					At(.28, E::Smooth, up, { -.05, .5, 0, 1.0, 1.5, -1.0, 0, 0 }),
					At(.45, E::In, down, { .3, -.35, .06, -2.0, -2.0, 1.0, .02, 0 }),
					At(.60, E::Linear, down, { .3, -.35, .06, -1.5, -1.5, .8, .02, 0 }),
				};
				g.seconds = .65; g.impact = .45; g.hitStop = .03; g.kick = .4; g.useLeft = false;
			}
			// one blow of the hammer; the left hand holds the work
			{
				GestureDef& g = set(GestureKind::Hammer);
				const GestureShape up{ { .19, -.07, -.36 }, { 1.65, .15, -.2 }, { -.12, -.17, -.50 }, { .24, 1.48, .26 }, { -.16, 1.12, .48 }, { 1.7, 0, 0 } };
				const GestureShape hit{ { .09, -.15, -.53 }, { .12, .25, -.2 }, { -.12, -.17, -.50 }, { .08, 1.14, .52 }, { -.16, 1.12, .48 }, { .05, .2, 0 } };
				g.keys = {
					At(.28, E::Smooth, up, { .08, .2, .02, .5, 0, 0, 0, 0 }),
					At(.46, E::In, hit, { .20, -.08, .05, -1.0, 0, .3, .01, 0 }),
					At(.60, E::Out, hit, { .18, -.05, .04, -.6, 0, .2, .01, 0 }),
				};
				g.seconds = .45; g.impact = .46; g.hitStop = .03; g.kick = .45; g.tool = "hammer";
			}
			// laying a piece: heave it off the shoulder with both hands and set it where the ghost stands
			{
				GestureDef& g = set(GestureKind::Lay);
				const GestureShape lift{ { .25, -.01, -.33 }, { .5, .2, 0 }, { -.06, -.10, -.42 }, { .30, 1.60, .18 }, { -.05, 1.52, .36 }, { 0, 0, 0 } };
				const GestureShape set_{ { .17, -.21, -.56 }, { -.2, .1, 0 }, { -.17, -.21, -.56 }, { .22, .92, .56 }, { -.22, .92, .56 }, { 0, 0, 0 } };
				g.keys = {
					At(.18, E::Smooth, lift, { -.05, .25, 0, .8, 1.0, -1.0, 0, 0 }),
					At(.56, E::In, set_, { .55, -.05, .20, -4.0, 0, .6, .09, 0 }),
					At(.72, E::Linear, set_, { .50, 0, .17, -3.0, 0, .3, .07, 0 }),
				};
				g.sounds = { { .10, "loot" } };
				g.seconds = .6; g.impact = .56; g.hitStop = .02; g.kick = .55; g.hideItem = true;
			}
			// shouldering a log: get both hands under it, then drive it up with the knees
			{
				GestureDef& g = set(GestureKind::Shoulder);
				const GestureShape reach{ { .16, -.29, -.47 }, { -.3, .1, 0 }, { -.18, -.29, -.47 }, { .22, .34, .50 }, { -.22, .34, .50 }, { 0, 0, 0 } };
				const GestureShape hoist{ { .27, -.10, -.38 }, { .3, .15, 0 }, { -.02, -.16, -.42 }, { .32, 1.20, .28 }, { .00, 1.14, .38 }, { 0, 0, 0 } };
				const GestureShape up{ { .30, .00, -.29 }, { .5, .1, 0 }, { -.10, -.24, -.38 }, { .30, 1.60, .14 }, { -.18, 1.02, .24 }, { 0, 0, 0 } };
				g.keys = {
					At(.28, E::Smooth, reach, { .80, -.1, .48, -12.0, 0, .8, .30, 1.0 }),
					At(.40, E::Linear, reach, { .80, -.1, .48, -12.0, 0, .8, .31, .95 }),
					At(.66, E::Smooth, hoist, { .25, .15, .16, -2.5, 1.5, -1.5, .10, .35 }),
					At(.84, E::Out, up, { -.04, .1, .02, 1.2, 0, -2.0, .02, 0 }),
				};
				g.seconds = .72; g.impact = .84; g.kick = .5; g.hideItem = true;
			}
			// setting the load down: shrug it forward off the shoulder
			{
				GestureDef& g = set(GestureKind::Drop);
				const GestureShape tip{ { .28, -.03, -.40 }, { .3, -.1, 0 }, { -.08, -.20, -.40 }, { .34, 1.52, .36 }, { -.14, 1.05, .30 }, { 0, 0, 0 } };
				const GestureShape off{ { .26, -.24, -.54 }, { -.4, -.1, 0 }, { -.16, -.27, -.44 }, { .30, .84, .52 }, { -.22, .86, .34 }, { 0, 0, 0 } };
				g.keys = {
					At(.25, E::Smooth, tip, { .05, .25, .02, .5, 1.0, -1.2, 0, 0 }),
					At(.62, E::In, off, { .35, -.2, .10, -3.0, -.8, 1.0, .05, 0 }),
				};
				g.seconds = .5; g.impact = .62; g.kick = .3; g.hideItem = true;
			}
			// throwing it: back, then the whole body behind it
			{
				GestureDef& g = set(GestureKind::Throw);
				const GestureShape back{ { .34, -.02, -.22 }, { .9, -.3, 0 }, { .02, -.10, -.34 }, { .36, 1.58, -.22 }, { .10, 1.46, .12 }, { 0, 0, 0 } };
				const GestureShape away{ { .10, -.10, -.66 }, { -.1, .2, 0 }, { -.14, -.16, -.55 }, { .14, 1.30, .72 }, { -.18, 1.18, .52 }, { 0, 0, 0 } };
				g.keys = {
					At(.30, E::Smooth, back, { -.15, .55, .04, 2.0, 2.5, -2.0, 0, 0 }),
					At(.52, E::In, away, { .45, -.35, .10, -3.5, -2.0, 2.0, .04, 0 }),
					At(.68, E::Out, away, { .38, -.25, .08, -2.0, -1.2, 1.2, .03, 0 }),
				};
				g.sounds = { { .34, "swing_mid" } };
				g.seconds = .55; g.impact = .52; g.kick = .6; g.hideItem = true;
			}
			// taking a piece back out of the wall: grip, pull, swing it up
			{
				GestureDef& g = set(GestureKind::TakeBack);
				const GestureShape grip{ { .18, -.14, -.58 }, { 0, 0, 0 }, { -.18, -.15, -.58 }, { .24, 1.18, .60 }, { -.24, 1.16, .60 }, { 0, 0, 0 } };
				const GestureShape pull{ { .24, -.16, -.36 }, { .3, .1, 0 }, { -.08, -.20, -.38 }, { .30, 1.14, .24 }, { -.10, 1.10, .30 }, { 0, 0, 0 } };
				const GestureShape up{ { .30, .00, -.29 }, { .5, .1, 0 }, { -.10, -.24, -.38 }, { .30, 1.60, .14 }, { -.18, 1.02, .24 }, { 0, 0, 0 } };
				g.keys = {
					At(.26, E::Smooth, grip, { .25, -.1, .06, -1.0, 0, 0, .03, 1.1 }),
					At(.56, E::Smooth, pull, { -.10, .15, .08, 1.5, 1.0, -1.2, .03, .45 }),
					At(.82, E::Out, up, { -.02, .08, .02, .5, 0, -1.6, .01, 0 }),
				};
				g.sounds = { { .28, "loot" } };
				g.seconds = .65; g.impact = .82; g.kick = .4; g.hideItem = true;
			}
			// marking out a blueprint
			{
				GestureDef& g = set(GestureKind::MarkOut);
				const GestureShape out{ { .12, -.18, -.55 }, { -.25, .15, 0 }, { -.16, -.20, -.48 }, { .16, .96, .58 }, { -.20, .90, .46 }, { 0, 0, 0 } };
				g.keys = {
					At(.34, E::Smooth, out, { .35, 0, .12, -3.0, 0, 0, .04, 0 }),
					At(.66, E::Linear, out, { .35, 0, .12, -3.0, 0, 0, .04, 0 }),
				};
				g.sounds = { { .34, "pencil" } };
				g.seconds = .55; g.hideItem = true;
			}
			// eating, drinking, bandaging: seen on other people (your own has the view model's)
			{
				GestureDef& g = set(GestureKind::Eat);
				const GestureShape mouth{ { .02, -.07, -.16 }, { .9, 0, 0 }, { -.15, -.20, -.35 }, { .06, 1.52, .24 }, { -.16, 1.10, .26 }, { .9, 0, 0 } };
				g.keys = {
					At(.22, E::Smooth, mouth, { -.05, 0, 0, 0, 0, 0, 0, 0 }),
					At(.80, E::Linear, mouth, { -.05, 0, 0, 0, 0, 0, 0, 0 }),
				};
				g.seconds = 1.2; g.useLeft = false;
			}
			// crafting: head down over your hands: hold, turn, knock home. A loop for as long as the server works
			{
				GestureDef& g = set(GestureKind::Craft);
				const GestureShape hold{ { .09, -.16, -.41 }, { .35, .7, -.3 }, { -.09, -.16, -.41 }, { .13, .86, .42 }, { -.13, .86, .42 }, { .2, .6, 0 } };
				const GestureShape turn{ { .05, -.14, -.39 }, { .55, .95, .5 }, { -.11, -.18, -.40 }, { .09, .92, .40 }, { -.14, .82, .43 }, { .5, .9, .6 } };
				const GestureShape lift{ { .14, -.09, -.38 }, { 1.2, .5, -.2 }, { -.09, -.17, -.42 }, { .20, 1.08, .36 }, { -.12, .85, .43 }, { 1.3, .4, 0 } };
				const GestureShape knock{ { .05, -.18, -.43 }, { .05, .8, -.2 }, { -.08, -.17, -.42 }, { .06, .82, .45 }, { -.11, .84, .43 }, { .0, .7, 0 } };
				const GestureBody head{ .34, 0, .30, -9.0, 0, 0, .13, 0 };
				const GestureBody over{ .38, -.08, .31, -9.6, -.6, .5, .14, 0 };
				g.keys = {
					At(.00, E::Smooth, hold, head),
					At(.25, E::Smooth, turn, over),
					At(.50, E::Smooth, hold, head),
					At(.68, E::Out, lift, head),
					At(.80, E::In, knock, over),
					At(1.0, E::Smooth, hold, head),
				};
				g.sounds = { { .22, "loot" } };
				g.seconds = 1.1; g.impact = .80; g.kick = .12; g.loop = true; g.hideItem = true;
			}
			// a knife or a blade: drawn back to the right shoulder and cut across. Lands where the fight's own
			// camera shove does (Z1Feel)
			{
				GestureDef& g = set(GestureKind::Slash);
				const GestureShape wind{ { .30, -.07, -.34 }, { .9, -.9, 1.2 }, { -.18, -.20, -.38 }, { .42, 1.38, .08 }, { -.20, 1.05, .28 }, { .8, -1.2, 1.2 } };
				const GestureShape cut{ { -.10, -.18, -.48 }, { 0, .7, 1.3 }, { -.18, -.20, -.38 }, { -.14, 1.12, .50 }, { -.22, 1.05, .22 }, { -.1, 1.0, 1.3 } };
				g.keys = {
					At(.22, E::Smooth, wind, { 0, .45, 0, .6, 1.0, -.8, 0, 0 }),
					At(.43, E::In, cut, { .14, -.4, .02, -.8, -1.5, 1.0, .01, 0 }),
					At(.60, E::Linear, cut, { .14, -.4, .02, -.6, -1.0, .8, .01, 0 }),
				};
				g.seconds = .52; g.impact = .43; g.hitStop = .02; g.kick = .25; g.useLeft = false;
			}
			// bare hands: chin down, the right fist straight out from the hip and back
			{
				GestureDef& g = set(GestureKind::Punch);
				const GestureShape wind{ { .24, -.20, -.30 }, { 0, 0, 0 }, { -.20, -.20, -.40 }, { .28, 1.22, .04 }, { -.14, 1.32, .26 }, { 0, 0, 0 } };
				const GestureShape out{ { .04, -.14, -.62 }, { 0, .15, 0 }, { -.20, -.22, -.34 }, { .04, 1.42, .66 }, { -.16, 1.32, .22 }, { 0, 0, 0 } };
				g.keys = {
					At(.26, E::Smooth, wind, { .04, .30, .02, .4, .5, -.4, 0, 0 }),
					At(.45, E::In, out, { .18, -.45, .04, -.6, -1.0, .8, .01, 0 }),
					At(.58, E::Linear, out, { .18, -.45, .04, -.4, -.8, .6, .01, 0 }),
				};
				g.seconds = .5; g.impact = .45; g.hitStop = .02; g.kick = .25;
			}
			// searching: down on your haunches, both hands turning things over
			{
				GestureDef& g = set(GestureKind::Search);
				const GestureShape one{ { .14, -.24, -.46 }, { -.4, .3, 0 }, { -.12, -.28, -.44 }, { .18, .52, .50 }, { -.14, .44, .50 }, { 0, 0, 0 } };
				const GestureShape two{ { .06, -.28, -.48 }, { -.5, -.2, .4 }, { -.18, -.22, -.48 }, { .05, .43, .54 }, { -.24, .54, .48 }, { 0, 0, 0 } };
				const GestureBody a{ .55, .10, .42, -14.0, .8, -.6, .30, 0 };
				const GestureBody b{ .58, -.12, .43, -15.0, -.8, .6, .31, 0 };
				g.keys = {
					At(.18, E::Smooth, one, a),
					At(.36, E::Smooth, two, b),
					At(.54, E::Smooth, one, a),
					At(.72, E::Smooth, two, b),
					At(.84, E::Smooth, one, a),
				};
				g.sounds = { { .24, "loot" }, { .62, "loot" } };
				g.seconds = 1.5; g.hideItem = true;
			}
			// picking something off the ground: a quick dip, a hand out, up again
			{
				GestureDef& g = set(GestureKind::PickUp);
				const GestureShape down{ { .10, -.28, -.52 }, { -.5, 0, 0 }, { -.22, -.30, -.40 }, { .20, .42, .52 }, { -.26, .78, .20 }, { 0, 0, 0 } };
				g.keys = {
					At(.42, E::Out, down, { .55, .10, .30, -10.0, 0, -.5, .22, 0 }),
					At(.56, E::Linear, down, { .55, .10, .30, -10.0, 0, -.5, .22, 0 }),
				};
				g.seconds = .6; g.impact = .45; g.kick = .06; g.hideItem = true; g.useLeft = false;
			}
			// a door, a lever: the free hand out flat and lean into it
			{
				GestureDef& g = set(GestureKind::Push);
				const GestureShape ready{ { .20, -.24, -.42 }, { 0, 0, 0 }, { -.16, -.14, -.40 }, { .27, .95, .05 }, { -.20, 1.20, .30 }, { -.35, 0, 0 } };
				const GestureShape out{ { .20, -.24, -.42 }, { 0, 0, 0 }, { -.08, -.08, -.66 }, { .27, .95, .05 }, { -.12, 1.25, .66 }, { -.35, 0, 0 } };
				g.keys = {
					At(.30, E::Smooth, ready, { .05, .08, 0, 0, 0, 0, 0, 0 }),
					At(.52, E::In, out, { .16, .22, .01, -.8, -.4, .3, .01, 0 }),
					At(.66, E::Linear, out, { .16, .22, .01, -.6, -.3, .2, .01, 0 }),
				};
				g.seconds = .55; g.impact = .52; g.kick = .15; g.keepRight = true;
			}
			// pulling something down: jam the claw in, strain, then it gives
			{
				GestureDef& g = set(GestureKind::Pry);
				const GestureShape jam{ { .06, -.20, -.52 }, { .1, .4, .4 }, { -.10, -.20, -.46 }, { .10, 1.05, .50 }, { -.08, 1.05, .48 }, { .1, .5, 0 } };
				const GestureShape heave{ { .22, -.12, -.36 }, { .9, -.2, .2 }, { .02, -.14, -.40 }, { .28, 1.25, .20 }, { .04, 1.20, .36 }, { 1.2, -.2, 0 } };
				g.keys = {
					At(.24, E::Smooth, jam, { .28, -.20, .10, -4.0, -1.0, .8, .04, 0 }),
					At(.48, E::Linear, jam, { .34, -.26, .13, -5.0, -1.4, 1.2, .05, 0 }),
					At(.66, E::Out, heave, { -.10, .35, .02, 3.5, 2.5, -2.0, -.01, 0 }),
					At(.76, E::Linear, heave, { -.08, .30, .02, 2.5, 2.0, -1.5, -.01, 0 }),
				};
				g.sounds = { { .30, "swing_mid" } };
				g.seconds = .9; g.impact = .60; g.hitStop = .05; g.kick = .9; g.leftOnTool = true; g.tool = "hammer";
			}
			// butchering: on your haunches, the knife drawn back and along while the other hand holds
			{
				GestureDef& g = set(GestureKind::Butcher);
				const GestureShape back{ { .12, -.26, -.46 }, { -.5, .7, .3 }, { -.10, -.30, -.46 }, { .17, .52, .44 }, { -.12, .42, .52 }, { -.5, .8, 0 } };
				const GestureShape drawn{ { .02, -.30, -.52 }, { -.65, .35, .3 }, { -.10, -.30, -.46 }, { .04, .40, .58 }, { -.12, .42, .52 }, { -.65, .4, 0 } };
				const GestureBody a{ .54, .08, .42, -15.0, .5, -.4, .30, 0 };
				const GestureBody b{ .60, -.10, .43, -16.0, -.5, .4, .32, 0 };
				g.keys = { At(.0, E::Smooth, back, a), At(.5, E::Smooth, drawn, b), At(1.0, E::Smooth, back, a) };
				g.seconds = .8; g.impact = .5; g.kick = .08; g.loop = true; g.tool = "knife";
			}
			// binding a wound: the right hand goes round and round the left forearm
			{
				GestureDef& g = set(GestureKind::Wrap);
				const GestureShape one{ { .02, -.16, -.40 }, { 0, .9, 0 }, { -.08, -.18, -.40 }, { .07, 1.22, .30 }, { -.08, 1.12, .34 }, { 0, .9, 0 } };
				const GestureShape two{ { -.06, -.09, -.37 }, { .2, 1.0, .2 }, { -.08, -.18, -.40 }, { -.06, 1.28, .36 }, { -.08, 1.12, .34 }, { .2, 1.0, 0 } };
				const GestureShape three{ { -.13, -.19, -.40 }, { -.2, .8, -.2 }, { -.08, -.18, -.40 }, { -.15, 1.10, .36 }, { -.08, 1.12, .34 }, { -.2, .8, 0 } };
				const GestureBody head{ .20, 0, 0, -7.0, 0, 0, .02, 0 };
				g.keys = { At(.0, E::Smooth, one, head), At(.33, E::Linear, two, head), At(.66, E::Linear, three, head), At(1.0, E::Linear, one, head) };
				g.sounds = { { .2, "loot" } };
				g.seconds = .9; g.loop = true;
			}
			// lobbing something: arm right back, then over the top
			{
				GestureDef& g = set(GestureKind::Lob);
				const GestureShape wind{ { .34, -.02, -.22 }, { 1.1, -.3, 0 }, { -.20, -.16, -.50 }, { .36, 1.70, -.18 }, { -.20, 1.36, .40 }, { 1.2, 0, 0 } };
				const GestureShape over{ { .06, -.08, -.70 }, { -.2, .1, 0 }, { -.28, -.36, -.34 }, { .12, 1.52, .64 }, { -.30, 1.02, .12 }, { -.2, 0, 0 } };
				const GestureShape after{ { -.04, -.34, -.50 }, { -.9, .2, 0 }, { -.28, -.36, -.34 }, { -.08, .98, .46 }, { -.30, 1.00, .08 }, { -.9, 0, 0 } };
				g.keys = {
					At(.28, E::Smooth, wind, { -.12, .45, 0, 2.0, 2.0, -1.5, -.01, 0 }),
					At(.52, E::In, over, { .22, -.35, .03, -2.0, -2.0, 1.5, .03, 0 }),
					At(.70, E::Out, after, { .30, -.45, .05, -3.0, -2.5, 1.8, .04, 0 }),
				};
				g.seconds = .72; g.impact = .50; g.kick = .35; // the throw is already heard
			}
			// fitting a part to a gun: both hands close in, a twist, a click
			{
				GestureDef& g = set(GestureKind::Fit);
				const GestureShape line{ { .08, -.16, -.40 }, { .1, .9, 0 }, { -.07, -.16, -.40 }, { .11, 1.14, .36 }, { -.11, 1.14, .36 }, { 0, .9, 0 } };
				const GestureShape twist{ { .04, -.16, -.40 }, { .1, .9, .9 }, { -.04, -.16, -.40 }, { .05, 1.14, .36 }, { -.06, 1.14, .36 }, { 0, .9, .9 } };
				const GestureBody head{ .24, 0, .02, -9.0, 0, 0, .03, 0 };
				g.keys = { At(.20, E::Smooth, line, head), At(.45, E::In, twist, head), At(.62, E::Smooth, line, head), At(.82, E::In, twist, head) };
				g.sounds = { { .45, "light" }, { .82, "light" } };
				g.seconds = 1.1; g.impact = .82; g.kick = .12;
			}
			// shaping wood on a block, for as long as the recipe takes
			{
				GestureDef& g = set(GestureKind::Hew);
				const GestureShape up{ { .27, -.04, -.30 }, { 1.6, -.5, .75 }, { .06, -.14, -.34 }, { .28, 1.38, .04 }, { .10, 1.30, .14 }, { 1.7, -.7, .8 } };
				const GestureShape down{ { .02, -.24, -.50 }, { .05, .35, .85 }, { -.13, -.30, -.42 }, { .02, .66, .52 }, { -.15, .68, .46 }, { -.5, .4, .9 } };
				const GestureBody high{ .12, .25, .16, -4.0, .8, -.6, .06, 0 };
				const GestureBody low{ .48, -.18, .28, -9.0, -.8, .8, .13, 0 };
				g.keys = {
					At(.0, E::Smooth, up, high), At(.34, E::Smooth, up, high), At(.55, E::In, down, low),
					At(.70, E::Linear, down, low), At(1.0, E::Smooth, up, high),
				};
				g.sounds = { { .34, "swing_mid" } };
				g.seconds = 1.1; g.impact = .55; g.kick = .6; g.loop = true; g.leftOnTool = true; g.tool = "axe";
			}
			// working metal: kneeling over it, the hammer up and down, the other hand holding
			{
				GestureDef& g = set(GestureKind::Forge);
				const GestureShape up{ { .19, -.09, -.36 }, { 1.5, .15, -.2 }, { -.11, -.22, -.48 }, { .24, 1.16, .28 }, { -.16, .84, .46 }, { 1.6, 0, 0 } };
				const GestureShape hit{ { .09, -.22, -.52 }, { .02, .25, -.2 }, { -.11, -.22, -.48 }, { .08, .84, .52 }, { -.16, .84, .46 }, { -.05, .2, 0 } };
				const GestureBody over{ .34, 0, .28, -10.0, 0, 0, .12, 0 };
				const GestureBody into{ .42, -.08, .30, -11.0, -.4, .4, .14, 0 };
				g.keys = {
					At(.0, E::Smooth, up, over), At(.18, E::Smooth, up, over), At(.48, E::In, hit, into),
					At(.62, E::Linear, hit, into), At(1.0, E::Smooth, up, over),
				};
				g.seconds = .75; g.impact = .48; g.kick = .35; g.loop = true; g.tool = "hammer";
			}
			// over a sill: both hands plant on it, push down and back, and let go on the far side
			{
				GestureDef& g = set(GestureKind::Vault);
				const GestureShape plant{ { .24, -.30, -.46 }, { -.2, .2, 1.25 }, { -.24, -.30, -.46 }, { .26, 1.02, .50 }, { -.26, 1.02, .50 }, { -.2, 0, 1.45 } };
				const GestureShape push{ { .31, -.42, -.26 }, { -.55, .3, 1.25 }, { -.31, -.42, -.26 }, { .34, .82, .06 }, { -.34, .82, .06 }, { -.5, 0, 1.45 } };
				g.keys = {
					At(.22, E::Out, plant, { .38, 0, .05, -8.0, 0, 3.5, .01, 0 }),
					At(.52, E::Smooth, push, { .48, .14, .12, -4.0, 0, 6.5, .03, 0 }),
					At(.74, E::Smooth, push, { .20, .08, .04, 2.5, 0, 2.0, 0, 0 }),
				};
				g.seconds = .9; g.hideItem = true;
			}
			// hand over hand, rungs or a leaning log
			{
				GestureDef& g = set(GestureKind::Climb);
				const GestureShape right{ { .20, .02, -.42 }, { 1.55, .1, 1.45 }, { -.20, -.25, -.40 }, { .20, 1.96, .32 }, { -.20, 1.34, .34 }, { 1.5, 0, 1.45 } };
				const GestureShape left{ { .20, -.25, -.40 }, { 1.0, .1, 1.45 }, { -.20, .02, -.42 }, { .20, 1.34, .34 }, { -.20, 1.96, .32 }, { .9, 0, 1.45 } };
				const GestureBody onRight{ .14, -.16, .03, 4.0, -.8, 1.4, .01, 0 };
				const GestureBody onLeft{ .14, .16, .03, 4.0, .8, -1.4, .01, 0 };
				g.keys = { At(.0, E::Smooth, right, onRight), At(.5, E::Smooth, left, onLeft), At(1.0, E::Smooth, right, onRight) };
				g.sounds = { { .24, "place" }, { .74, "place" } };
				g.seconds = .9; g.loop = true; g.hideItem = true;
			}
			// a sled's rope in both fists behind the hips, leaning into it
			{
				GestureDef& g = set(GestureKind::Haul);
				const GestureShape pull{ { .36, -.36, -.26 }, { -.9, .2, 1.35 }, { -.36, -.36, -.26 }, { .26, .86, -.24 }, { -.26, .86, -.24 }, { -1.3, 0, 1.45 } };
				const GestureShape heave{ { .36, -.38, -.23 }, { -.95, .2, 1.35 }, { -.36, -.38, -.23 }, { .26, .82, -.30 }, { -.26, .82, -.30 }, { -1.35, 0, 1.45 } };
				const GestureBody easy{ .34, 0, .06, -3.0, 0, 0, .03, 0 };
				const GestureBody hard{ .44, 0, .09, -5.0, 0, 0, .05, 0 };
				g.keys = { At(.0, E::Smooth, pull, easy), At(.5, E::Smooth, heave, hard), At(1.0, E::Smooth, pull, easy) };
				g.seconds = 1.2; g.loop = true; g.hideItem = true;
			}
			// a shove: what is in the hands comes back to the chest and goes out hard, both arms behind it
			{
				GestureDef& g = set(GestureKind::Shove);
				const GestureShape wind{ { .18, -.22, -.28 }, { .25, 1.25, 1.35 }, { -.18, -.22, -.28 }, { .24, 1.20, .12 }, { -.24, 1.20, .12 }, { .2, -1.45, 1.45 } };
				const GestureShape thrust{ { .15, -.14, -.60 }, { .15, 1.40, 1.35 }, { -.17, -.14, -.60 }, { .20, 1.30, .60 }, { -.20, 1.30, .60 }, { .1, -1.5, 1.45 } };
				g.keys = {
					At(.23, E::Smooth, wind, { -.04, 0, .03, 1.0, 0, 0, .01, 0 }),
					At(.45, E::In, thrust, { .30, 0, .06, -2.5, 0, 0, .03, 0 }),
					At(.62, E::Linear, thrust, { .28, 0, .06, -1.8, 0, 0, .03, 0 }),
				};
				g.sounds = { { .23, "swing_mid" } };
				g.seconds = .6; g.impact = .47; g.hitStop = .04; g.kick = .6;
			}
			return all;
		}

		double Smooth01(double x) { x = Clamp(x, 0, 1); return x * x * (3 - 2 * x); }
		double EaseBy(GestureEase e, double x)
		{
			switch (e)
			{
			case E::In: return x * x;
			case E::Out: return 1 - (1 - x) * (1 - x);
			case E::Linear: return x;
			default: return Smooth01(x);
			}
		}
		Vec3 Mix3(const Vec3& a, const Vec3& b, double f) { return { Lerp(a.x, b.x, f), Lerp(a.y, b.y, f), Lerp(a.z, b.z, f) }; }
		GesturePose MixPose(const GesturePose& a, const GesturePose& b, double f)
		{
			GesturePose p;
			p.grip = Mix3(a.grip, b.grip, f); p.rot = Mix3(a.rot, b.rot, f); p.left = Mix3(a.left, b.left, f);
			p.handR = Mix3(a.handR, b.handR, f); p.handL = Mix3(a.handL, b.handL, f); p.tool = Mix3(a.tool, b.tool, f);
			p.lean = Lerp(a.lean, b.lean, f); p.twist = Lerp(a.twist, b.twist, f); p.dip = Lerp(a.dip, b.dip, f);
			p.camPitch = Lerp(a.camPitch, b.camPitch, f); p.camYaw = Lerp(a.camYaw, b.camYaw, f);
			p.camRoll = Lerp(a.camRoll, b.camRoll, f); p.camDrop = Lerp(a.camDrop, b.camDrop, f);
			p.carry = Lerp(a.carry, b.carry, f);
			return p;
		}
		constexpr double FadeSeconds = .18, LoopRamp = .25, CrossSeconds = .14;
	}

	const GestureDef& GestureOf(GestureKind kind)
	{
		static const std::vector<GestureDef> all = Build();
		const size_t i = static_cast<size_t>(kind);
		return all[i < all.size() ? i : 0];
	}

	void GesturePlayer::Start(GestureKind inKind, double seconds)
	{
		const GestureDef& g = GestureOf(inKind);
		if (g.keys.empty()) { Clear(); return; }
		// the same loop asked for again just carries on
		if (g.loop && kind == inKind && !stopping) return;
		fromWeight = Weight();
		if (fromWeight > 0) from = Pose();
		cross = fromWeight > 0 ? 0 : 1;
		kind = inKind;
		total = seconds > 0 && !g.loop ? seconds : g.seconds;
		elapsed = 0; fade = 1; stopping = false; struck = false; nextSound = 0; took = 0; since = 0;
	}

	void GesturePlayer::Stop()
	{
		if (Active()) stopping = true;
	}

	void GesturePlayer::Clear()
	{
		kind = GestureKind::None; elapsed = 0; fade = 1; stopping = false; cross = 1; took = 0; since = 0;
		shakeP = shakeR = shakeVP = shakeVR = 0;
	}

	// the hit stop is taken out of the gesture's time, so a swing is over when the next one may start
	double GesturePlayer::AnimLength() const { return std::max(.1, total - Def().hitStop); }

	double GesturePlayer::Progress() const
	{
		const GestureDef& g = Def();
		const double len = AnimLength();
		if (g.loop) return std::fmod(elapsed, len) / len;
		double at = elapsed;
		if (g.impact >= 0)
		{
			const double hit = g.impact * len;
			if (at > hit) at = at < hit + g.hitStop ? hit : at - g.hitStop;
		}
		return Clamp(at / len, 0, 1);
	}

	double GesturePlayer::Weight() const
	{
		if (!Active()) return 0;
		return cross < 1 ? Lerp(fromWeight, OwnWeight(), Smooth01(cross)) : OwnWeight();
	}

	double GesturePlayer::OwnWeight() const
	{
		const GestureDef& g = Def();
		if (g.loop) return Smooth01(elapsed / LoopRamp) * fade;
		const double u = Progress();
		const double in = g.keys.front().t, out = 1 - g.keys.back().t;
		const double a = in > 0 ? Smooth01(u / in) : 1;
		const double b = out > 0 ? Smooth01((1 - u) / out) : 1;
		return std::min(a, b) * fade;
	}

	GesturePose GesturePlayer::Pose() const
	{
		if (!Active()) return GesturePose();
		GesturePose pose = cross < 1 ? MixPose(from, OwnPose(), Smooth01(cross)) : OwnPose();
		Took(pose);
		return pose;
	}

	void GesturePlayer::Strike(double glance)
	{
		if (!Active()) return;
		took = glance > GLANCE ? 2 : 1;
		since = 0;
		if (took == 2) Shake(.3); // the handle jumps
	}

	// what the wood did to the swing, on top of its keys
	void GesturePlayer::Took(GesturePose& p) const
	{
		if (took == 0) return;
		if (took == 1)
		{
			// stuck: two or three tugs, working the edge loose
			const double k = since < .05 || since > .32 ? 0 : std::sin((since - .05) / .27 * Pi);
			const double tug = std::sin(since * 48) * k;
			p.grip.z += .035 * k; p.grip.y += .012 * tug;
			p.rot.z += .09 * tug;
			p.handR.z -= .04 * k; p.tool.z += .09 * tug;
			p.twist += .035 * tug;
			return;
		}
		// skidding: the edge runs off across the thing and drags the hands after it
		const double k = since < .08 ? Smooth01(since / .08) : 1 - Smooth01((since - .08) / .32);
		p.grip.x -= .14 * k; p.grip.y -= .06 * k;
		p.rot.y += .45 * k; p.rot.z += .5 * k;
		p.handR.x -= .18 * k; p.handR.y -= .08 * k; p.tool.y += .4 * k;
		p.twist -= .12 * k;
		p.camRoll -= 1.6 * k;
	}

	double GlanceOf(const Vec3& eye, const Vec3& look, const Vec3& a, const Vec3& b, double radius)
	{
		if (radius <= 0) return 0;
		// the nearest the line of sight comes to the thing, within an arm and a long tool
		double best = 1e9;
		const Vec3 along{ b.x - a.x, b.y - a.y, b.z - a.z };
		const double len2 = along.x * along.x + along.y * along.y + along.z * along.z;
		for (int i = 0; i <= 80; i++)
		{
			const double t = i * .05;
			const Vec3 at{ eye.x + look.x * t, eye.y + look.y * t, eye.z + look.z * t };
			const double s = len2 > 0 ? Clamp(((at.x - a.x) * along.x + (at.y - a.y) * along.y + (at.z - a.z) * along.z) / len2, 0, 1) : 0;
			const double dx = at.x - (a.x + along.x * s), dy = at.y - (a.y + along.y * s), dz = at.z - (a.z + along.z * s);
			best = std::min(best, std::sqrt(dx * dx + dy * dy + dz * dz));
		}
		return best / radius;
	}

	GesturePose GesturePlayer::OwnPose() const
	{
		const std::vector<GestureKey>& k = Def().keys;
		const double u = Progress();
		if (u <= k.front().t) return k.front().pose;
		for (size_t i = 1; i < k.size(); i++)
		{
			if (u > k[i].t) continue;
			const double span = k[i].t - k[i - 1].t;
			return MixPose(k[i - 1].pose, k[i].pose, EaseBy(k[i].ease, span > 0 ? (u - k[i - 1].t) / span : 1));
		}
		return k.back().pose;
	}

	double GesturePlayer::ImpactIn() const
	{
		if (!Active() || stopping) return 0;
		const GestureDef& g = Def();
		if (g.impact < 0 || g.loop || struck) return 0;
		return std::max(0.0, g.impact * AnimLength() - elapsed);
	}

	void GesturePlayer::Shake(double strength)
	{
		if (strength <= 0) return;
		blows++;
		shakeVP += 55 * strength;
		shakeVR += (blows % 2 ? 38 : -38) * strength; // alternate, so a run of blows does not lean one way
	}

	void GesturePlayer::Update(double dt, std::vector<GestureEvent>& out)
	{
		dt = Clamp(dt, 0, .1);
		// springs in small steps, stable at any frame rate
		for (double left = dt; left > 0;)
		{
			const double h = std::min(left, 1.0 / 120);
			left -= h;
			shakeVP -= (shakeP * 420 + shakeVP * 24) * h; shakeP += shakeVP * h;
			shakeVR -= (shakeR * 360 + shakeVR * 20) * h; shakeR += shakeVR * h;
		}
		if (!Active()) return;
		if (took != 0) since += dt;
		const GestureDef& g = Def();
		const double len = AnimLength(), before = elapsed;
		elapsed += dt;
		cross = std::min(1.0, cross + dt / CrossSeconds);

		if (stopping)
		{
			fade -= dt / FadeSeconds;
			if (fade <= 0) { kind = GestureKind::None; return; }
			if (!g.loop) elapsed = before; // hold the pose while it fades
			return;
		}

		auto sound = [&out](const char* name) { out.push_back({ GestureEvent::Sound, name }); };
		if (g.loop)
		{
			// each time round: the sounds and the knock that fall inside this frame
			const double cycle = std::floor(before / len);
			for (int c = 0; c < 2; c++)
			{
				const double base = (cycle + c) * len;
				for (const GestureSound& s : g.sounds)
					if (base + s.t * len > before && base + s.t * len <= elapsed) sound(s.name);
				if (g.impact >= 0 && base + g.impact * len > before && base + g.impact * len <= elapsed)
				{
					out.push_back({ GestureEvent::Impact, nullptr });
					Shake(g.kick);
				}
			}
			return;
		}

		// sound cues are placed in gesture time, which stands still during the hit stop
		const double u = Progress();
		while (nextSound < g.sounds.size() && g.sounds[nextSound].t <= u) sound(g.sounds[nextSound++].name);
		if (!struck && g.impact >= 0 && elapsed >= g.impact * len)
		{
			struck = true;
			out.push_back({ GestureEvent::Impact, nullptr });
			Shake(g.kick);
		}
		if (elapsed >= total) kind = GestureKind::None;
	}
}
