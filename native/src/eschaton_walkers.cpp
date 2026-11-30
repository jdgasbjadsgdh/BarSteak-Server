#include "eschaton_walkers.h"

#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

// Evidence: eschaton_walkers.h.

namespace {
constexpr double PI = 3.14159265358979323846;
// the drone's integration step (its server ticks were ~50 ms; finer here so a
// publication rate never changes the path)
constexpr int64_t DRONE_STEP_MS = 10;
} // namespace

Array EschatonWalkers::specs() {
	Array out;
	Array roomba;
	roomba.push_back(ROOMBA_ID);
	roomba.push_back(String("lobby.roomba"));
	roomba.push_back(ROOMBA_RIGHT);
	roomba.push_back(ROOMBA_LEFT);
	out.push_back(roomba);
	Array lady;
	lady.push_back(OLDLADY_ID);
	lady.push_back(String("lobby.oldlady"));
	lady.push_back(OLDLADY_RIGHT);
	lady.push_back(OLDLADY_LEFT);
	out.push_back(lady);
	Array drone_row;
	drone_row.push_back(DRONE_ID);
	drone_row.push_back(String("lobby.hoverbot"));
	drone_row.push_back(0);
	drone_row.push_back(0);
	out.push_back(drone_row);
	return out;
}

int64_t EschatonWalkers::run_length() {
	return uniform(RUN_MIN, RUN_MAX);
}

int64_t EschatonWalkers::uniform(int64_t lo, int64_t hi) {
	std::uniform_int_distribution<int64_t> pick(lo, std::max(lo, hi));
	return pick(rng);
}

void EschatonWalkers::setup(const Dictionary &rows, const Dictionary &world, int64_t seed, int64_t now_ms) {
	rng.seed(uint64_t(seed));
	floor_min = int64_t(world.get("x0", (int64_t)0));
	floor_max = int64_t(world.get("x1", (int64_t)0));
	ceiling = int64_t(world.get("y0", (int64_t)0));
	floor_top = int64_t(world.get("y1", (int64_t)0));
	last_ms = now_ms;
	walkers.clear();
	drone = Drone();
	Array all = specs();
	for (int64_t i = 0; i < all.size(); i++) {
		Array spec = all[i];
		int64_t oid = spec[0];
		if (!rows.has(oid)) continue;
		Dictionary row = rows[oid];
		if (oid == DRONE_ID) {
			drone.on = floor_max > floor_min && floor_top > ceiling;
			drone.oid = oid;
			drone.w = int64_t(row.get("wmp", (int64_t)0));
			drone.h = int64_t(row.get("hmp", (int64_t)0));
			drone.x = double(std::clamp<int64_t>(int64_t(row.get("xmp", (int64_t)0)), floor_min, std::max(floor_min, floor_max - drone.w)));
			drone.y = double(std::clamp<int64_t>(int64_t(row.get("ymp", (int64_t)0)), ceiling, std::max(ceiling, floor_top - drone.h)));
			drone.facing = int64_t(row.get("facing", (int64_t)0)) == 180 ? 180 : 0;
			// INFERRED: from its record spot (the top right corner), a wander first
			drone_begin(WANDER);
			continue;
		}
		Walker w;
		w.oid = oid;
		w.width = int64_t(row.get("wmp", (int64_t)0));
		w.right = spec[2];
		w.left = spec[3];
		w.x = std::clamp<int64_t>(int64_t(row.get("xmp", (int64_t)0)), floor_min, std::max(floor_min, floor_max - w.width));
		// the record's facing is the way it walks first (180 left, 0 right)
		w.dir = int64_t(row.get("facing", (int64_t)0)) == 180 ? -1 : 1;
		w.run_left = run_length();
		walkers.push_back(w);
	}
	ready = !walkers.empty() || drone.on;
}

void EschatonWalkers::step(Walker &w, int64_t ms) {
	const int64_t hi = std::max(floor_min, floor_max - w.width);
	if (hi <= floor_min) return; // no floor to walk
	while (ms > 0) {
		const int64_t per = w.dir > 0 ? w.right : w.left;
		const int64_t speed = std::llabs(per);
		if (speed == 0) return;
		const int64_t to_edge = w.dir > 0 ? hi - w.x : w.x - floor_min;
		// whole ms until the edge or the end of the run (the step that gets there)
		const int64_t ms_edge = (to_edge + speed - 1) / speed;
		const int64_t ms_run = (w.run_left + speed - 1) / speed;
		int64_t take = std::min({ms, ms_edge, ms_run});
		if (take > 0) {
			w.x = std::clamp<int64_t>(w.x + per * take, floor_min, hi);
			w.run_left -= speed * take;
			ms -= take;
		}
		// MEASURED: a turn at an edge or a run's end, no pause
		if ((w.dir > 0 ? w.x >= hi : w.x <= floor_min) || w.run_left <= 0) {
			w.dir = -w.dir;
			w.run_left = run_length();
			w.turns++;
		}
	}
}

// --- the drone ---------------------------------------------------------------

// A wander heading: the cruise speed, within 45 degrees of horizontal
// (MEASURED range), either way (INFERRED even odds; away from a side wall it
// is touching).
void EschatonWalkers::drone_wander_heading() {
	std::uniform_real_distribution<double> angle(-PI / 4, PI / 4);
	double a = angle(rng);
	int side = uniform(0, 1) ? 1 : -1;
	const double hi_x = double(std::max(floor_min, floor_max - drone.w));
	if (drone.x <= double(floor_min)) side = 1;
	else if (drone.x >= hi_x) side = -1;
	drone.want_x = side * DRONE_SPEED * std::cos(a);
	drone.want_y = DRONE_SPEED * std::sin(a);
	drone.heading_left = DRONE_HEADING_MS;
}

void EschatonWalkers::drone_begin(int pose) {
	drone.pose = pose;
	if (pose == REST) {
		drone.want_x = drone.want_y = 0;
		drone.vx = drone.vy = 0;
		drone.pose_left = uniform(DRONE_REST_MIN, DRONE_REST_MAX);
		drone.rests++;
	} else if (pose == WANDER) {
		drone.pose_left = uniform(DRONE_WANDER_MIN, DRONE_WANDER_MAX);
		drone_wander_heading();
	} else {
		// a leg: a top corner on a 45-degree climb, or a low spot straight on
		drone.legs++;
		drone.pose_left = 0;
		const double hi_x = double(std::max(floor_min, floor_max - drone.w));
		if (uniform(0, 1)) {
			drone.corner = uniform(0, 1) ? 1 : -1;
			drone.goal_x = drone.corner > 0 ? hi_x : double(floor_min);
			drone.goal_y = double(ceiling);
			const double c = DRONE_SPEED / std::sqrt(2.0);
			drone.want_x = drone.corner * c;
			drone.want_y = -c;
		} else {
			drone.corner = 0;
			drone.goal_x = double(uniform(floor_min, int64_t(hi_x)));
			drone.goal_y = double(std::min(uniform(DRONE_LOW_Y_MIN, DRONE_LOW_Y_MAX), std::max(ceiling, floor_top - drone.h)));
			const double dx = drone.goal_x - drone.x, dy = drone.goal_y - drone.y;
			const double d = std::max(1.0, std::hypot(dx, dy));
			drone.want_x = DRONE_SPEED * dx / d;
			drone.want_y = DRONE_SPEED * dy / d;
		}
	}
	// MEASURED: facing follows the velocity it steers toward, at once
	if (drone.want_x > 0.5) drone.facing = 0;
	else if (drone.want_x < -0.5) drone.facing = 180;
}

void EschatonWalkers::drone_step(int64_t ms) {
	const double lo_x = double(floor_min), hi_x = double(std::max(floor_min, floor_max - drone.w));
	const double lo_y = double(ceiling), hi_y = double(std::max(ceiling, floor_top - drone.h));
	while (ms > 0) {
		const int64_t dt = std::min(ms, DRONE_STEP_MS);
		ms -= dt;
		if (drone.pose == REST) {
			drone.pose_left -= dt;
			if (drone.pose_left <= 0) drone_begin(uniform(0, 1) ? WANDER : LEG);
			continue;
		}
		if (drone.pose == WANDER) {
			drone.pose_left -= dt;
			drone.heading_left -= dt;
			if (drone.pose_left <= 0) {
				drone_begin(LEG);
			} else if (drone.heading_left <= 0) {
				drone_wander_heading();
				if (drone.want_x > 0.5) drone.facing = 0;
				else if (drone.want_x < -0.5) drone.facing = 180;
			}
		} else if (drone.corner == 0) {
			// a low spot: straight on, easing to a stop on it
			const double dx = drone.goal_x - drone.x, dy = drone.goal_y - drone.y;
			const double d = std::hypot(dx, dy);
			const double speed = std::hypot(drone.vx, drone.vy);
			// lands once it is there and slow enough to stop within this step
			// (live eased to 1-1.5 mp/ms before it stopped)
			if (d <= std::max(speed * double(dt), 0.5 * 512) && speed <= DRONE_ACCEL * double(dt)) {
				drone.x = drone.goal_x;
				drone.y = drone.goal_y;
				drone_begin(REST);
				continue;
			}
			// slow down within the stopping distance (v^2 / 2a)
			const double want = std::min(DRONE_SPEED, std::sqrt(2.0 * DRONE_ACCEL * d));
			drone.want_x = d > 0 ? want * dx / d : 0;
			drone.want_y = d > 0 ? want * dy / d : 0;
		}
		// steer toward the wanted velocity at the measured acceleration
		const double ax = drone.want_x - drone.vx, ay = drone.want_y - drone.vy;
		const double gap = std::hypot(ax, ay), most = DRONE_ACCEL * double(dt);
		if (gap <= most) {
			drone.vx = drone.want_x;
			drone.vy = drone.want_y;
		} else {
			drone.vx += ax * most / gap;
			drone.vy += ay * most / gap;
		}
		drone.x += drone.vx * double(dt);
		drone.y += drone.vy * double(dt);
		// MEASURED: at a wall the component into it drops, the rest carries on
		bool wall_x = false, wall_y = false;
		if (drone.x <= lo_x) { drone.x = lo_x; if (drone.vx < 0) drone.vx = 0; wall_x = true; }
		if (drone.x >= hi_x) { drone.x = hi_x; if (drone.vx > 0) drone.vx = 0; wall_x = true; }
		if (drone.y <= lo_y) { drone.y = lo_y; if (drone.vy < 0) drone.vy = 0; wall_y = true; }
		if (drone.y >= hi_y) { drone.y = hi_y; if (drone.vy > 0) drone.vy = 0; wall_y = true; }
		if (drone.pose == WANDER) {
			// INFERRED: a wander bounces off what it meets
			if (wall_x && ((drone.x <= lo_x && drone.want_x < 0) || (drone.x >= hi_x && drone.want_x > 0))) {
				drone.want_x = -drone.want_x;
				drone.facing = drone.want_x > 0 ? 0 : 180;
			}
			if (wall_y && ((drone.y <= lo_y && drone.want_y < 0) || (drone.y >= hi_y && drone.want_y > 0))) drone.want_y = -drone.want_y;
		} else if (drone.pose == LEG && drone.corner != 0) {
			// in the corner: the leg is over
			if (std::fabs(drone.x - drone.goal_x) < 1.0 && std::fabs(drone.y - drone.goal_y) < 1.0) drone_begin(REST);
		}
	}
}

Dictionary EschatonWalkers::advance(int64_t now_ms) {
	Dictionary out;
	const int64_t ms = std::max<int64_t>(0, now_ms - last_ms);
	last_ms = std::max(last_ms, now_ms);
	for (Walker &w : walkers) {
		step(w, ms);
		Dictionary row;
		row["xmp"] = w.x;
		row["facing"] = (int64_t)(w.dir > 0 ? 0 : 180);
		row["z"] = w.oid == OLDLADY_ID ? OLDLADY_Z : ROOMBA_Z;
		out[w.oid] = row;
	}
	if (drone.on) {
		drone_step(ms);
		Dictionary row;
		row["xmp"] = (int64_t)std::llround(drone.x);
		row["ymp"] = (int64_t)std::llround(drone.y);
		row["facing"] = (int64_t)drone.facing;
		row["pose"] = (int64_t)drone.pose;
		row["z"] = DRONE_Z;
		out[drone.oid] = row;
	}
	return out;
}

Dictionary EschatonWalkers::state() const {
	Dictionary out;
	for (const Walker &w : walkers) {
		Dictionary row;
		row["xmp"] = w.x;
		row["dir"] = (int64_t)w.dir;
		row["run_left"] = w.run_left;
		row["turns"] = w.turns;
		out[w.oid] = row;
	}
	if (drone.on) {
		Dictionary row;
		row["xmp"] = (int64_t)std::llround(drone.x);
		row["ymp"] = (int64_t)std::llround(drone.y);
		row["pose"] = (int64_t)drone.pose;
		row["legs"] = drone.legs;
		row["rests"] = drone.rests;
		out[drone.oid] = row;
	}
	return out;
}

void EschatonWalkers::_bind_methods() {
	ClassDB::bind_static_method("EschatonWalkers", D_METHOD("specs"), &EschatonWalkers::specs);
	ClassDB::bind_method(D_METHOD("setup", "rows", "world", "seed", "now_ms"), &EschatonWalkers::setup);
	ClassDB::bind_method(D_METHOD("advance", "now_ms"), &EschatonWalkers::advance);
	ClassDB::bind_method(D_METHOD("state"), &EschatonWalkers::state);
	ClassDB::bind_method(D_METHOD("is_ready"), &EschatonWalkers::is_ready);
}
