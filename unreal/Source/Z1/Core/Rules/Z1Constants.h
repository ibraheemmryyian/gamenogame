// Mirror of shared/constants.js and the enums in shared/protocol.js. Plain C++: no Unreal types, so it also builds in unreal/Tests.
// Units are the game's: metres, seconds, radians, +y up, the map centred on 0.
#pragma once
#include <cstdint>

namespace z1
{
constexpr int32_t WORLD_SEED = 1337;
constexpr int32_t MAP_N = 2048;          // nav cells per side (1 cell = 1 m)
constexpr int32_t MAP_HALF = MAP_N / 2;  // world spans [-MAP_HALF, MAP_HALF)
constexpr int32_t GROWN = MAP_HALF - 768;  // how far the old 1536 m map's cells moved when it grew
constexpr int32_t TGRID = 4;             // terrain vertex spacing
constexpr int32_t TN = MAP_N / TGRID + 1;
constexpr double WATER_Y = 0.0;
constexpr double FLOOR_H = 3.2;
constexpr double WALL_T = 0.2;
constexpr double DOOR_H = 2.2;
constexpr double SILL_H = 0.9;
constexpr double WIN_TOP = 2.3;
constexpr double STAIR_LEN = 5.0;
constexpr double RAIL_H = 1.05;
constexpr double PLAYER_R = 0.32;
constexpr double PLAYER_H = 1.75;
constexpr double SPEED_SNEAK = 1.5, SPEED_WALK = 3.0, SPEED_RUN = 5.6;
constexpr int32_t TICK_HZ = 20, SNAP_HZ = 10;
constexpr double INTEREST_R = 260.0;
constexpr double TREE_FALL_SECONDS = 1.6; // drawing only, ours: how long a felled tree takes to come down

// Direction index -> cell step. 0=-z(N) 1=+x(E) 2=+z(S) 3=-x(W)
constexpr int32_t DIR_X[4] = {0, 1, 0, -1};
constexpr int32_t DIR_Z[4] = {-1, 0, 1, 0};

namespace Edge { enum : uint8_t { OPEN = 0, WALL = 1, DOORWAY = 2, DOOR = 3, DOOR_OPEN = 4, WINDOW = 5, WINDOW_BROKEN = 6, RAIL = 7, STRUCT = 8, FENCE = 9 }; }
namespace Nf { enum : uint8_t { BLOCKED = 1, INDOOR = 2, RAMP = 4, HOLE = 8, LINK = 16, ROAD = 32, WATER = 64, HAZARD = 128 }; }
namespace Zs { enum : uint8_t { DORMANT = 0, WANDER = 1, ALERT = 2, CHASE = 3, ATTACK = 4, FALL = 5, GETUP = 6, STAGGER = 7, CLIMB = 8, DEAD = 9 }; }
namespace Zt { enum : uint8_t { WALKER = 0, RUNNER = 1, CRAWLER = 2, BRUTE = 3, SCREAMER = 4 }; }
namespace Zm { enum : uint8_t { ARM_L = 16, ARM_R = 32 }; }   // zombie record flags: an arm is gone
namespace Anim { enum : uint8_t { IDLE = 0, MOVE = 1, SNEAK = 2, AIM = 3, FIRE = 4, MELEE = 5, RELOAD = 6, USE = 7, DOWN = 8, DEAD = 9, SIT = 10, WORK = 11 }; }
namespace Af { enum : uint8_t { NPC = 1, HOSTILE = 2, CROUCH = 4, LIGHT = 8, AIMING = 16 }; }
namespace Mv { enum : uint8_t { IDLE = 0, SNEAK = 1, WALK = 2, RUN = 3 }; }
}
