// The Elite Vanquished full run (evq_run), in C++. research/docs/EVQ_RUN_2026-11-13.md
//
// Nine rooms: entry (floor 0), floor1-floor4, mid (floor 5), floor6, floor7,
// boss. Every floor is one of the rooms the user recorded on the live cityHard
// mission (game/data/world/evq_run/retail-floors.json.gz, written by
// research/tools/evq_retail/export_floors.py), drawn by the run's seed. The mid
// and the boss are r4's city_mid / city_boss rooms: this kernel hands the game
// their world and doors, and the game runs their fights itself
// (game/scripts/missions/city.gd CityMission, through full_run.gd).
//
// The floors' enemies are this file's. Their numbers come from the recorded
// floors (server messages and 30 Hz frames of every visit, research/tools/
// evq_retail/evq_rooms.py), each labelled:
//   MEASURED  read off the recordings;
//   FIT       a value or law chosen to match recorded distributions;
//   R4        r4's (city.gd Controller) where the recordings agree with it or
//             say nothing that contradicts it;
//   INFERRED  this build's, where the recordings cannot tell.
// Units: logical px (512 mp) and seconds inside; the wire's mp outside.

#include "fullrun_city.h"
#include <mutex>
#include "fullrun_kernel.h"
#include "fullrun_py.h"

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace godot;

namespace fullrun {
namespace {

constexpr double MP = 512.0;
// move.vel units (1/256 mp per ms) in one logical px/s
constexpr double VEL = 512.0 * 256.0 / 1000.0;
// The room's simulation step, at most: a 60 Hz world's (one step a tick, as
// before); a 20 Hz world's 50 ms tick is three of them. At 1/30 a 50 ms tick
// was 1/30 + 1/60: jumps came out lower (84.8 -> 83.25 px apex, below ledges
// the infantry still chose) and shots, tested at each step's end, moved twice
// as far between tests (fullrun_step60.h; retail_game.gd _host_world_hz).
constexpr double STEP = 1.0 / 60.0;
// MEASURED: the server's motion updates (moveto) come every 50 ms
constexpr double WIRE = 0.05;
constexpr double PI = 3.14159265358979323846;
const double INF = std::numeric_limits<double>::infinity();

const char *const ROLES[] = { "entry", "floor1", "floor2", "floor3", "floor4", "mid", "floor6", "floor7", "boss" };
constexpr int ROLE_COUNT = 9;

Dictionary d(std::initializer_list<std::pair<const char *, Variant>> fields) {
	Dictionary out;
	for (const auto &field : fields) out[field.first] = field.second;
	return out;
}
Array a(std::initializer_list<Variant> items) {
	Array out;
	for (const auto &item : items) out.push_back(item);
	return out;
}
int64_t mp(double v) { return (int64_t)std::llround(v * MP); }
double num(const Variant &v, double fallback = 0.0) {
	return v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT ? double(v) : fallback;
}
double px(const Dictionary &p, const char *key) { return num(p.get(key, 0)) / MP; }
double rad(double deg) { return deg * PI / 180.0; }
double deg(double r) { return r * 180.0 / PI; }
double wrap(double degrees) {
	double out = std::fmod(degrees + 180.0, 360.0);
	if (out < 0) out += 360.0;
	return out - 180.0;
}
double approach(double v, double to, double amount) {
	return v < to ? std::min(to, v + amount) : std::max(to, v - amount);
}

// splitmix64: the run's own draws (no Python reference to match)
struct Rng {
	uint64_t state = 1;
	uint64_t next() {
		uint64_t z = (state += UINT64_C(0x9e3779b97f4a7c15));
		z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
		z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
		return z ^ (z >> 31);
	}
	double unit() { return double(next() >> 11) / 9007199254740992.0; }
	double uniform(double lo, double hi) { return lo + (hi - lo) * unit(); }
	bool chance(double p) { return unit() < p; }
	int pick(int n) { return n <= 0 ? 0 : int(next() % uint64_t(n)); }
};
uint64_t role_seed(int64_t seed, const std::string &role) {
	uint64_t hash = UINT64_C(14695981039346656037);
	for (unsigned char c : role) hash = (hash ^ c) * UINT64_C(1099511628211);
	return uint64_t(seed) ^ hash;
}

struct Box {
	double x = 0, y = 0, w = 0, h = 0;
	double r() const { return x + w; }
	double b() const { return y + h; }
	double cx() const { return x + w / 2; }
	double cy() const { return y + h / 2; }
	bool overlaps(const Box &o) const { return x < o.r() && r() > o.x && y < o.b() && b() > o.y; }
	bool holds(double px_, double py_) const { return px_ >= x && px_ < r() && py_ >= y && py_ < b(); }
};
Box box_of(const Dictionary &p) { return { px(p, "xmp"), px(p, "ymp"), px(p, "wmp"), px(p, "hmp") }; }

// ------------------------------------------------------------------ numbers

namespace evq {
// The shots' and spawns' props as the live server creates them (MEASURED,
// the recorded creates of each vid; sizes in mp).
Dictionary shot_props(const char *vid) {
	static const std::map<std::string, Dictionary> *table = nullptr;
	// made once, on the first request, for every kernel: std::call_once, so
	// rooms' kernels on several threads never see it half made (main session,
	// 2026-11-22: rooms in parallel in the standalone)
	static std::once_flag table_once;
	std::call_once(table_once, [] {
		auto *t = new std::map<std::string, Dictionary>();
		(*t)["city.csbullet"] = d({ { "wmp", 8192 }, { "hmp", 8192 }, { "lifetime", 5000 }, { "blocktype", 4 }, { "ownertype", 2 },
				{ "damage", 20 }, { "removetype", 3 }, { "vid", "city.csbullet" } });
		(*t)["city.tbullet"] = d({ { "wmp", 4096 }, { "hmp", 4096 }, { "blocktype", 4 }, { "ownertype", 2 }, { "damage", 15 },
				{ "removetype", 3 }, { "vid", "city.tbullet" } });
		(*t)["city.tbulletx"] = d({ { "wmp", 16384 }, { "hmp", 16384 }, { "lifetime", 500 }, { "ownertype", 2 }, { "damage", 15 },
				{ "vid", "city.tbulletx" } });
		(*t)["city.gshot"] = d({ { "wmp", 5120 }, { "hmp", 5120 }, { "lifetime", 1500 }, { "blocktype", 4 }, { "ownertype", 2 },
				{ "damage", 15 }, { "removetype", 3 }, { "vid", "city.gshot" } });
		(*t)["city.jtshot"] = d({ { "wmp", 5120 }, { "hmp", 5120 }, { "lifetime", 3000 }, { "blocktype", 4 }, { "ownertype", 2 },
				{ "damage", 15 }, { "removetype", 3 }, { "vid", "city.jtshot" }, { "rotate", true } });
		(*t)["city.jsshot"] = d({ { "wmp", 6656 }, { "hmp", 6656 }, { "lifetime", 4000 }, { "blocktype", 4 }, { "ownertype", 2 },
				{ "damage", 25 }, { "removetype", 3 }, { "vid", "city.jsshot" }, { "rotate", true } });
		(*t)["city.cmissile"] = d({ { "wmp", 8192 }, { "hmp", 8192 }, { "lifetime", 5000 }, { "blocktype", 4 }, { "ownertype", 2 },
				{ "damage", 15 }, { "removetype", 7 }, { "vid", "city.cmissile" }, { "rotate", true } });
		(*t)["city.cmissilet"] = d({ { "wmp", 6144 }, { "hmp", 6144 }, { "lifetime", 1800 }, { "blocktype", 4 }, { "ownertype", 2 },
				{ "damage", 8 }, { "removetype", 3 }, { "vid", "city.cmissilet" } });
		(*t)["city.cflak"] = d({ { "wmp", 4096 }, { "hmp", 4096 }, { "lifetime", 750 }, { "blocktype", 4 }, { "ownertype", 2 },
				{ "damage", 15 }, { "removetype", 3 }, { "vid", "city.cflak" }, { "rotate", true } });
		(*t)["city.spearpart"] = d({ { "wmp", 8192 }, { "hmp", 8192 }, { "lifetime", 880 }, { "blocktype", 4 }, { "ownertype", 2 },
				{ "damage", 15 }, { "removetype", 3 }, { "vid", "city.spearpart" }, { "rotate", true } });
		(*t)["city.mechflame"] = d({ { "wmp", 16384 }, { "hmp", 16384 }, { "lifetime", 5000 }, { "blocktype", 4 }, { "ownertype", 2 },
				{ "damage", 15 }, { "removetype", 3 }, { "vid", "city.mechflame" }, { "rotate", true } });
		(*t)["city.mechfist"] = d({ { "wmp", 24576 }, { "hmp", 24576 }, { "lifetime", 3000 }, { "blocktype", 4 }, { "ownertype", 2 },
				{ "damage", 30 }, { "terraintype", 1 }, { "vid", "city.mechfist" }, { "rotate", true } });
		(*t)["city.oshot"] = d({ { "wmp", 5120 }, { "hmp", 5120 }, { "lifetime", 3000 }, { "blocktype", 4 }, { "ownertype", 2 },
				{ "damage", 15 }, { "removetype", 3 }, { "vid", "city.oshot" }, { "rotate", true } });
		(*t)["city.overseerb"] = d({ { "wmp", 4096 }, { "hmp", 4096 }, { "lifetime", 2000 }, { "blocktype", 1 }, { "ownertype", 2 },
				{ "damage", 15 }, { "removetype", 3 }, { "vid", "city.overseerb" } });
		(*t)["city.overseerbx"] = d({ { "wmp", 16384 }, { "hmp", 16384 }, { "lifetime", 500 }, { "ownertype", 2 }, { "damage", 15 },
				{ "vid", "city.overseerbx" } });
		(*t)["city.jtroop"] = d({ { "wmp", 12288 }, { "hmp", 23040 }, { "blocktype", 1 }, { "ownertype", 2 }, { "damage", 15 },
				{ "hitpoints", 110 }, { "vid", "city.jtroop" }, { "soundprefix", "city.occu" } });
		(*t)["city.jsnipe"] = d({ { "wmp", 12288 }, { "hmp", 23040 }, { "blocktype", 2 }, { "ownertype", 2 }, { "damage", 15 },
				{ "hitpoints", 110 }, { "vid", "city.jsnipe" }, { "soundprefix", "city.occu" } });
		(*t)["city.copter"] = d({ { "wmp", 49152 }, { "hmp", 25088 }, { "ownertype", 2 }, { "hitboxdamage", 15 }, { "hitpoints", 800 },
				{ "removetype", 0 }, { "vid", "city.copter" }, { "soundprefix", "city.drone" } });
		(*t)["city.ccopter"] = d({ { "wmp", 49152 }, { "hmp", 25088 }, { "blocktype", 2 }, { "vid", "city.ccopter" }, { "movetrail", "city.csmoke" } });
		(*t)["city.crubble"] = d({ { "wmp", 49152 }, { "hmp", 12800 }, { "blocktype", 2 }, { "terraintype", 2 }, { "vid", "city.crubble" } });
		(*t)["city.mechrubble"] = d({ { "wmp", 102400 }, { "hmp", 49152 }, { "blocktype", 1 }, { "vid", "city.mechrubble" } });
		table = t;
	});
	auto found = table->find(vid);
	return found == table->end() ? Dictionary() : found->second.duplicate(true);
}

// Infantry (city.gunner, city.baller, city.petter): r4's infantry_step with the
// recorded speeds and timings.
constexpr double WALK = 89.84; // MEASURED gunner and baller, p50 of moving windows (r4 91.8)
constexpr double PETTER_WALK = 68.6; // MEASURED petter, p50 (r4 has one speed)
constexpr double GROUND_ACCEL = 350.0; // R4 (700 client px/s^2)
constexpr double STOP_DX = 90.0; // R4 (180 client px)
constexpr double GRAVITY = 450.0; // R4 (900 client); the jumps' measured 264-280 px/s rise agrees
constexpr double JUMP_VY = -280.0; // R4 (-560 client); MEASURED p99 rise 264-270 px/s
constexpr double JUMP_VX = 190.0; // R4 (380 client)
constexpr double JUMP_COOLDOWN = 2.5; // R4
constexpr double WAKE = 600.0; // INFERRED: a unit acts once a player is within this
constexpr double GUNNER_REACH_X = 450.0, GUNNER_REACH_Y = 45.0; // R4 (900 / 90 client)
constexpr double BALLER_REACH_X = 125.0; // R4 (250 client)
constexpr double PETTER_REACH_X = 350.0; // R4 (700 client)
constexpr double GUNNER_PERIOD = 2.03; // MEASURED volley to volley, p50 (r4 2.6)
constexpr double PETTER_PERIOD = 2.21; // MEASURED gshot to gshot (r4 3.4, no shot)
constexpr double BALLER_PERIOD = 2.6; // R4
constexpr double GSHOT_SPEED = 191.4; // MEASURED p50 (r4 381.47 client)
// MEASURED: a gunner's volley is 3 gshots (7 of 11; 2 in 3, 1 in 1) 0.07-0.23 s
// apart; INFERRED the anim-relative times
const double GUNNER_SHOTS[] = { 0.33, 0.50, 0.66 };
constexpr double HAMMER_REACH = 90.0; // R4 (180 client)

// Flyers (city.jtroop, city.jsnipe): r4's flyer_step.
constexpr double FLY_MAX = 195.0; // MEASURED p90 of moving windows (r4 230)
constexpr double FLY_ACCEL = 234.4; // R4 (468.75 client)
constexpr double JTSHOT_SPEED = 190.73; // MEASURED (r4 381.47 client)
constexpr double JSSHOT_SPEED = 228.88; // MEASURED (r4 457.76 client)
const double TROOP_SHOTS[] = { 0.33, 0.50, 0.66 }; // MEASURED 3-shot volleys (149 of 174), 0.17 s apart (p50)

// Cart lanes. MEASURED (1049 carts): a lane runs once its sentry is gone, the
// first cart 0.8-1.4 s after the sentry's last frame (r4 U(0.6, 1.5)), then one
// every 2.00-2.10 s (deciles), 16.2% of them evil (r4 15%).
constexpr double CART_PERIOD_LO = 2.0, CART_PERIOD_HI = 2.1;
constexpr double EVIL_CHANCE = 0.162;

// Sentries (city.csentry). MEASURED 313 shots: one csbullet every 2.3-2.6 s
// (p25-p75) at 152.58 px/s, from the centre + (8 facing-signed, -18); aim error
// within +-22 deg half the time; engaged out to ~600 px, half as often beyond
// (rate by the player's distance). r4: anim 3 (990 ms) with sentryshoott, the
// shot 0.594 s in.
constexpr double CSBULLET_SPEED = 152.58;
constexpr double SENTRY_RANGE = 1000.0; // FIT
constexpr double SENTRY_WINDUP = 0.594; // R4

// Turrets (city.bturrethead on city.bturret). MEASURED 44 shots: the head turns
// to the player in 2-3 deg steps (p50 41.7 deg/s), plays anim 2 (858 ms) and
// fires a tbullet 0.48 s in along its facing at 190.73 px/s; the tbullet bursts
// into a tbulletx (64 px, 500 ms) at its lifetime, 570-1100 ms; fires 0.34/s
// within 100 px of the player, 0.13/s at 200-300 px, ~0.02/s past 400 px.
constexpr double TURRET_TURN = 41.7;
constexpr double TURRET_RANGE = 400.0; // FIT
constexpr double TURRET_AIMED = 20.0; // INFERRED: fires once within this many degrees
constexpr double TBULLET_SPEED = 190.73;

// Speardrones (city.speardrone). MEASURED: 75.8 px/s (p50 moving); a spear every
// 1.9-2.4 s within ~500 px: anim 1 (924 ms), city.dronespear 0.45 s in, then 7
// spearparts (16 px, 880 ms) along the aim 15.5 px apart, 0.14 s apart.
constexpr double DRONE_SPEED = 75.8;
constexpr double DRONE_RANGE = 500.0;
constexpr double DRONE_KEEP = 220.0; // INFERRED standoff

// Copters. MEASURED: 180-192 px/s cruising (p50/p75; r4 100), a cmissile every
// 2.8-3.8 s; missiles turn toward the target (r4 60 deg/s), ~150 px/s (p50-p90),
// burst into 8 cflak (r4) living 750 ms.
constexpr double COPTER_SPEED = 190.0;
constexpr double COPTER_ACCEL = 200.0; // INFERRED
constexpr double COPTER_HOVER = 150.0; // R4 (300 client above the target)
constexpr double MISSILE_SPEED = 152.0;
constexpr double MISSILE_ACCEL = 80.0; // R4 (160 client)
constexpr double MISSILE_TURN = 60.0; // R4
constexpr double FLAK_SPEED = 164.8; // R4 (329.59 client)

// The worm (city.whead + 8 city.wbody). MEASURED 21 gaps and 34 eruptions: it
// surfaces at a lava top (34/34) near a player (start x - player x p50 -37 px,
// IQR -138..322), first 6.4-7.6 s after a fresh room starts, then every
// 8.8-13.1 s (deciles); the head rises at ~363 px/s and falls back under
// 228 px/s^2 (fit), drifting at most ~84 px/s. R4: 48 client px apart, the
// target steering.
constexpr double WORM_LAUNCH = 363.0;
constexpr double WORM_GRAVITY = 228.0;
constexpr double WORM_SPACING = 24.0;
constexpr double WORM_STEER = 90.0, WORM_STEER_ACCEL = 37.5; // R4 (180 / 75 client)

// The mech (city.mech, 5000 hp, armor 50). MEASURED (one whole fight, floor 2):
// it stands; each round: mechflamet + anim 1 (1980 ms), facing the player;
// 2.0 s later ten mechflames 0.42 s apart (anim 2, 396 ms, city.mechflame),
// 274.65 px/s, slowing to a stop (accel 9 vel units/ms against the flight);
// every other round ends in mechfistt + anim 3 (2970 ms) and a pair of
// mechfists 0.4 s apart, accelerating at ~29 units/ms; 3.0 s to the next round.
constexpr double MECH_WAKE = 700.0; // INFERRED
constexpr double FLAME_SPEED = 274.65;

// Overseers (city.overseer, 3000 hp). MEASURED (floors 6-7): anim 3 (1254 ms)
// on waking; five bursts 0.48 s apart (anim 4, 462 ms): two oshots from the
// outer guns (x +50 / +143, y +39 from its top-left) then 0.14 s later two
// from the inner (x +88 / +106, y +91), 152.4 px/s at the player; anim 0
// (1386 ms); then bombs 0.42 s apart (anim 1, 396 ms) from (+90, +90), which
// burst at their 2000 ms lifetime (25/25) into a 64 px overseerbx. It drifts
// ~25 px/s, up to ~120.
constexpr double OVERSEER_WAKE = 650.0; // MEASURED first volley at 596 px
constexpr double OSHOT_SPEED = 152.4;
constexpr double OVERSEER_DRIFT = 40.0; // FIT
constexpr double BOMB_GRAVITY = 195.3; // R4 (390.625 client)

// Trigger lines: MEASURED 33 recorded: a player crossing one sends in a copter
// (14) at the room's right edge - 100 px, at the line's height, or 1-5 flyers
// (19: 1 x6, 2 x4, 3 x1, 4 x3, 5 x5) at the room's top edge, anywhere across it,
// jtroop or jsnipe evenly (25/25), 0.1-0.5 s apart; the line goes when its wave
// is in.
constexpr double TRIGGER_COPTER = 14.0 / 33.0;
const int WAVE_SIZES[] = { 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 3, 4, 4, 4, 5, 5, 5, 5, 5 };
} // namespace evq

// ------------------------------------------------------------------ the room

enum Kind { GUNNER, BALLER, PETTER, HAWK, JTROOP, JSNIPE, COPTER, WRECK, SENTRY, TURRET, DRONE, MECH, OVERSEER };

struct Unit {
	int64_t id = 0;
	Kind kind = GUNNER;
	Box b;
	double vx = 0, vy = 0;
	int hp = 0;
	int facing = 0;
	int pose = 1;
	bool dead = false, awake = false, grounded = false;
	double next_attack = 0, attack_until = 0, next_jump = 0;
	std::string mode = "approach";
	double mode_until = 0, charge_sign = 1, next_charge = 0;
	// baller: its ball, anchor and chain; petter: its hawk; hawk: its petter
	int64_t ball = 0, anchor = 0, hawk = 0, owner = 0;
	std::vector<int64_t> chain;
	bool swinging = false;
	double swing_start = INF, swing_until = -1;
	double charge_until = 0;
	// scheduled shots: (time, index)
	std::vector<std::pair<double, int>> fire;
	double angle = 90; // turret head / aim, degrees
	int lane = -1;
	// speardrone spear
	int spear_left = 0;
	double spear_next = 0, spear_x = 0, spear_y = 0, spear_angle = 0;
	// mech and overseer programs
	int round = 0, left = 0;
	double phase_at = 0;
	std::string phase = "idle";
	double home_x = 0, home_y = 0, drift = 0;
	// copter missile clock
	double wreck_until = 0;
	// what the clients last saw
	double wire_x = 0, wire_y = 0;
	int wire_facing = -1000, wire_angle = -1000;
};

enum ShotKind { LINEAR, TBULLET, MISSILE, TRAIL, BOMB, STILL, FLAME, FIST };

struct Shot {
	int64_t id = 0;
	ShotKind kind = LINEAR;
	Box b;
	double vx = 0, vy = 0, ax = 0, ay = 0;
	double born = 0, expires = INF;
	bool collide = true, server_moved = false, armed = true;
	double heading = 0, speed = 0, next_trail = 0;
	double wire_x = 0, wire_y = 0;
	bool done = false;
};

struct Lane {
	int64_t generator = 0, sentry = 0;
	double sx = 0, sy = 0;
	Array path; // [[xmp, ymp, dt], ...]
	int64_t total_ms = 0;
	bool open = false;
	double next_cart = INF;
};

struct Trigger {
	int64_t id = 0;
	Box line;
	bool fired = false;
	int pending = 0;
	double next_spawn = 0;
	bool copter = false;
};

struct Worm {
	int64_t head = 0;
	std::vector<int64_t> body;
	bool up = false;
	double x = 0, y = 0, vx = 0, vy = 0, surface = 0;
	double next = INF;
	std::deque<std::pair<double, double>> trail;
};

struct Player {
	Box b;
};

struct Room {
	std::string role;
	Dictionary recipe;
	bool encounter = false;
	std::map<int64_t, Dictionary> live;
	std::vector<Box> solids, ledges, lava;
	Box bounds;
	std::vector<Lane> lanes;
	std::vector<Trigger> triggers;
	std::map<int64_t, Unit> units;
	std::vector<Shot> shots;
	// shots made this step (a deque: a new one never moves the others)
	std::deque<Shot> incoming;
	Worm worm;
	std::vector<Player> players;
	// objects the clients expire by their lifetime (carts, bursts, puffs): the
	// room's own record of them goes at the same time
	std::multimap<double, int64_t> expiring;
	// the worm's parts' last facing sent
	std::map<int64_t, int64_t> worm_facing;
	double time = 0, next_wire = 0;
	int64_t next_id = 100000;
	Rng rng;
	Array events;
	std::map<std::string, int64_t> counts;
};

// ------------------------------------------------------------------ the run

Variant load_gz_json(const String &path, std::string *error) {
	if (!FileAccess::file_exists(path)) {
		*error = py::utf8(path) + " is missing";
		return Variant();
	}
	PackedByteArray raw = FileAccess::get_file_as_bytes(path);
	if (path.ends_with(".gz")) raw = raw.decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
	std::string why;
	Variant out = py::json_loads(raw, &why);
	if (!why.empty() || out.get_type() != Variant::DICTIONARY) {
		*error = py::utf8(path) + ": " + (why.empty() ? std::string("not an object") : why);
		return Variant();
	}
	return out;
}

class EvqRun : public Run {
	int64_t seed;
	std::string error;
	// the run's difficulty (fullrun_city.h): the Elite's by default; the
	// normal Vanquished's (vq_run, fullrun_vq.cpp) its own floors and stats
	CityFlavor flavor;
	// the flavor's own world props for r4's mid and boss rooms, by role
	Dictionary encounters;
	Dictionary floors;
	Array roles;
	std::map<std::string, Room> built;

	// ---------------------------------------------------------- recipes

	Dictionary floor_recipe(const std::string &role) {
		Array rows = floors.get(py::str(role), Array());
		if (rows.is_empty()) {
			error = flavor.map + " has no recorded " + role;
			return Dictionary();
		}
		int64_t at = int64_t(role_seed(seed, role) % uint64_t(rows.size()));
		Dictionary recipe = py::deepcopy(rows[at]);
		recipe["source_seed"] = int64_t(role_seed(seed, role) & 0x7fffffff);
		return recipe;
	}

	// r4's city_mid / city_boss room, with the run's doors: the game runs its
	// fight (full_run.gd: CityMission)
	Dictionary encounter_recipe(const std::string &role) {
		const String map = role == "mid" ? "city_mid" : "city_boss";
		std::string why;
		Variant world = load_gz_json("res://data/world/" + map + "/world.json.gz", &why);
		Variant scene = load_gz_json("res://data/world/" + map + "/scene.json.gz", &why);
		if (!why.empty()) {
			error = why;
			return Dictionary();
		}
		Dictionary w = world, s = scene;
		int64_t spawn = s.get("spawn_id", w.get("spawn", 0));
		int64_t exit = s.get("portal_id", 0);
		Dictionary objects;
		Array rows = w.get("objects", Array());
		for (int64_t i = 0; i < rows.size(); i++) {
			Array row = rows[i];
			objects[int64_t(row[0])] = row[1];
		}
		auto feet_entry = [&](int64_t oid) {
			Dictionary p = objects.get(oid, Dictionary());
			int64_t fx = int64_t(num(p.get("xmp", 0))) + int64_t(num(p.get("wmp", 0))) / 2;
			int64_t fy = int64_t(num(p.get("ymp", 0))) + int64_t(num(p.get("hmp", 0)));
			return a({ fx - 10240 / 2, fy - 20480 });
		};
		Dictionary links, entries;
		entries["default"] = feet_entry(spawn);
		if (role == "mid") {
			// the room's two closed doors (r4 world 66, 68): the way in stays
			// shut (EFB's mid alike); its exit opens once the Overseer falls
			int64_t back = 0;
			for (int64_t i = 0; i < rows.size(); i++) {
				Array row = rows[i];
				Dictionary p = row[1];
				if (String(p.get("vid", "")) == "city.closeddoor" && int64_t(row[0]) != exit) back = row[0];
			}
			if (back != 0) {
				links[String::num_int64(back)] = d({ { "destination", "floor4" }, { "entry", "mid" }, { "requires", Variant() },
						{ "trigger", "disabled" } });
				entries["floor4"] = entries["default"];
			}
			links[String::num_int64(exit)] = d({ { "destination", "floor6" }, { "entry", "mid" }, { "requires", "mid_cleared" },
					{ "trigger", "native-door-boundary" } });
			entries["floor6"] = feet_entry(exit);
		} else {
			links[String::num_int64(exit)] = d({ { "destination", "lobby" }, { "external", true }, { "requires", "boss_cleared" },
					{ "trigger", "interact" } });
			entries["floor7"] = entries["default"];
		}
		Dictionary world_doc = w.duplicate(true);
		// the normal Vanquished's mid and boss are r4's rooms exactly (every
		// object), with the recorded room's own props (gdv 0, its zone)
		Dictionary own = encounters.get(py::str(role), Dictionary());
		if (own.has("props")) world_doc["props"] = Dictionary(own["props"]).duplicate(true);
		if (own.has("decoration")) world_doc["decoration"] = Dictionary(own["decoration"]).duplicate(true);
		return d({ { "schema", "evq-room-v1" }, { "role", py::str(role) }, { "variant", "r4-" + map },
				{ "spawn", entries["default"] }, { "entries", entries }, { "links", links }, { "switches", Dictionary() },
				{ "world", world_doc }, { "source_seed", int64_t(role_seed(seed, role) & 0x7fffffff) },
				{ "metadata", d({ { "spawn_marker_id", spawn }, { "spawn_footprint_mp", a({ 10240, 20480 }) },
									  { "dynamic_id_start", 100000 }, { "encounter", map },
									  { "generation", d({ { "mode", "r4-encounter" },
															  { "reason", "r4's " + map + " room; the game runs its fight (CityMission)" } }) } }) } });
	}

	Dictionary recipe_for(const std::string &role) {
		return role == "mid" || role == "boss" ? encounter_recipe(role) : floor_recipe(role);
	}

	// ---------------------------------------------------------- building

	static Kind kind_of(const String &vid, bool *known) {
		*known = true;
		if (vid == "city.gunner") return GUNNER;
		if (vid == "city.baller") return BALLER;
		if (vid == "city.petter") return PETTER;
		if (vid == "city.hawk") return HAWK;
		if (vid == "city.jtroop") return JTROOP;
		if (vid == "city.jsnipe") return JSNIPE;
		if (vid == "city.copter") return COPTER;
		if (vid == "city.csentry") return SENTRY;
		if (vid == "city.bturrethead") return TURRET;
		if (vid == "city.speardrone") return DRONE;
		if (vid == "city.mech") return MECH;
		if (vid == "city.overseer") return OVERSEER;
		*known = false;
		return GUNNER;
	}

	Room *get(const std::string &role) {
		if (!error.empty()) return nullptr;
		auto old = built.find(role);
		if (old != built.end()) return &old->second;
		Dictionary recipe = recipe_for(role);
		if (recipe.is_empty() || !error.empty()) return nullptr;
		Room &room = built[role];
		room.role = role;
		room.recipe = recipe;
		room.encounter = role == "mid" || role == "boss";
		room.rng.state = role_seed(seed, role) ^ UINT64_C(0xE7A5);
		Dictionary world = recipe["world"];
		Array rows = world.get("objects", Array());
		Dictionary metadata = recipe.get("metadata", Dictionary());
		room.next_id = int64_t(metadata.get("dynamic_id_start", 100000)) + 1000;
		double left = INF, right = -INF, top = INF, bottom = -INF;
		std::map<int64_t, Dictionary> anchors;
		for (int64_t i = 0; i < rows.size(); i++) {
			Array row = rows[i];
			int64_t oid = row[0];
			Dictionary p = Dictionary(row[1]).duplicate(true);
			room.live[oid] = p;
			int64_t terrain = int64_t(num(p.get("terraintype", 0)));
			Box b = box_of(p);
			if (terrain == 4) {
				left = std::min(left, b.x);
				right = std::max(right, b.x);
				top = std::min(top, b.y);
				bottom = std::max(bottom, b.y);
			}
			String vid = p.get("vid", "");
			if (terrain == 1 && b.w > 0 && b.h > 0) room.solids.push_back(b);
			if (terrain == 2 && b.w > 0 && b.h > 0) room.ledges.push_back(b);
			if (vid == "city.lava") room.lava.push_back(b);
		}
		room.bounds = std::isfinite(left) ? Box{ left, top, right - left, bottom - top } : Box{ 0, -1000, 4000, 1400 };
		if (room.encounter) return &room;
		// enemies
		for (auto &pair : room.live) {
			const Dictionary &p = pair.second;
			bool known = false;
			Kind kind = kind_of(p.get("vid", ""), &known);
			if (!known || int64_t(num(p.get("ownertype", 0))) != 2) continue;
			Unit u;
			u.id = pair.first;
			u.kind = kind;
			u.b = box_of(p);
			u.hp = int(num(p.get("hitpoints", 1)));
			u.facing = int(num(p.get("facing", 0)));
			u.angle = kind == TURRET ? num(p.get("facing", 90)) : 0;
			u.wire_x = u.b.x;
			u.wire_y = u.b.y;
			u.home_x = u.b.x;
			u.home_y = u.b.y;
			u.next_attack = room.rng.uniform(0.3, 1.5);
			room.units[u.id] = u;
		}
		// the baller's ball / anchor / chain and each petter's hawk (side by side)
		for (auto &pair : room.live) {
			const Dictionary &p = pair.second;
			Variant move = p.get("move", Variant());
			if (move.get_type() != Variant::DICTIONARY) continue;
			Dictionary m = move;
			int64_t base = int64_t(num(py::get(m.get("relativeto", Dictionary()), "objid", 0)));
			String vid = p.get("vid", "");
			auto owner = room.units.find(base);
			if (owner != room.units.end() && owner->second.kind == BALLER) {
				if (vid == "city.bball") owner->second.ball = pair.first;
				else if (vid.is_empty()) owner->second.anchor = pair.first;
			}
		}
		for (auto &pair : room.live) {
			const Dictionary &p = pair.second;
			if (String(p.get("vid", "")) != "city.bchain") continue;
			Variant move = p.get("move", Variant());
			int64_t base = int64_t(num(py::get(py::get(move, "relativeto", Dictionary()), "objid", 0)));
			for (auto &u : room.units)
				if (u.second.kind == BALLER && u.second.anchor == base) u.second.chain.push_back(pair.first);
		}
		for (auto &u : room.units) {
			if (u.second.kind != PETTER) continue;
			double best = 40;
			for (auto &h : room.units) {
				if (h.second.kind != HAWK || h.second.owner != 0) continue;
				double gap = std::hypot(h.second.b.x - u.second.b.x, h.second.b.y - u.second.b.y);
				if (gap < best) {
					best = gap;
					u.second.hawk = h.first;
				}
			}
			if (u.second.hawk) room.units[u.second.hawk].owner = u.first;
		}
		// cart lanes
		Array lanes = metadata.get("lanes", Array());
		for (int64_t i = 0; i < lanes.size(); i++) {
			Dictionary l = lanes[i];
			Lane lane;
			lane.generator = l.get("generator", 0);
			lane.sentry = l.get("sentry", 0);
			Array start = l.get("start", Array());
			if (start.size() == 2) {
				lane.sx = num(start[0]);
				lane.sy = num(start[1]);
			}
			lane.path = l.get("path", Array());
			for (int64_t j = 0; j < lane.path.size(); j++) lane.total_ms += int64_t(num(Array(lane.path[j])[2]));
			auto sentry = room.units.find(lane.sentry);
			if (sentry != room.units.end()) sentry->second.lane = int(room.lanes.size());
			else {
				lane.open = true; // (no sentry: the lane runs)
				lane.next_cart = room.rng.uniform(0.6, 1.5);
			}
			room.lanes.push_back(lane);
		}
		// trigger lines and the worm
		for (auto &pair : room.live) {
			const Dictionary &p = pair.second;
			String vid = p.get("vid", "");
			if (vid.is_empty() && int64_t(num(p.get("trigger", 0))) == 1 && !p.has("move")) {
				Trigger t;
				t.id = pair.first;
				t.line = box_of(p);
				t.copter = room.rng.chance(evq::TRIGGER_COPTER);
				room.triggers.push_back(t);
			}
			if (vid == "city.whead" && flavor.worm) room.worm.head = pair.first;
			if (vid == "city.wbody" && flavor.worm) room.worm.body.push_back(pair.first);
		}
		if (room.worm.head) room.worm.next = room.rng.uniform(6.4, 7.6);
		return &room;
	}

	// ---------------------------------------------------------- events

	// the flavor's stats over the props of an object the run creates (the
	// normal Vanquished's; nothing for the Elite run): only those it has
	void restat(Dictionary p) const {
		if (flavor.stats.is_empty()) return;
		Variant row = flavor.stats.get(p.get("vid", ""), Variant());
		if (row.get_type() != Variant::DICTIONARY) return;
		Dictionary r = row;
		for (const char *key : { "hitpoints", "damage", "hitboxdamage", "armor", "lifetime" })
			if (r.has(key) && p.has(key)) p[key] = r[key];
	}
	Variant stat_of(const char *vid, const char *key, int64_t elite) const {
		Dictionary r = flavor.stats.get(vid, Dictionary());
		return r.get(key, elite);
	}

	void emit_props(Room &room, int64_t id, const Dictionary &values) {
		auto found = room.live.find(id);
		if (found != room.live.end()) found->second.merge(values, true);
		room.events.push_back(d({ { "kind", "props" }, { "id", id }, { "values", values } }));
	}
	void emit_anim(Room &room, int64_t id, int anim, int ms) {
		emit_props(room, id, d({ { "animprops", d({ { "animid", anim }, { "time", ms } }) } }));
	}
	void emit_sound(Room &room, int64_t id, const char *name) {
		room.events.push_back(d({ { "kind", "playsound" }, { "id", id }, { "soundname", name } }));
	}
	void emit_move(Room &room, int64_t id, double x, double y) {
		auto found = room.live.find(id);
		if (found != room.live.end()) {
			found->second["xmp"] = mp(x);
			found->second["ymp"] = mp(y);
		}
		room.events.push_back(d({ { "kind", "move" }, { "id", id }, { "x", mp(x) }, { "y", mp(y) }, { "dt", 50 } }));
	}
	int64_t create(Room &room, Dictionary props, double x, double y) {
		restat(props);
		int64_t id = room.next_id++;
		props["xmp"] = mp(x);
		props["ymp"] = mp(y);
		room.live[id] = props;
		if (props.has("lifetime")) room.expiring.insert({ room.time + num(props["lifetime"]) / 1000.0 + 0.25, id });
		room.events.push_back(d({ { "kind", "create" }, { "id", id }, { "props", props } }));
		room.counts[py::utf8(String(props.get("vid", "")))]++;
		return id;
	}
	void destroy(Room &room, int64_t id, int reason) {
		if (room.live.erase(id)) room.events.push_back(d({ { "kind", "destroy" }, { "id", id }, { "reason", reason } }));
	}
	void set_facing(Room &room, Unit &u, int facing) {
		if (u.facing == facing) return;
		u.facing = facing;
		emit_props(room, u.id, d({ { "facing", facing } }));
	}
	void set_pose(Room &room, Unit &u, int pose) {
		if (u.pose == pose) return;
		u.pose = pose;
		emit_props(room, u.id, d({ { "pose", pose } }));
	}

	// a shot the clients move by its own velocity (and accel), as the live
	// server sends them
	Shot &fire(Room &room, const char *vid, double cx, double cy, double angle_deg, double speed, ShotKind kind = LINEAR,
			double life_s = -1, bool vel_on_wire = true, const Dictionary &extra = Dictionary()) {
		Dictionary p = evq::shot_props(vid);
		restat(p);
		if ((kind == LINEAR || kind == TBULLET) && flavor.speeds.has(vid)) speed = num(flavor.speeds[vid], speed);
		Box b{ 0, 0, num(p.get("wmp", 0)) / MP, num(p.get("hmp", 0)) / MP };
		b.x = cx - b.w / 2;
		b.y = cy - b.h / 2;
		double vx = std::cos(rad(angle_deg)) * speed, vy = std::sin(rad(angle_deg)) * speed;
		if (life_s > 0) p["lifetime"] = int64_t(std::llround(life_s * 1000));
		if (bool(p.get("rotate", false))) p["facing"] = int64_t(std::llround(wrap(angle_deg)));
		if (vel_on_wire && speed > 0)
			p["move"] = d({ { "vel", d({ { "xvel", int64_t(std::llround(vx * VEL)) }, { "yvel", int64_t(std::llround(vy * VEL)) } }) } });
		p.merge(extra, true);
		Shot s;
		s.id = create(room, p, b.x, b.y);
		s.kind = kind;
		s.b = b;
		s.vx = vx;
		s.vy = vy;
		s.born = room.time;
		s.expires = room.time + num(p.get("lifetime", 5000)) / 1000.0;
		s.server_moved = !vel_on_wire;
		s.wire_x = b.x;
		s.wire_y = b.y;
		s.heading = angle_deg;
		s.speed = speed;
		room.incoming.push_back(s);
		return room.incoming.back();
	}

	// ---------------------------------------------------------- terrain

	bool solid_at(const Room &room, const Box &b) const {
		for (const Box &s : room.solids)
			if (b.overlaps(s)) return true;
		return false;
	}
	// the surface a body standing at x..x+w with its feet near `feet` stands on
	bool support(const Room &room, double x, double w, double feet, double reach = 3.0) const {
		for (const Box &s : room.solids)
			if (x + w > s.x + 1 && x < s.r() - 1 && std::abs(s.y - feet) <= reach) return true;
		for (const Box &s : room.ledges)
			if (x + w > s.x + 1 && x < s.r() - 1 && std::abs(s.y - feet) <= reach) return true;
		return false;
	}
	// r4's move_actor over the room's solids (and ledges from above)
	void move_body(const Room &room, Unit &u, double dt, double gravity, bool ledges) {
		u.vy += gravity * dt;
		Box old = u.b;
		// x
		double nx = u.b.x + u.vx * dt;
		Box test{ nx, u.b.y + 0.5, u.b.w, u.b.h - 1.0 };
		bool blocked_x = false;
		for (const Box &s : room.solids) {
			if (!test.overlaps(s)) continue;
			blocked_x = true;
			nx = u.vx > 0 ? std::min(nx, s.x - u.b.w) : std::max(nx, s.r());
		}
		if (blocked_x) u.vx = 0;
		u.b.x = nx;
		// y
		double ny = u.b.y + u.vy * dt;
		bool landed = false;
		for (const Box &s : room.solids) {
			Box t{ u.b.x + 0.5, ny, u.b.w - 1.0, u.b.h };
			if (!t.overlaps(s)) continue;
			if (u.vy >= 0 && old.b() <= s.y + 1.0) {
				ny = s.y - u.b.h;
				landed = true;
			} else if (u.vy < 0 && old.y >= s.b() - 1.0) {
				ny = s.b();
			}
			u.vy = 0;
		}
		if (ledges && u.vy >= 0) {
			for (const Box &s : room.ledges) {
				if (old.b() <= s.y + 1.0 && ny + u.b.h >= s.y && u.b.x + u.b.w > s.x && u.b.x < s.r()) {
					ny = std::min(ny, s.y - u.b.h);
					landed = true;
					u.vy = 0;
				}
			}
		}
		u.b.y = ny;
		u.grounded = landed;
	}

	const Player *nearest(const Room &room, double x, double y, double reach = INF) const {
		const Player *best = nullptr;
		double bd = reach;
		for (const Player &p : room.players) {
			double gap = std::hypot(p.b.cx() - x, p.b.cy() - y);
			if (gap <= bd) {
				bd = gap;
				best = &p;
			}
		}
		return best;
	}

	// ---------------------------------------------------------- deaths

	void kill(Room &room, Unit &u, int reason, bool host_removed) {
		if (u.dead) return;
		u.dead = true;
		if (!host_removed) destroy(room, u.id, reason);
		else room.live.erase(u.id);
		room.counts[std::string("killed.") + std::to_string(int(u.kind))]++;
		// MEASURED: a baller's ball and chain go with it (destroy reason 1, 48 / 144)
		for (int64_t part : u.chain) destroy(room, part, 1);
		if (u.ball) destroy(room, u.ball, 1);
		if (u.anchor) destroy(room, u.anchor, 1);
		if (u.kind == PETTER && u.hawk) {
			// R4: the handler's hawk goes with it
			auto h = room.units.find(u.hawk);
			if (h != room.units.end() && !h->second.dead) {
				h->second.dead = true;
				destroy(room, h->first, 1);
			}
		}
		if (u.kind == SENTRY && u.lane >= 0 && u.lane < int(room.lanes.size())) {
			Lane &lane = room.lanes[u.lane];
			if (!lane.open) {
				lane.open = true;
				lane.next_cart = room.time + room.rng.uniform(0.6, 1.5);
			}
		}
		if (u.kind == COPTER) {
			// MEASURED: a downed copter's wreck (city.ccopter, smoke trail) falls
			// and leaves a city.crubble ledge where it lands (10 / 5)
			Dictionary p = evq::shot_props("city.ccopter");
			p["facing"] = u.facing;
			Unit w;
			w.kind = WRECK;
			w.b = u.b;
			w.vx = u.vx * 0.4;
			w.vy = 40;
			w.id = create(room, p, u.b.x, u.b.y);
			w.wreck_until = room.time + 6.0;
			w.wire_x = w.b.x;
			w.wire_y = w.b.y;
			room.units[w.id] = w;
		}
		if (u.kind == MECH) {
			// MEASURED (one kill): its rubble at (+42, +216) px from its top-left
			create(room, evq::shot_props("city.mechrubble"), u.b.x + 42, u.b.y + 216);
		}
	}

	// ---------------------------------------------------------- the floor AI

	void lanes_step(Room &room) {
		for (Lane &lane : room.lanes) {
			if (!lane.open || room.time < lane.next_cart || lane.path.is_empty()) continue;
			bool evil = room.rng.chance(evq::EVIL_CHANCE);
			Dictionary p = d({ { "wmp", 20480 }, { "hmp", 8192 }, { "lifetime", lane.total_ms }, { "terraintype", 2 },
					{ "vid", evil ? "city.evilcart" : "city.cart" } });
			if (evil) {
				p["ownertype"] = 2;
				p["hitboxdamage"] = 25;
			}
			Array points;
			for (int64_t j = 0; j < lane.path.size(); j++) {
				Array leg = lane.path[j];
				points.push_back(d({ { "xmp", int64_t(num(leg[0])) }, { "ymp", int64_t(num(leg[1])) }, { "dt", int64_t(num(leg[2])) } }));
			}
			p["move"] = d({ { "waypoint", d({ { "points", points } }) } });
			create(room, p, lane.sx / MP, lane.sy / MP);
			lane.next_cart = room.time + room.rng.uniform(evq::CART_PERIOD_LO, evq::CART_PERIOD_HI);
		}
	}

	void triggers_step(Room &room) {
		for (Trigger &t : room.triggers) {
			if (!t.fired) {
				for (const Player &p : room.players) {
					if (p.b.x < t.line.r() && p.b.r() > t.line.x && p.b.y <= t.line.y && p.b.b() >= t.line.y) {
						t.fired = true;
						t.pending = t.copter ? 1 : evq::WAVE_SIZES[room.rng.pick(int(sizeof(evq::WAVE_SIZES) / sizeof(int)))];
						t.next_spawn = room.time + room.rng.uniform(0.05, 0.3);
						break;
					}
				}
				continue;
			}
			if (t.pending <= 0 || room.time < t.next_spawn) continue;
			if (t.copter) {
				Dictionary p = evq::shot_props("city.copter");
				spawn_unit(room, p, COPTER, room.bounds.r() - 100, t.line.y);
			} else {
				bool snipe = room.rng.chance(0.5);
				Dictionary p = evq::shot_props(snipe ? "city.jsnipe" : "city.jtroop");
				double x = room.rng.uniform(room.bounds.x + 32, room.bounds.r() - 56);
				spawn_unit(room, p, snipe ? JSNIPE : JTROOP, x, room.bounds.y);
			}
			t.pending--;
			t.next_spawn = room.time + room.rng.uniform(0.1, 0.5);
			if (t.pending == 0) destroy(room, t.id, 1);
		}
	}

	void spawn_unit(Room &room, Dictionary props, Kind kind, double x, double y) {
		restat(props);
		Unit u;
		u.kind = kind;
		u.b = { x, y, num(props.get("wmp", 0)) / MP, num(props.get("hmp", 0)) / MP };
		u.hp = int(num(props.get("hitpoints", 1)));
		u.id = create(room, props, x, y);
		u.awake = true;
		u.wire_x = x;
		u.wire_y = y;
		u.next_attack = room.time + room.rng.uniform(0.05, 0.5);
		u.mode_until = room.time + 0.05;
		u.home_x = x;
		u.home_y = y;
		if (kind == COPTER) u.next_attack = room.time + room.rng.uniform(1.0, 2.0);
		room.units[u.id] = u;
	}

	void infantry_step(Room &room, Unit &u, double dt) {
		const Player *target = nearest(room, u.b.cx(), u.b.cy(), u.awake ? INF : evq::WAKE);
		if (target && !u.awake) u.awake = true;
		double sign = u.facing == 180 ? -1.0 : 1.0;
		if (target) {
			double dx = target->b.cx() - u.b.cx(), dy = target->b.cy() - u.b.cy();
			bool busy = room.time < u.attack_until;
			if (!busy) set_facing(room, u, dx >= 0 ? 0 : 180);
			sign = u.facing == 180 ? -1.0 : 1.0;
			double walk = u.kind == PETTER ? evq::PETTER_WALK : evq::WALK;
			double want = busy || std::abs(dx) < evq::STOP_DX ? 0.0 : (dx >= 0 ? walk : -walk);
			// INFERRED: a walker stops at its platform's edge (the recorded units
			// stay on their platforms; r4 walks off)
			if (want != 0 && u.grounded) {
				double ahead = want > 0 ? u.b.r() + 2 : u.b.x - 2;
				if (!support(room, ahead - 1, 2, u.b.b())) want = 0;
			}
			u.vx = approach(u.vx, want, evq::GROUND_ACCEL * dt);
			// R4: a jump to a surface 40-87 px up, within 140 px across
			if (u.grounded && dy < -50 && std::abs(dx) < 325 && room.time >= u.next_jump) {
				const Box *best = nullptr;
				auto consider = [&](const Box &s) {
					double rise = u.b.b() - s.y;
					if (rise > 40 && rise < 87.5 && std::abs(s.cx() - u.b.cx()) < 140)
						if (!best || std::abs(s.cx() - target->b.cx()) < std::abs(best->cx() - target->b.cx())) best = &s;
				};
				for (const Box &s : room.ledges) consider(s);
				for (const Box &s : room.solids) consider(s);
				if (best) {
					u.vx = std::clamp((best->cx() - u.b.cx()) * 1.6, -evq::JUMP_VX, evq::JUMP_VX);
					u.vy = evq::JUMP_VY;
					u.next_jump = room.time + evq::JUMP_COOLDOWN;
					set_pose(room, u, 1);
				}
			}
			if (room.time >= u.next_attack && !busy) {
				double ady = std::abs(dy), adx = std::abs(dx);
				if (u.kind == GUNNER && ady < evq::GUNNER_REACH_Y && adx < evq::GUNNER_REACH_X) {
					set_pose(room, u, 4);
					emit_anim(room, u.id, 5, 1386);
					for (int i = 0; i < 3; i++) u.fire.push_back({ room.time + evq::GUNNER_SHOTS[i], i });
					u.attack_until = room.time + 1.386;
					u.next_attack = room.time + evq::GUNNER_PERIOD;
				} else if (u.kind == PETTER && ady < evq::GUNNER_REACH_Y && adx < evq::PETTER_REACH_X) {
					emit_anim(room, u.id, 6, 1386);
					u.fire.push_back({ room.time + 0.5, 0 });
					auto h = room.units.find(u.hawk);
					if (h != room.units.end() && !h->second.dead) {
						h->second.mode = "charge";
						h->second.charge_until = room.time + 1.1;
						h->second.charge_sign = dx >= 0 ? 1 : -1;
					}
					u.attack_until = room.time + 1.386;
					u.next_attack = room.time + evq::PETTER_PERIOD;
				} else if (u.kind == BALLER && ady < evq::GUNNER_REACH_Y && adx < evq::BALLER_REACH_X) {
					set_pose(room, u, 4);
					emit_anim(room, u.id, 4, 1254);
					emit_sound(room, u.id, "city.baller");
					u.swing_start = room.time + 0.33;
					u.swing_until = room.time + 1.1;
					u.attack_until = room.time + 1.254;
					u.next_attack = room.time + evq::BALLER_PERIOD;
				}
			}
		} else {
			u.vx = approach(u.vx, 0, evq::GROUND_ACCEL * dt);
		}
		move_body(room, u, dt, evq::GRAVITY, true);
		if (u.grounded && room.time >= u.attack_until) set_pose(room, u, std::abs(u.vx) > 1 ? 5 : 4);
		// scheduled shots
		for (size_t i = 0; i < u.fire.size();) {
			if (room.time < u.fire[i].first) {
				i++;
				continue;
			}
			double s = u.facing == 180 ? -1.0 : 1.0;
			if (u.kind == GUNNER) fire(room, "city.gshot", u.b.cx() + s * 20, u.b.cy() - 14, s > 0 ? 0 : 180, evq::GSHOT_SPEED);
			else if (u.kind == PETTER) fire(room, "city.gshot", u.b.cx() + s * 13.5, u.b.cy() - 15, s > 0 ? 0 : 180, evq::GSHOT_SPEED);
			u.fire.erase(u.fire.begin() + i);
		}
		// the baller's swing: its ball reaches out, then back (R4 180 / 35 client px)
		if (u.kind == BALLER && u.ball) {
			bool on = room.time >= u.swing_start && room.time <= u.swing_until;
			if (on != u.swinging) {
				u.swinging = on;
				double reach = on ? evq::HAMMER_REACH : 18.5;
				double s = u.facing == 180 ? -1.0 : 1.0;
				emit_props(room, u.ball, d({ { "move", d({ { "relativeto", d({ { "objid", u.id } }) },
														 { "to", d({ { "xmp", mp(s * reach) }, { "ymp", 1280 } }) } }) },
												 { "damage", stat_of("city.bball", "damage", 15) } }));
			}
		}
		// lava or a fall out of the room
		if (u.b.y > room.bounds.b() + 200) kill(room, u, 1, false);
	}

	void hawk_step(Room &room, Unit &u, double dt) {
		auto owner = room.units.find(u.owner);
		if (u.mode == "charge" && room.time < u.charge_until) {
			u.vx = approach(u.vx, u.charge_sign * 312.0, 469.0 * dt);
			u.vy = approach(u.vy, 0, 200.0 * dt);
		} else {
			u.mode = "follow";
			if (owner == room.units.end() || owner->second.dead) {
				u.vx = approach(u.vx, 0, 200 * dt);
				u.vy = approach(u.vy, 0, 200 * dt);
			} else {
				// R4: it keeps beside its handler
				double dx = owner->second.b.x - 12 - u.b.x, dy = owner->second.b.y - u.b.y;
				u.vx = std::clamp(dx * 3.0, -200.0, 200.0);
				u.vy = std::clamp(dy * 3.0, -200.0, 200.0);
			}
		}
		u.b.x += u.vx * dt;
		u.b.y += u.vy * dt;
		if (std::abs(u.vx) > 1) set_facing(room, u, u.vx >= 0 ? 0 : 180);
	}

	void flyer_step(Room &room, Unit &u, double dt) {
		const Player *t = nearest(room, u.b.cx(), u.b.cy());
		bool snipe = u.kind == JSNIPE;
		if (!t) {
			u.vx = approach(u.vx, 0, 160 * dt);
			u.vy = approach(u.vy, 0, 160 * dt);
		} else {
			double dx = t->b.cx() - u.b.cx(), dy = t->b.cy() - u.b.cy(), dist = std::hypot(dx, dy);
			if (room.time >= u.mode_until) {
				if (u.mode == "shoot") {
					u.mode = dist < 180 ? "retreat" : "approach";
					u.mode_until = room.time + room.rng.uniform(0.55, 0.95);
				} else if (u.mode == "charge") {
					u.mode = "retreat";
					u.mode_until = room.time + 0.6;
				} else if (room.time >= u.next_attack) {
					// R4 start_volley: anim by the aim's slope, the volley along it
					double slope = deg(std::atan2(dy, std::max(1.0, std::abs(dx))));
					set_facing(room, u, dx >= 0 ? 0 : 180);
					int slot = snipe ? (slope < -20 ? 3 : slope > 20 ? 4 : 2) : (slope < -20 ? 2 : slope > 20 ? 4 : 3);
					emit_anim(room, u.id, slot, 1320);
					set_pose(room, u, 1);
					u.mode = "shoot";
					u.mode_until = room.time + 1.32;
					if (snipe) u.fire.push_back({ room.time + 0.5, 0 });
					else
						for (int i = 0; i < 3; i++) u.fire.push_back({ room.time + evq::TROOP_SHOTS[i], i });
					u.angle = room.rng.uniform(2.0, 6.0); // R4 spread
					u.next_attack = room.time + (snipe ? 3.6 : room.rng.uniform(1.9, 2.25));
				} else if (std::abs(dy) < 30 && std::abs(dx) > 30 && std::abs(dx) < 300 && room.time >= u.next_charge) {
					u.mode = "charge";
					u.charge_sign = dx >= 0 ? 1 : -1;
					u.mode_until = room.time + 0.75;
					u.next_charge = room.time + 4.0;
				} else {
					u.mode = dist < 90 ? "retreat" : "approach";
					u.mode_until = room.time + 0.35;
				}
			}
			if (u.mode == "shoot") {
				u.vx = approach(u.vx, 0, 195 * dt);
				u.vy = approach(u.vy, 0, 195 * dt);
			} else {
				set_facing(room, u, dx >= 0 ? 0 : 180);
				double wx, wy, accel = evq::FLY_ACCEL;
				if (u.mode == "charge") {
					wx = u.charge_sign * 312.5;
					wy = 0;
					accel = 469;
					set_pose(room, u, 2);
				} else if (u.mode == "retreat") {
					wx = -(dx >= 0 ? 1 : -1) * 150.0;
					wy = dy > 0 ? -60.0 : 45.0;
				} else {
					double gx = dx, gy = dy - room.rng.uniform(50, 80);
					double len = std::max(1.0, std::hypot(gx, gy)), speed = std::min(evq::FLY_MAX, len * 0.9);
					wx = gx / len * speed;
					wy = gy / len * speed;
				}
				if (u.mode != "charge") set_pose(room, u, std::abs(wy) > std::abs(wx) ? 3 : 2);
				u.vx = approach(u.vx, wx, accel * dt);
				u.vy = approach(u.vy, wy, accel * dt);
			}
		}
		u.vy = std::clamp(u.vy, -evq::FLY_MAX * 1.6, evq::FLY_MAX * 1.6);
		move_body(room, u, dt, 0, false);
		for (size_t i = 0; i < u.fire.size();) {
			if (room.time < u.fire[i].first) {
				i++;
				continue;
			}
			int index = u.fire[i].second;
			u.fire.erase(u.fire.begin() + i);
			if (!t) continue;
			double s = u.facing == 180 ? -1.0 : 1.0;
			// MEASURED origins: jtroop (+22, -5), jsnipe (+25, -6.5) from the centre
			double ox = u.b.cx() + s * (snipe ? 25 : 22), oy = u.b.cy() - (snipe ? 6.5 : 5);
			if ((t->b.cx() - u.b.cx()) * s < 0) continue; // R4: no shot behind it
			double spread = snipe ? 0 : (index == 0 ? -u.angle : index == 2 ? u.angle : 0);
			double aim = deg(std::atan2(t->b.cy() - oy, std::max(0.01, std::abs(t->b.cx() - ox)))) + spread;
			aim = std::clamp(aim, -88.0, 88.0);
			double heading = s > 0 ? aim : 180 - aim;
			Shot &shot = fire(room, snipe ? "city.jsshot" : "city.jtshot", ox, oy, heading, snipe ? evq::JSSHOT_SPEED : evq::JTSHOT_SPEED);
			emit_sound(room, shot.id, snipe ? "city.snipe" : "city.shoot");
		}
	}

	void copter_step(Room &room, Unit &u, double dt) {
		const Player *t = nearest(room, u.b.cx(), u.b.cy());
		if (t) {
			double dx = t->b.cx() - u.b.cx(), dy = t->b.cy() - evq::COPTER_HOVER - u.b.cy();
			double len = std::max(1.0, std::hypot(dx, dy)), speed = std::min(evq::COPTER_SPEED, len);
			u.vx = approach(u.vx, dx / len * speed, evq::COPTER_ACCEL * dt);
			u.vy = approach(u.vy, dy / len * speed, evq::COPTER_ACCEL * dt);
			set_facing(room, u, u.vx >= 0 ? 0 : 180);
			if (room.time >= u.next_attack) {
				// MEASURED: anim 1 and a cmissile from below its nose (+42, -17 from
				// the centre, p50), every 2.8-3.8 s
				emit_anim(room, u.id, 1, 594);
				double s = u.facing == 180 ? -1.0 : 1.0;
				Shot &m = fire(room, "city.cmissile", u.b.cx() + s * 20, u.b.cy() + 8, 90, 10, MISSILE, -1, false);
				m.heading = 90;
				emit_sound(room, m.id, "city.coptermissile");
				u.next_attack = room.time + room.rng.uniform(2.8, 3.8);
			}
		} else {
			u.vx = approach(u.vx, 0, 100 * dt);
			u.vy = approach(u.vy, 0, 100 * dt);
		}
		move_body(room, u, dt, 0, false);
	}

	void wreck_step(Room &room, Unit &u, double dt) {
		// R4: the wreck falls (350 client px/s^2)
		u.vy += 175.0 * dt;
		Box old = u.b;
		u.b.x += u.vx * dt;
		u.b.y += u.vy * dt;
		bool landed = false;
		for (const Box &s : room.solids)
			if (u.b.overlaps(s) && old.b() <= s.y + 2) landed = true;
		for (const Box &s : room.ledges)
			if (u.b.overlaps(s) && old.b() <= s.y + 2) landed = true;
		if (landed || room.time >= u.wreck_until) {
			u.dead = true;
			destroy(room, u.id, 1);
			if (landed) create(room, evq::shot_props("city.crubble"), u.b.x, std::round(u.b.b() - 25));
		}
	}

	void sentry_step(Room &room, Unit &u) {
		const Player *t = nearest(room, u.b.cx(), u.b.cy(), evq::SENTRY_RANGE);
		if (!t) return;
		double dx = t->b.cx() - u.b.cx();
		if (room.time >= u.next_attack && u.fire.empty()) {
			set_facing(room, u, dx >= 0 ? 0 : 180);
			emit_anim(room, u.id, 3, 990);
			emit_sound(room, u.id, "city.sentryshoott");
			u.fire.push_back({ room.time + evq::SENTRY_WINDUP, 0 });
			u.next_attack = room.time + room.rng.uniform(2.3, 2.6);
		}
		for (size_t i = 0; i < u.fire.size();) {
			if (room.time < u.fire[i].first) {
				i++;
				continue;
			}
			u.fire.erase(u.fire.begin() + i);
			double s = u.facing == 180 ? -1.0 : 1.0;
			double ox = u.b.cx() + s * 8, oy = u.b.cy() - 18;
			double aim = deg(std::atan2(t->b.cy() - oy, t->b.cx() - ox)) + room.rng.uniform(-20, 20);
			Shot &shot = fire(room, "city.csbullet", ox, oy, aim, evq::CSBULLET_SPEED);
			emit_sound(room, shot.id, "city.sentryshootc");
		}
	}

	void turret_step(Room &room, Unit &u, double dt) {
		const Player *t = nearest(room, u.b.cx(), u.b.cy(), evq::TURRET_RANGE);
		if (!t) return;
		double want = deg(std::atan2(t->b.cy() - u.b.cy(), t->b.cx() - u.b.cx()));
		double diff = wrap(want - u.angle);
		u.angle = wrap(u.angle + std::clamp(diff, -evq::TURRET_TURN * dt, evq::TURRET_TURN * dt));
		if (room.time >= u.next_attack && u.fire.empty() && std::abs(diff) < evq::TURRET_AIMED) {
			emit_anim(room, u.id, 2, 858);
			u.fire.push_back({ room.time + 0.48, 0 });
			u.next_attack = room.time + room.rng.uniform(2.0, 3.5);
		}
		for (size_t i = 0; i < u.fire.size();) {
			if (room.time < u.fire[i].first) {
				i++;
				continue;
			}
			u.fire.erase(u.fire.begin() + i);
			double life = room.rng.uniform(0.57, 1.1);
			fire(room, "city.tbullet", u.b.cx() + std::cos(rad(u.angle)) * 8, u.b.cy() + std::sin(rad(u.angle)) * 8, u.angle,
					evq::TBULLET_SPEED, TBULLET, life);
		}
	}

	void drone_step(Room &room, Unit &u, double dt) {
		const Player *t = nearest(room, u.b.cx(), u.b.cy(), u.awake ? INF : evq::WAKE);
		if (t) u.awake = true;
		if (u.spear_left > 0) {
			u.vx = u.vy = 0;
			if (room.time >= u.spear_next) {
				int index = 7 - u.spear_left;
				if (index == 0) emit_sound(room, u.id, "city.dronespear");
				double x = u.spear_x + std::cos(rad(u.spear_angle)) * 15.5 * index;
				double y = u.spear_y + std::sin(rad(u.spear_angle)) * 15.5 * index;
				fire(room, "city.spearpart", x, y, u.spear_angle, 0, STILL);
				u.spear_left--;
				u.spear_next = room.time + 0.14;
			}
			return;
		}
		if (!t) return;
		double dx = t->b.cx() - u.b.cx(), dy = t->b.cy() - u.b.cy(), dist = std::hypot(dx, dy);
		set_facing(room, u, dx >= 0 ? 0 : 180);
		if (u.phase == "windup") {
			u.vx = u.vy = 0;
			if (room.time >= u.phase_at) {
				double s = u.facing == 180 ? -1.0 : 1.0;
				u.spear_x = u.b.cx() + s * 12.5;
				u.spear_y = u.b.cy() + 2;
				u.spear_angle = deg(std::atan2(t->b.cy() - u.spear_y, t->b.cx() - u.spear_x));
				u.spear_left = 7;
				u.spear_next = room.time;
				u.phase = "idle";
				u.next_attack = room.time + room.rng.uniform(1.9, 2.4);
			}
			return;
		}
		if (dist < evq::DRONE_RANGE && room.time >= u.next_attack) {
			u.phase = "windup";
			u.phase_at = room.time + 0.45;
			emit_anim(room, u.id, 1, 924);
			return;
		}
		double sx = dist > evq::DRONE_KEEP ? dx / dist : -dx / std::max(1.0, dist) * 0.5;
		double sy = dist > evq::DRONE_KEEP ? dy / dist : -dy / std::max(1.0, dist) * 0.5;
		u.vx = approach(u.vx, sx * evq::DRONE_SPEED, 200 * dt);
		u.vy = approach(u.vy, sy * evq::DRONE_SPEED, 200 * dt);
		move_body(room, u, dt, 0, false);
	}

	void mech_step(Room &room, Unit &u) {
		const Player *t = nearest(room, u.b.cx(), u.b.cy(), u.awake ? INF : evq::MECH_WAKE);
		if (!t) return;
		u.awake = true;
		double s = u.facing == 180 ? -1.0 : 1.0;
		double ox = u.b.cx() + s * 15, oy = u.b.cy() - 29;
		if (u.phase == "idle" && room.time >= u.phase_at) {
			set_facing(room, u, t->b.cx() >= u.b.cx() ? 0 : 180);
			emit_sound(room, u.id, "city.mechflamet");
			emit_anim(room, u.id, 1, 1980);
			u.phase = "flames";
			u.left = 10;
			u.phase_at = room.time + 2.026;
		} else if (u.phase == "flames" && room.time >= u.phase_at) {
			emit_sound(room, u.id, "city.mechflame");
			emit_anim(room, u.id, 2, 396);
			double aim = deg(std::atan2(t->b.cy() - oy, t->b.cx() - ox)) + room.rng.uniform(-15, 15);
			// the live flame's law: vel, slowing by 9 units/ms against its flight
			// to a stop (MEASURED xaccel 8 / yaccel 4 for a (-31412, -17585) vel)
			double ux = std::cos(rad(aim)), uy = std::sin(rad(aim));
			int64_t xvel = std::llround(ux * evq::FLAME_SPEED * VEL), yvel = std::llround(uy * evq::FLAME_SPEED * VEL);
			int64_t xa = std::llround(-ux * 9.0), ya = std::llround(-uy * 9.0);
			Dictionary vel = d({ { "xvel", xvel }, { "yvel", yvel }, { "xaccel", xa }, { "yaccel", ya } });
			vel["minxvel"] = xvel < 0 ? int64_t(-50000) : int64_t(0);
			vel["maxxvel"] = xvel < 0 ? int64_t(0) : int64_t(50000);
			vel["minyvel"] = yvel < 0 ? int64_t(-50000) : int64_t(0);
			vel["maxyvel"] = yvel < 0 ? int64_t(0) : int64_t(50000);
			Shot &f = fire(room, "city.mechflame", ox, oy, aim, evq::FLAME_SPEED, FLAME, -1, false, d({ { "move", d({ { "vel", vel } }) } }));
			f.ax = double(xa) * 1000.0 / VEL;
			f.ay = double(ya) * 1000.0 / VEL;
			if (--u.left > 0) u.phase_at = room.time + 0.42;
			else if (u.round++ % 2 == 0) {
				emit_sound(room, u.id, "city.mechfistt");
				emit_anim(room, u.id, 3, 2970);
				u.phase = "fists";
				u.left = 2;
				u.phase_at = room.time + 0.8;
			} else {
				u.phase = "idle";
				u.phase_at = room.time + 0.07;
			}
		} else if (u.phase == "fists" && room.time >= u.phase_at) {
			double aim = deg(std::atan2(t->b.cy() - oy, t->b.cx() - ox));
			int64_t xa = std::llround(std::cos(rad(aim)) * 29.0), ya = std::llround(std::sin(rad(aim)) * 29.0);
			Shot &f = fire(room, "city.mechfist", ox, oy, aim, 0, FIST, -1, false,
					d({ { "move", d({ { "vel", d({ { "xaccel", xa }, { "yaccel", ya } }) } }) } }));
			f.ax = double(xa) * 1000.0 / VEL;
			f.ay = double(ya) * 1000.0 / VEL;
			f.collide = false;
			if (--u.left > 0) u.phase_at = room.time + 0.4;
			else {
				u.phase = "idle";
				u.phase_at = room.time + 2.6;
			}
		}
	}

	void overseer_step(Room &room, Unit &u, double dt) {
		const Player *t = nearest(room, u.b.cx(), u.b.cy(), u.awake ? INF : evq::OVERSEER_WAKE);
		if (!t) return;
		if (!u.awake) {
			u.awake = true;
			emit_anim(room, u.id, 3, 1254);
			u.phase = "guns";
			u.left = 5;
			u.phase_at = room.time + 1.4;
		}
		// it drifts over the target at its own height (FIT)
		double want = std::clamp(t->b.cx() - u.b.cx(), -evq::OVERSEER_DRIFT, evq::OVERSEER_DRIFT);
		u.vx = approach(u.vx, want, 30 * dt);
		u.drift += dt;
		u.vy = std::sin(u.drift * 1.3) * 6.0;
		move_body(room, u, dt, 0, false);
		if (room.time < u.phase_at) return;
		if (u.phase == "guns") {
			emit_anim(room, u.id, 4, 462);
			u.fire.push_back({ room.time + 0.16, 0 });
			u.fire.push_back({ room.time + 0.30, 1 });
			if (--u.left > 0) u.phase_at = room.time + 0.48;
			else {
				u.phase = "pause";
				u.phase_at = room.time + 1.2;
			}
		} else if (u.phase == "pause") {
			emit_anim(room, u.id, 0, 1386);
			u.phase = "bombs";
			u.left = 5;
			u.phase_at = room.time + 1.4;
		} else if (u.phase == "bombs") {
			emit_anim(room, u.id, 1, 396);
			Shot &b = fire(room, "city.overseerb", u.b.x + 90, u.b.y + 90, 90, 0, BOMB, -1, false);
			b.vx = room.rng.uniform(-40, 40);
			b.vy = 0;
			b.collide = true;
			if (--u.left > 0) u.phase_at = room.time + 0.42;
			else {
				u.phase = "guns";
				u.left = 5;
				u.phase_at = room.time + 2.0;
			}
		}
		for (size_t i = 0; i < u.fire.size();) {
			if (room.time < u.fire[i].first) {
				i++;
				continue;
			}
			bool inner = u.fire[i].second == 1;
			u.fire.erase(u.fire.begin() + i);
			for (double gx : inner ? std::vector<double>{ 88, 106 } : std::vector<double>{ 50, 143 }) {
				double ox = u.b.x + gx, oy = u.b.y + (inner ? 91 : 39);
				double aim = deg(std::atan2(t->b.cy() - oy, t->b.cx() - ox));
				fire(room, "city.oshot", ox, oy, aim, evq::OSHOT_SPEED);
			}
			emit_sound(room, u.id, "city.sentryshootc");
		}
	}

	void worm_step(Room &room, double dt) {
		Worm &w = room.worm;
		if (!w.head || room.lava.empty()) return;
		if (!w.up) {
			if (room.time < w.next || room.players.empty()) return;
			// the lava top nearest a player's x (MEASURED: 34/34 at a lava top)
			const Player &p = room.players[room.rng.pick(int(room.players.size()))];
			double x = p.b.cx() + room.rng.uniform(-180, 180);
			const Box *best = nullptr;
			double bd = INF;
			for (const Box &l : room.lava) {
				if (l.w < 24) continue;
				double cx = std::clamp(x, l.x + 8, l.r() - 24);
				double gap = std::abs(cx - x) + std::abs(l.y - p.b.b()) * 0.25;
				if (gap < bd) {
					bd = gap;
					best = &l;
				}
			}
			if (!best) return;
			w.x = std::clamp(x, best->x + 8, best->r() - 24);
			w.surface = best->y;
			w.y = best->y - 8;
			w.vx = 0;
			w.vy = -evq::WORM_LAUNCH;
			w.up = true;
			w.trail.clear();
			for (int i = 60; i >= 0; i--) w.trail.push_back({ w.x, w.y + i * 4.0 });
			emit_props(room, w.head, d({ { "draw", true }, { "facing", 270 } }));
			for (int64_t part : w.body) emit_props(room, part, d({ { "draw", true }, { "facing", 270 } }));
			return;
		}
		w.vy += evq::WORM_GRAVITY * dt;
		const Player *t = nearest(room, w.x, w.y);
		if (t && w.y < w.surface - 170)
			w.vx = approach(w.vx, std::clamp((t->b.cx() - w.x) * 0.25, -evq::WORM_STEER, evq::WORM_STEER), evq::WORM_STEER_ACCEL * dt);
		w.x += w.vx * dt;
		w.y += w.vy * dt;
		w.trail.push_back({ w.x, w.y });
		if (w.trail.size() > 400) w.trail.erase(w.trail.begin(), w.trail.begin() + 100);
		if (w.vy > 0 && w.y > w.surface + 140) {
			w.up = false;
			w.next = room.time + room.rng.uniform(8.8, 13.1);
			for (int64_t part : w.body) emit_props(room, part, d({ { "draw", false } }));
			emit_props(room, w.head, d({ { "draw", false } }));
			park_worm(room);
		}
	}
	// hidden parts wait deep under the lava (they keep their damage)
	void park_worm(Room &room) {
		Worm &w = room.worm;
		double y = (room.lava.empty() ? room.bounds.b() : room.lava[0].y) + 400;
		double x = room.lava.empty() ? room.bounds.cx() : room.lava[0].cx();
		emit_move(room, w.head, x, y);
		for (int64_t part : w.body) emit_move(room, part, x, y);
	}
	void worm_face(Room &room, int64_t id, double angle) {
		int64_t facing = std::llround(angle);
		auto last = room.worm_facing.find(id);
		if (last != room.worm_facing.end() && std::abs(wrap(double(facing - last->second))) < 3) return;
		room.worm_facing[id] = facing;
		emit_props(room, id, d({ { "facing", facing } }));
	}
	void worm_wire(Room &room) {
		Worm &w = room.worm;
		if (!w.up) return;
		emit_move(room, w.head, w.x - 8, w.y - 8);
		worm_face(room, w.head, deg(std::atan2(w.vy, w.vx)));
		int n = 0;
		for (int64_t part : w.body) {
			n++;
			double remaining = n * evq::WORM_SPACING;
			auto last = w.trail.back();
			double px_ = last.first, py_ = last.second, angle = 270;
			for (int j = int(w.trail.size()) - 2; j >= 0; j--) {
				auto point = w.trail[j];
				double gap = std::hypot(point.first - last.first, point.second - last.second);
				if (gap >= remaining) {
					double k = remaining / std::max(0.001, gap);
					px_ = last.first + (point.first - last.first) * k;
					py_ = last.second + (point.second - last.second) * k;
					angle = deg(std::atan2(last.second - point.second, last.first - point.first));
					break;
				}
				remaining -= gap;
				last = point;
			}
			emit_move(room, part, px_ - 8, py_ - 8);
			worm_face(room, part, angle);
		}
	}

	void shots_step(Room &room, double dt) {
		for (Shot &s : room.shots) {
			if (s.done) continue;
			if (room.time >= s.expires) {
				s.done = true;
				if (s.kind == TBULLET) {
					Dictionary p = evq::shot_props("city.tbulletx");
					create(room, p, s.b.cx() - 16, s.b.cy() - 16);
				} else if (s.kind == BOMB) {
					create(room, evq::shot_props("city.overseerbx"), s.b.cx() - 16, s.b.cy() - 16);
					emit_sound(room, 0, "city.bombx");
				} else if (s.kind == MISSILE) {
					burst(room, s);
					continue;
				}
				destroy(room, s.id, 6);
				continue;
			}
			if (s.kind == MISSILE) {
				const Player *t = nearest(room, s.b.cx(), s.b.cy());
				if (t) {
					double want = deg(std::atan2(t->b.cy() - s.b.cy(), t->b.cx() - s.b.cx()));
					s.heading += std::clamp(wrap(want - s.heading), -evq::MISSILE_TURN * dt, evq::MISSILE_TURN * dt);
					if (room.time - s.born > 0.1 && std::hypot(t->b.cx() - s.b.cx(), t->b.cy() - s.b.cy()) < 55) {
						burst(room, s);
						continue;
					}
				}
				s.speed = std::min(evq::MISSILE_SPEED, s.speed + evq::MISSILE_ACCEL * dt);
				s.vx = std::cos(rad(s.heading)) * s.speed;
				s.vy = std::sin(rad(s.heading)) * s.speed;
				if (room.time >= s.next_trail) {
					// MEASURED trail puffs (2 samples): a slow drift, 2.9 / 43 px/s
					Dictionary p = evq::shot_props("city.cmissilet");
					double tvx = room.rng.uniform(-3, 3), tvy = room.rng.uniform(40, 45);
					p["move"] = d({ { "vel", d({ { "xvel", int64_t(std::llround(tvx * VEL)) }, { "yvel", int64_t(std::llround(tvy * VEL)) } }) } });
					create(room, p, s.b.cx() - 6, s.b.cy() - 6);
					s.next_trail = room.time + 0.18;
				}
			}
			if (s.kind == BOMB) s.vy += evq::BOMB_GRAVITY * dt;
			if (s.kind == FLAME || s.kind == FIST) {
				// the live law: the speed steps by the accel, never past zero
				double nvx = s.vx + s.ax * dt, nvy = s.vy + s.ay * dt;
				if (s.kind == FLAME) {
					if (nvx * s.vx < 0) nvx = 0;
					if (nvy * s.vy < 0) nvy = 0;
				}
				s.vx = nvx;
				s.vy = nvy;
			}
			Box next = s.b;
			next.x += s.vx * dt;
			next.y += s.vy * dt;
			if (s.collide && s.kind != STILL && solid_at(room, next)) {
				if (s.kind == BOMB) {
					// R4: a bomb bounces (and bursts at its lifetime, MEASURED 25/25)
					Box nx = s.b;
					nx.x += s.vx * dt;
					if (solid_at(room, nx)) s.vx *= -0.55;
					else s.vy *= -0.55;
					continue;
				}
				if (s.kind == MISSILE) {
					burst(room, s);
					continue;
				}
				s.done = true;
				if (s.kind == TBULLET) create(room, evq::shot_props("city.tbulletx"), s.b.cx() - 16, s.b.cy() - 16);
				destroy(room, s.id, 5);
				continue;
			}
			s.b = next;
		}
		room.shots.erase(std::remove_if(room.shots.begin(), room.shots.end(), [](const Shot &s) { return s.done; }), room.shots.end());
	}

	void burst(Room &room, Shot &m) {
		m.done = true;
		const Player *t = nearest(room, m.b.cx(), m.b.cy());
		double angle = t ? deg(std::atan2(t->b.cy() - m.b.cy(), t->b.cx() - m.b.cx())) : m.heading;
		// R4: 8 flak within +-55 deg of the target, 0.6-1.5 x 164.8 px/s
		for (int i = 0; i < 8; i++)
			fire(room, "city.cflak", m.b.cx(), m.b.cy(), angle + room.rng.uniform(-55, 55), evq::FLAK_SPEED * room.rng.uniform(0.6, 1.5));
		emit_sound(room, 0, "city.coptermissilex");
		destroy(room, m.id, 5);
	}

	void wire(Room &room) {
		for (auto &pair : room.units) {
			Unit &u = pair.second;
			if (u.dead) continue;
			if (u.kind == TURRET) {
				int angle = int(std::lround(u.angle));
				if (std::abs(angle - u.wire_angle) >= 2) {
					u.wire_angle = angle;
					emit_props(room, u.id, d({ { "facing", angle } }));
				}
				continue;
			}
			if (std::abs(u.b.x - u.wire_x) > 0.25 || std::abs(u.b.y - u.wire_y) > 0.25) {
				u.wire_x = u.b.x;
				u.wire_y = u.b.y;
				emit_move(room, u.id, u.b.x, u.b.y);
			}
		}
		for (Shot &s : room.shots) {
			if (!s.server_moved || s.done) continue;
			if (std::abs(s.b.x - s.wire_x) > 0.25 || std::abs(s.b.y - s.wire_y) > 0.25) {
				s.wire_x = s.b.x;
				s.wire_y = s.b.y;
				emit_move(room, s.id, s.b.x, s.b.y);
				if (s.kind == MISSILE) emit_props(room, s.id, d({ { "facing", int64_t(std::llround(wrap(s.heading))) } }));
			}
		}
		worm_wire(room);
	}

	void simulate(Room &room, double dt) {
		room.time += dt;
		while (!room.expiring.empty() && room.expiring.begin()->first <= room.time) {
			room.live.erase(room.expiring.begin()->second);
			room.expiring.erase(room.expiring.begin());
		}
		lanes_step(room);
		triggers_step(room);
		for (auto &pair : room.units) {
			Unit &u = pair.second;
			if (u.dead) continue;
			switch (u.kind) {
				case GUNNER:
				case BALLER:
				case PETTER: infantry_step(room, u, dt); break;
				case HAWK: hawk_step(room, u, dt); break;
				case JTROOP:
				case JSNIPE: flyer_step(room, u, dt); break;
				case COPTER: copter_step(room, u, dt); break;
				case WRECK: wreck_step(room, u, dt); break;
				case SENTRY: sentry_step(room, u); break;
				case TURRET: turret_step(room, u, dt); break;
				case DRONE: drone_step(room, u, dt); break;
				case MECH: mech_step(room, u); break;
				case OVERSEER: overseer_step(room, u, dt); break;
			}
		}
		shots_step(room, dt);
		for (Shot &s : room.incoming) room.shots.push_back(s);
		room.incoming.clear();
		worm_step(room, dt);
		if (room.time >= room.next_wire) {
			room.next_wire = room.time + WIRE;
			wire(room);
		}
	}

	// ---------------------------------------------------------- replies

	Dictionary status(const Room &room) const {
		Dictionary units, killed;
		int64_t alive = 0;
		for (const auto &pair : room.units) {
			if (pair.second.dead) continue;
			alive++;
			String key = String::num_int64(int(pair.second.kind));
			units[key] = int64_t(units.get(key, 0)) + 1;
		}
		int64_t open = 0;
		for (const Lane &l : room.lanes) open += l.open ? 1 : 0;
		int64_t fired = 0;
		for (const Trigger &t : room.triggers) fired += t.fired ? 1 : 0;
		Dictionary made;
		for (const auto &pair : room.counts) made[py::str(pair.first)] = pair.second;
		return d({ { "phase", room.encounter ? "encounter" : "exploring" }, { "time", room.time }, { "alive", alive },
				{ "units", units }, { "lanes", int64_t(room.lanes.size()) }, { "lanes_open", open },
				{ "triggers", int64_t(room.triggers.size()) }, { "triggers_fired", fired },
				{ "shots", int64_t(room.shots.size()) }, { "worm_up", room.worm.up }, { "made", made } });
	}

	Dictionary reply(Room &room, bool snapshot) {
		Dictionary out = d({ { "ok", true }, { "role", py::str(room.role) }, { "events", room.events }, { "commands", Array() },
				{ "flags", Dictionary() }, { "defeated", Array() }, { "status", status(room) } });
		room.events = Array();
		if (snapshot) {
			Array objects;
			for (auto &pair : room.live) objects.push_back(a({ pair.first, pair.second.duplicate(true) }));
			out["objects"] = objects;
		}
		return out;
	}

public:
	explicit EvqRun(int64_t value, const CityFlavor &how = CityFlavor()) : seed(value), flavor(how) {
		std::string why;
		Variant data = load_gz_json(flavor.floors, &why);
		if (!why.empty()) {
			error = why;
			return;
		}
		floors = Dictionary(data).get("rooms", Dictionary());
		encounters = Dictionary(data).get("encounters", Dictionary());
		for (int i = 0; i < ROLE_COUNT; i++) roles.push_back(ROLES[i]);
	}

	Dictionary init_generation() override {
		if (!error.empty()) return failure(py::str(error));
		return d({ { "ok", true }, { "generated_roles", Array() },
				{ "descriptor", d({ { "schema", 2 }, { "map", py::str(flavor.map) }, { "seed", seed }, { "generation", "lazy-source-v1" },
										{ "roles", roles.duplicate() }, { "typed_route", Variant() }, { "dynamic_templates", Dictionary() } }) } });
	}

	Dictionary generate_room(const String &role) override {
		if (!roles.has(role)) return failure(py::str("Unknown " + flavor.title + " room: ") + role);
		Room *room = get(py::utf8(role));
		if (!room) return failure(py::str(error));
		Dictionary recipe = room->recipe.duplicate(true);
		// every object the run's AI moves, creates around or removes
		Array ids;
		for (const auto &pair : room->units) ids.push_back(pair.first);
		for (const Trigger &t : room->triggers) ids.push_back(t.id);
		if (room->worm.head) ids.push_back(room->worm.head);
		for (int64_t part : room->worm.body) ids.push_back(part);
		recipe["dynamic_ids"] = ids;
		return d({ { "ok", true }, { "role", role }, { "recipe", recipe }, { "generated_roles", Array() } });
	}

	Dictionary activate(const String &role) override {
		Room *room = get(py::utf8(role));
		if (!room) return failure(error.empty() ? py::str("Unknown " + flavor.title + " room: ") + role : py::str(error));
		if (!room->encounter && room->worm.head && !room->worm.up) park_worm(*room);
		return reply(*room, true);
	}

	Dictionary step(const Dictionary &command) override {
		String role = command.get("role", "entry");
		Room *ptr = get(py::utf8(role));
		if (!ptr) return failure(error.empty() ? py::str("Unknown " + flavor.title + " room: ") + role : py::str(error));
		Room &room = *ptr;
		double dt = num(command.get("dt", 0.0));
		if (!std::isfinite(dt) || dt < 0 || dt > 0.25) return failure(py::str(flavor.map + " dt must be in [0, 0.25]"));
		if (room.encounter) return reply(room, false);
		Array feedback = command.get("feedback", Array());
		for (int64_t i = 0; i < feedback.size(); i++) {
			Dictionary f = feedback[i];
			int64_t id = int64_t(num(f.get("victim", f.get("objid", 0))));
			String kind = f.get("kind", "");
			auto found = room.units.find(id);
			if (found != room.units.end() && !found->second.dead) {
				Unit &u = found->second;
				if (kind == "damage") {
					u.hp -= std::max(0, int(num(f.get("value", 0))));
					u.awake = true;
					// a copter is removed by the server (removetype 0): at no hit points
					if (u.hp <= 0 && u.kind == COPTER) kill(room, u, 1, false);
				} else if (kind == "destroy") {
					kill(room, u, int(num(f.get("reason", 1))), true);
				}
				continue;
			}
			if (kind == "destroy") {
				room.live.erase(id);
				for (Shot &s : room.shots)
					if (s.id == id) s.done = true;
				for (Trigger &t : room.triggers)
					if (t.id == id) t.fired = true;
			}
		}
		room.players.clear();
		Array players = command.get("players", Array());
		for (int64_t i = 0; i < players.size(); i++) {
			Dictionary p = players[i];
			if (!bool(p.get("alive", true))) continue;
			room.players.push_back({ box_of(p) });
		}
		// an empty room waits for its players
		if (room.players.empty()) return reply(room, false);
		double left = dt;
		while (left > 1e-9) {
			double sub = std::min(STEP, left);
			simulate(room, sub);
			left -= sub;
		}
		return reply(room, false);
	}
};

} // namespace

FULLRUN_REGISTER("evq_run", EvqRun, true)

// The same kernel in another difficulty (fullrun_city.h; vq_run: fullrun_vq.cpp)
std::unique_ptr<Run> make_city_run(int64_t seed, const CityFlavor &flavor) {
	return std::unique_ptr<Run>(new EvqRun(seed, flavor));
}

} // namespace fullrun
