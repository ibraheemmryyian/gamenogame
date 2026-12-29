// Units: metres, seconds, radians. +y up. World is centred on the origin.
export const WORLD_SEED = 1337;
export const N = 2048;            // nav cells per side (1 cell = 1 m). Wire format limit: positions are int16/16 m, swarm cells u8 x 8 m
export const HALF = N / 2;        // world spans [-HALF, HALF)
export const GROWN = HALF - 768;  // the map was 1536 cells a side: add this to a cell of that map to find the same spot now
export const TGRID = 4;           // terrain vertex spacing
export const TN = N / TGRID + 1;  // terrain vertices per side
export const WATER_Y = 0;
export const FLOOR_H = 3.2;       // storey height
export const WALL_T = 0.2;        // wall thickness
export const DOOR_H = 2.2;
export const SILL_H = 0.9;
export const WIN_TOP = 2.3;
export const STAIR_LEN = 5;       // ramp cells per storey

export const TICK_HZ = 20;        // server simulation rate
export const SNAP_HZ = 10;        // snapshots per second
export const INTEREST_R = 260;    // zombies further than this are not sent
export const MAX_SNAP_ZOMBIES = 2000;
export const DAY_SECONDS = 1800;  // one in-game day in real seconds
export const START_HOUR = 9;

export const PLAYER_R = 0.32;
export const PLAYER_H = 1.75;
export const SPEED = { sneak: 1.5, walk: 3.0, run: 5.6 };
export const ZSPEED = { crawl: 0.9, walk: 1.5, jog: 3.4, run: 5.9 };

// Direction index -> cell step. 0=-z(N) 1=+x(E) 2=+z(S) 3=-x(W)
export const DX = [0, 1, 0, -1];
export const DZ = [-1, 0, 1, 0];

// Edge kinds stored per nav node side
export const EDGE = {
  OPEN: 0,      // nothing
  WALL: 1,      // solid, never passable
  DOORWAY: 2,   // framed opening, always passable
  DOOR: 3,      // exterior door, closed (bashable, openable)
  DOOR_OPEN: 4, // opened or broken door
  WINDOW: 5,    // intact glass (breakable)
  WINDOW_BROKEN: 6,
  RAIL: 7,      // stairwell railing: blocks movement, not sight
  STRUCT: 8,    // player-built wall (see world.structAtEdge)
  FENCE: 9,     // static perimeter wall ~2.6 m: blocks, but a dense enough pile climbs it
};

// Node flags
export const NF = { BLOCKED: 1, INDOOR: 2, RAMP: 4, HOLE: 8, LINK: 16, ROAD: 32, WATER: 64, HAZARD: 128 };

export const ZS = { DORMANT: 0, WANDER: 1, ALERT: 2, CHASE: 3, ATTACK: 4, FALL: 5, GETUP: 6, STAGGER: 7, CLIMB: 8, DEAD: 9 };
export const ZT = { WALKER: 0, RUNNER: 1, CRAWLER: 2, BRUTE: 3, SCREAMER: 4 };
export const ZMAIM = { ARM_L: 16, ARM_R: 32 };   // zombie record flags: an arm is gone
