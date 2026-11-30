#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <cstdint>
#include <random>
#include <vector>

// Eschaton's floor walkers on the original-client server: the old lady with
// her leashed pet (record object 95, lobby.oldlady) and the roomba (52,
// lobby.roomba). USER-REQUESTED 2026-11-21, with a screenshot of the two
// standing still in ours: "make these eschaton features functional. They are
// both supposed to move around the map." Glue: retail_game.gd
// _publish_walkers; write-up research/docs/ESCHATON_WALKERS.md.
//
// MEASURED from the six live KEY captures of 2026-11-06/07 (research/tools/
// sbpe_mac_elite/eschaton_walkers.py): both walk the floor only (y fixed:
// roomba 1993.5, old lady 1960, EschatonMap px), the live server sending
// each a move-to every tick. Per millisecond of the tick's dt they step a
// whole number of mp, the same in every capture: the roomba +13 going right
// and -14 going left (25.4 / 27.3 px/s), the old lady +1 and -2 (2.0 / 3.9
// px/s) -- a 13.5 / 1.5 mp/ms speed floored, as it reads. Facing 0 while
// going right, 180 going left, flipped at each turn (ModifyProps 13, one tick
// after); pose stays 2 (prevpose 1). The roomba turns with no pause, either
// at a world edge (x 0 and 2512 less its 20 px width, MEASURED: 0.0 and
// 2492.0) or in open floor after 328-866 px (11 whole runs that ended away
// from an edge; 13-34 s). The two move independently (the pet is part of
// the old lady's own sprite, on her leash).
//
// INFERRED: a run's length is uniform in 328..866 px (only the roomba's runs
// were seen whole; none of the old lady's turns was captured in 6 visits of
// up to 204 s, which a run of that length at her pace fits); the old lady
// turns at the edges as the roomba does; each starts from its record spot and
// facing at boot.
//
// The dog that follows the old lady (USER-STATED 2026-11-21: "The dog does
// follow the old man") is drawn by her own clip: lobby.oldlady's frames hold
// her and the dog on its leash about 14 px behind her (MEASURED from the
// clip's parts, research/tools/bpb_render.py), and the client mirrors the
// whole clip with her facing, so the dog trails her wherever she walks.
//
// The drone (record object 102, lobby.hoverbot, 24 x 18). USER-REQUESTED
// 2026-11-21: "also make the drone work, it is supposed to fly around
// eschaton." MEASURED from the same captures (research/tools/sbpe_mac_elite/
// eschaton_drone.py): a move-to every tick; it stays in x 0..2488
// (2512 less its width) and y 0..1982 (the ceiling to 18 above the floor);
// cruise speed 58.3 mp/ms (113.9 px/s; 56.8-59.5 over 78 runs); it steers
// toward each new velocity at about 0.25 mp/ms^2 (median of 923 turning
// ticks); at a wall the component into it drops and the rest carries on (a
// 45-degree climb into the right wall became (0, -39.5) up the wall). Three
// poses: 2 while it wanders, holding a heading about 3 s (runs of 2.5-3.0 s
// plus the turn), within 45 degrees of horizontal; 3 on a long leg, either a
// 45-degree climb into a top corner (6 legs, 44-46 degrees) or a steeper dive
// toward a low spot (51-65 degrees) where it stops; 1 while it rests, still,
// for 19.7 and 30.1 s (the two rests seen whole), in a top corner or low
// over the floor (y 1873-1906). Facing 0 when the velocity it steers toward
// points right, 180 left, flipped at the start of each turn.
// INFERRED: the order (wander 10-50 s, then a leg; after a rest, a wander or
// a leg, even odds), a leg's goal (either top corner or a random low spot,
// even odds), a heading's angle uniform within 45 degrees, a rest uniform in
// 19.7-30.1 s, a bounce off a wall while wandering, pose 1 set on arrival
// (live set it up to 7 s after reaching a corner), and the one leg flown at
// 137.8 mp/ms is left out.
class EschatonWalkers : public godot::RefCounted {
	GDCLASS(EschatonWalkers, godot::RefCounted)

public:
	// MEASURED (header comment): per-ms steps in mp.
	static constexpr int64_t ROOMBA_ID = 52, OLDLADY_ID = 95;
	static constexpr int64_t ROOMBA_RIGHT = 13, ROOMBA_LEFT = -14;
	static constexpr int64_t OLDLADY_RIGHT = 1, OLDLADY_LEFT = -2;
	// MEASURED range of the roomba's whole runs, in mp (INFERRED uniform).
	static constexpr int64_t RUN_MIN = 328 * 512, RUN_MAX = 866 * 512;
	// the drone (header comment), mp and ms
	static constexpr int64_t DRONE_ID = 102;
	static constexpr double DRONE_SPEED = 58.3, DRONE_ACCEL = 0.25;
	static constexpr int64_t DRONE_HEADING_MS = 3000, DRONE_REST_MIN = 19700, DRONE_REST_MAX = 30100;
	static constexpr int64_t DRONE_WANDER_MIN = 10000, DRONE_WANDER_MAX = 50000;
	static constexpr int64_t DRONE_LOW_Y_MIN = 1873 * 512, DRONE_LOW_Y_MAX = 1906 * 512;
	enum DronePose { REST = 1, WANDER = 2, LEG = 3 };
	// Draw depth. USER-REQUESTED 2026-11-21: "The roomba and old lady
	// textures should be over the backgriund textures in eschaton(not over
	// the players though)". DECOMPILED (WorldView::getObjectZ, Drawable::
	// compare): an object draws at its sent z (40 when none is sent), higher
	// z first, so a lower z is in front. MEASURED live: the scenery sends no
	// z (40), the old lady none (40), the roomba 39, the drone 20, the
	// floor lights -5 -- so live the three movers drew over the scenery,
	// the roomba and drone over the old lady, the drone over the roomba, and
	// the lights over all. Our record sends that scenery with an explicit
	// z 0 (the snapshot's client state), which put the roomba (39) behind
	// every building and the old lady (0) behind every one with a higher
	// object id. So, the live order kept, moved in front of z 0: old lady
	// -1, roomba -2, drone -3, still behind the lights (-5) and the players
	// (the BarSteak client module draws avatars at about -30000).
	static constexpr int64_t OLDLADY_Z = -1, ROOMBA_Z = -2, DRONE_Z = -3;

protected:
	static void _bind_methods();

private:
	struct Walker {
		int64_t oid = 0;
		int64_t width = 0;
		int64_t right = 0, left = 0;
		int64_t x = 0;
		int dir = -1;
		int64_t run_left = 0;
		int64_t turns = 0;
	};
	struct Drone {
		bool on = false;
		int64_t oid = 0, w = 0, h = 0;
		double x = 0, y = 0, vx = 0, vy = 0, want_x = 0, want_y = 0, goal_x = 0, goal_y = 0;
		int pose = WANDER, facing = 0, corner = 0; // corner: -1 top left, 1 top right, 0 a low spot
		int64_t pose_left = 0, heading_left = 0, legs = 0, rests = 0;
	};
	std::vector<Walker> walkers;
	Drone drone;
	std::mt19937_64 rng;
	int64_t floor_min = 0, floor_max = 0, ceiling = 0, floor_top = 0, last_ms = 0;
	bool ready = false;

	int64_t run_length();
	int64_t uniform(int64_t lo, int64_t hi);
	void step(Walker &w, int64_t ms);
	void drone_wander_heading();
	void drone_begin(int pose);
	void drone_step(int64_t ms);

public:
	// [[object id, vid, right step, left step]] (mp per ms).
	static godot::Array specs();
	// `rows`: object id -> its record row (xmp, ymp, wmp, hmp, facing);
	// `world`: {"x0", "x1"} the floor's span, {"y0"} the ceiling's underside,
	// {"y1"} the floor's top, all mp.
	void setup(const godot::Dictionary &rows, const godot::Dictionary &world, int64_t seed, int64_t now_ms);
	// Moves everyone to `now_ms`: object id -> {"xmp", "facing"} (the
	// drone's also "ymp" and "pose").
	godot::Dictionary advance(int64_t now_ms);
	// object id -> {"xmp", "dir", "run_left", "turns"}; the drone's
	// {"xmp", "ymp", "pose", "legs", "rests"} (checks).
	godot::Dictionary state() const;
	bool is_ready() const { return ready; }
};
