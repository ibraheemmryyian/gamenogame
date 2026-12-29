#include "Z1Motor.h"

namespace z1::player
{
	namespace
	{
		constexpr double MotorGravity = 18, MotorJumpV = 5.4, MotorVaultS = 0.62, MotorEye = 1.62, MotorEyeCrouch = 1.12;
		double MotorSign(double v) { return v > 0 ? 1.0 : v < 0 ? -1.0 : 0.0; }
	}

	double CameraRay(const IWorld& w, int node, const Vec3& a, const Vec3& b)
	{
		const double dx = b.x - a.x, dz = b.z - a.z, dy = b.y - a.y;
		int n = node, cx = w.CellX(n), cz = w.CellZ(n);
		double t = 0;
		const double X = a.x + MAP_HALF, Z = a.z + MAP_HALF;
		if (std::floor(X) != cx || std::floor(Z) != cz) return w.Raycast(a, b);
		for (int g = 0; g < 12; g++)
		{
			const double tx = dx > 0 ? (cx + 1 - X) / dx : dx < 0 ? (cx - X) / dx : INFINITY;
			const double tz = dz > 0 ? (cz + 1 - Z) / dz : dz < 0 ? (cz - Z) / dz : INFINITY;
			t = std::min(tx, tz);
			if (t >= 1) { t = 1; break; }
			const int d = tx < tz ? (dx > 0 ? 1 : 3) : dz > 0 ? 2 : 0;
			const int k = w.EdgeKind(n, d);
			const double h = a.y + dy * t - w.NodeY(n, w.WorldX(n), w.WorldZ(n));
			if (w.TimberOwns(n, d)) { /* freeform timber is tested by its real shape in Raycast */ }
			else if (k == Edge::WALL || k == Edge::WINDOW || k == Edge::WINDOW_BROKEN || k == Edge::DOOR || ((k == Edge::STRUCT || k == Edge::FENCE) && h < 3.1)) break;
			n = w.Neighbor(n, d);
			if (n < 0) break;
			cx += DIR_X[d]; cz += DIR_Z[d];
			if (w.CellX(n) != cx || w.CellZ(n) != cz) { t = 1; break; }
		}
		return std::min(t, w.Raycast(a, b));
	}

	Vec3 ClimbPath(const Vec3& from, const Vec3& to, double k)
	{
		k = Clamp(k, 0, 1);
		auto ease = [](double a) { a = Clamp(a, 0, 1); return a * a * (3 - 2 * a); };
		const bool up = to.y > from.y;
		const double high = ease(up ? k / .82 : (k - .18) / .82), across = ease(up ? (k - .7) / .3 : k / .3);
		return { Lerp(from.x, to.x, across), Lerp(from.y, to.y, high), Lerp(from.z, to.z, across) };
	}

	double ClimbSeconds(double rise)
	{
		return .4 + std::abs(rise) * .27;
	}

	void Motor::Place(double px, double py, double pz, bool hard)
	{
		const double rx = body.x + off.x, ry = body.y + off.y, rz = body.z + off.z;
		body.x = px; body.y = py; body.z = pz;
		body.node = world->NodeAt(px, pz, py);
		vault.active = false; body.vaulting = false; vy = 0;
		const int wasDeck = deck.id;
		climb.active = false;
		deck = Deck();
		if (!world->DeckAt(px, py, pz, deck)) deck = Deck();
		const double d = std::sqrt((rx - px) * (rx - px) + (rz - pz) * (rz - pz) + (ry - py) * (ry - py));
		if (!hard && d < 4) off = { rx - px, ry - py, rz - pz };
		else { off = Vec3(); vx = vz = 0; }
		if (!deck.id)
		{
			const double g = world->GroundAt(body.node, px, pz, py);
			if (py < g || py - g < 0.35) { body.y = g; grounded = true; }
			else grounded = false;
		}
		else grounded = true;
		// a jump of a storey or so onto or off a deck is somebody on a watchtower ladder
		const double rise = body.y - ry, across = std::hypot(px - rx, pz - rz);
		if ((wasDeck || deck.id) && std::abs(rise) > 2 && std::abs(rise) < 9 && across < 6)
		{
			climb.active = true; climb.t = 0; climb.seconds = ClimbSeconds(rise); climb.from = { rx, ry, rz };
			off = { rx - body.x, ry - body.y, rz - body.z };
			vx = vz = 0;
		}
	}

	bool Motor::Rescue()
	{
		bool moved = false;
		if (!std::isfinite(body.x) || !std::isfinite(body.y) || !std::isfinite(body.z))
		{
			if (!hasSafe) return false;
			body.x = safe.x; body.y = safe.y; body.z = safe.z;
			moved = true;
		}
		// the ground, or the ground floor of the building here: nothing is lower than that
		const double lowest = world->NodeY(world->NodeAt(body.x, body.z, -1e9), body.x, body.z);
		if (body.y < lowest - 1.0)
		{
			body.y = lowest;
			moved = true;
		}
		if (moved)
		{
			body.node = world->NodeAt(body.x, body.z, body.y);
			body.vaulting = false;
			vault.active = false;
			deck = Deck();
			off = Vec3();
			vx = vz = vy = stepY = dip = 0;
			grounded = true;
		}
		safe = { body.x, body.y, body.z };
		hasSafe = true;
		return moved;
	}

	void Motor::Look(double dx, double dy, double sens, bool invert)
	{
		const double k = 0.0022 * sens * (1 - 0.45 * aimT);
		yaw = std::fmod(yaw - dx * k, Pi * 2);
		pitch = Clamp(pitch - dy * k * (invert ? -1 : 1), -1.35, 1.3);
	}

	double Motor::SlopeAhead(double dx, double dz) const
	{
		if (world->IsIndoor(body.node)) return world->IsRamp(body.node) ? 0.35 : 0;
		return (world->HeightAt(body.x + dx * .8, body.z + dz * .8) - world->HeightAt(body.x, body.z)) / .8;
	}

	void Motor::Step(double dt, const MoveCmd& cmd)
	{
		dt = std::min(dt, 0.1);
		if (climb.active) // both hands are busy: nothing moves until the top or the ground
		{
			climb.t += dt;
			vx = vz = vy = 0; speed = 0; moveState = Mv::IDLE; grounded = true; aim = false;
			if (climb.t >= climb.seconds) { climb.active = false; off = Vec3(); }
			return;
		}
		const double mag = std::hypot(cmd.mx, cmd.mz);
		const Vec2 f = Forward(yaw), r = RightOf(yaw);
		if (cmd.stamina <= 2) tired = true;
		else if (cmd.stamina > 18) tired = false;
		aim = cmd.aim && !vault.active;
		const int want = mag < .1 ? Mv::IDLE : crouch ? Mv::SNEAK : (cmd.sprint && cmd.mz > .1 && !aim && !tired) ? Mv::RUN : Mv::WALK;
		const double speeds[4] = { 0, SPEED_SNEAK, SPEED_WALK, SPEED_RUN };
		double sp = speeds[want];
		if (aim && want == Mv::WALK) sp *= .62;
		double tx = 0, tz = 0;
		if (mag > .1)
		{
			const double ux = (f.x * cmd.mz + r.x * cmd.mx) / mag, uz = (f.z * cmd.mz + r.z * cmd.mx) / mag, sl = SlopeAhead(ux, uz);
			sp *= Clamp(1 / (1 + std::max(0.0, sl) * 1.1), .45, 1) * (world->IsWater(body.node) ? .5 : 1) * (1 - cmd.slow) * (cmd.mz < -.1 ? .8 : 1);
			tx = ux * sp; tz = uz * sp; moveYaw = std::atan2(ux, uz);
		}
		double rate = grounded ? 13 : 1.6;
		heavy = cmd.weighted;
		if (heavy && grounded)
		{
			// the web client picks up speed almost at once; here it builds, and a change of direction at a run costs most.
			// Always slower than the web, so the server's distance check still accepts it.
			const double now = std::hypot(vx, vz), goal = std::hypot(tx, tz);
			rate = goal > now + .05 ? (want == Mv::RUN ? 6.5 : 9) : 11;
			if (now > 3 && goal > 3 && vx * tx + vz * tz < .7 * now * goal) rate = 6;
			rate *= 1 - .35 * Clamp(load, 0, 1);
		}
		const double a = 1 - std::exp(-dt * rate);
		vx += (tx - vx) * a; vz += (tz - vz) * a;
		const double x0 = body.x, z0 = body.z;
		if (vault.active) StepVault(dt);
		else { Walk(vx * dt, vz * dt); Vertical(dt); }
		const double moved = std::hypot(body.x - x0, body.z - z0);
		speed = dt > 0 ? moved / dt : 0;
		if (dt > 0 && !vault.active) // sliding along a wall must not keep pushing into it
		{
			const double wx = (body.x - x0) / dt, wz = (body.z - z0) / dt;
			if (std::abs(wx) < std::abs(vx)) vx = wx;
			if (std::abs(wz) < std::abs(vz)) vz = wz;
		}
		moveState = speed < .25 ? Mv::IDLE : want == Mv::IDLE ? (crouch ? Mv::SNEAK : Mv::WALK) : want;
		if (grounded && moveState)
		{
			const double lens[4] = { 1, .75, .82, 1.35 };
			stride += moved;
			const double len = lens[moveState];
			bobPh += moved * Pi / len;
			if (stride > len) { stride = 0; events.push_back({ MotorEvent::Step, static_cast<double>(moveState) }); }
		}
	}

	void Motor::Walk(double dx, double dz)
	{
		if (deck.id)
		{
			body.x = Clamp(body.x + dx, deck.minX, deck.maxX);
			body.z = Clamp(body.z + dz, deck.minZ, deck.maxZ);
			body.node = world->GroundCell(body.x, body.z);
			return;
		}
		const int steps = std::max(1, static_cast<int>(std::ceil(std::hypot(dx, dz) / .25)));
		for (int s = 0; s < steps; s++) world->Move(body, dx / steps, dz / steps, PLAYER_R, true);
	}

	double Motor::GroundY() const
	{
		return deck.id ? deck.floorY : world->GroundAt(body.node, body.x, body.z, grounded ? body.y : body.y - .3);
	}

	void Motor::Vertical(double dt)
	{
		const double g = GroundY();
		if (grounded)
		{
			if (body.y - g > .6) { grounded = false; vy = 0; } // walked off something
			else { stepY = Clamp(stepY + body.y - g, -.7, .7); body.y = g; return; }
		}
		vy = std::max(-45.0, vy - MotorGravity * dt);
		body.y += vy * dt;
		if (body.y <= g)
		{
			const double v = -vy;
			body.y = g; vy = 0; grounded = true; dip = Clamp(v * .035, 0, .45);
			if (heavy && v > 5) { const double keep = Clamp(1 - (v - 5) * .12, .35, 1); vx *= keep; vz *= keep; }
			if (v > 2.5) events.push_back({ MotorEvent::Land, v });
		}
	}

	bool Motor::WindowAhead(int& outDir, int& outKind) const
	{
		if (deck.id) return false;
		const Vec2 f = Forward(yaw);
		for (int d = 0; d < 4; d++)
		{
			const int kind = world->EdgeKind(body.node, d);
			if (kind != Edge::WINDOW && kind != Edge::WINDOW_BROKEN) continue;
			const double gap = std::abs((d & 1) ? world->WorldX(body.node) + DIR_X[d] * .5 - body.x : world->WorldZ(body.node) + DIR_Z[d] * .5 - body.z);
			if (gap < .85 && DIR_X[d] * f.x + DIR_Z[d] * f.z > .55) { outDir = d; outKind = kind; return true; }
		}
		return false;
	}

	void Motor::Jump()
	{
		if (!grounded || vault.active || climb.active) return;
		int d = 0, kind = 0;
		if (WindowAhead(d, kind) && kind == Edge::WINDOW_BROKEN)
		{
			vault = VaultState();
			vault.active = true; vault.dir = d; vault.x = world->WorldX(body.node); vault.z = world->WorldZ(body.node);
			vault.from = body.node; vault.y = body.y; body.vaulting = true;
			events.push_back({ MotorEvent::Vault, 0 });
			return;
		}
		if (crouch) { crouch = false; return; }
		vy = MotorJumpV; grounded = false;
		events.push_back({ MotorEvent::Jump, 0 });
	}

	void Motor::StepVault(double dt)
	{
		vault.t += dt;
		const double k = vault.t / MotorVaultS;
		// line up with the opening first, then go straight through it
		const bool alongX = (vault.dir & 1) != 0;
		const double side = alongX ? vault.z - body.z : vault.x - body.x;
		const double s = Clamp(side, -3 * dt, 3 * dt);
		const double go = std::abs(side) > .1 && vault.travelled < .05 ? 0 : 1.75 / MotorVaultS * dt;
		const double mx = (alongX ? 0 : s) + DIR_X[vault.dir] * go, mz = (alongX ? s : 0) + DIR_Z[vault.dir] * go;
		world->Move(body, mx, mz, PLAYER_R * .75, false);
		vault.travelled += go;
		const double g = GroundY();
		body.y = (body.node == vault.from || g > vault.y - .7)
			? std::max(g, vault.y + std::sin(std::min(1.0, k) * Pi) * SILL_H * .85)
			: std::max(g, std::min(body.y, vault.y + .2));
		if (vault.travelled > 1.55 || k > 1.7)
		{
			vault.active = false; body.vaulting = false; vx = vz = 0; vy = 0;
			grounded = body.y - g < .5;
			if (grounded) { stepY += body.y - g; body.y = g; }
		}
	}

	CameraOut Motor::Camera(double dt, const CameraOpts& opts)
	{
		dt = std::min(dt, .1);
		const double k = std::exp(-dt * 9);
		if (climb.active)
		{
			const Vec3 at = ClimbPath(climb.from, { body.x, body.y, body.z }, climb.t / climb.seconds);
			off = { at.x - body.x, at.y - body.y, at.z - body.z };
		}
		else { off.x *= k; off.y *= k; off.z *= k; }
		stepY *= std::exp(-dt * 14); dip *= std::exp(-dt * 7); shake *= std::exp(-dt * 4);
		eye += ((crouch ? MotorEyeCrouch : MotorEye) - eye) * Ease(10, dt);
		aimT += ((aim && opts.canAim ? 1 : 0) - aimT) * Ease(aimRate, dt);
		sh += (shoulder - sh) * Ease(9, dt);
		kickV -= (kick * 150 + kickV * 18) * dt; kick += kickV * dt;
		const double t = aimT, px = body.x + off.x, pz = body.z + off.z, py = body.y + off.y + stepY;
		const double s = shake, now = opts.now;
		const double camPitch = Clamp(pitch + kick + std::sin(now * 47) * s * .02, -1.4, 1.4), camYaw = yaw + std::sin(now * 39) * s * .02;
		const double eyeY = py + eye - dip;
		const Vec2 rt = RightOf(camYaw);
		const Vec3 dir = LookDir(camYaw, camPitch);
		bobA += ((grounded && !vault.active ? Clamp(speed / 5.5, 0, 1) : 0) - bobA) * Ease(8, dt);
		CameraOut out;
		out.yaw = camYaw; out.pitch = camPitch; out.dir = dir; out.fov = opts.fov - opts.zoom * t;
		out.eye = { px, eyeY, pz }; out.body = { px, py, pz };
		if (firstPersonView) // in the head: a little ahead of the neck, and never into a wall
		{
			const Vec2 f = Forward(camYaw);
			const double fw = std::max(0.0, CameraRay(*world, body.node, { px, eyeY, pz }, { px + f.x * .3, eyeY, pz + f.z * .3 }) * .3 - .2);
			const double a = bobA * (1 - .8 * t);
			const double by = std::sin(bobPh * 2) * .028 * a * opts.headBob, bx = std::sin(bobPh) * .018 * a * opts.headBob;
			camDist = .3;
			out.pos = { px + f.x * fw + rt.x * bx, eyeY + by, pz + f.z * fw + rt.z * bx };
			out.firstPerson = true;
			return out;
		}
		// shoulder first, then back along the view. Both legs stop short of walls.
		auto leg = [this](const Vec3& a, const Vec3& d, double len, double pad)
		{
			const double total = len + pad;
			const double fr = CameraRay(*world, world->NodeAt(a.x, a.z, a.y - 1), a, { a.x + d.x * total, a.y + d.y * total, a.z + d.z * total });
			return std::max(0.0, fr * total - pad);
		};
		const double side = sh * (.48 - .06 * t);
		const double sg = MotorSign(side) != 0 ? MotorSign(side) : 1.0;
		const double sl = leg({ px, eyeY, pz }, { rt.x * sg, 0, rt.z * sg }, std::abs(side), .16) * sg;
		const double ax = px + rt.x * sl, az = pz + rt.z * sl, ay = eyeY + .12;
		const double want = 2.7 - 1.45 * t + load;
		const double freeDist = leg({ ax, ay, az }, { -dir.x, -dir.y, -dir.z }, want, .22);
		camDist = freeDist < camDist ? freeDist : camDist + (freeDist - camDist) * Ease(5, dt);
		const double c = camDist;
		out.pos = { ax - dir.x * c, ay - dir.y * c, az - dir.z * c };
		out.firstPerson = c < .65;
		return out;
	}
}
