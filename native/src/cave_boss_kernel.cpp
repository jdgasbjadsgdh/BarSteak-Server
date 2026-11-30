#include "cave_boss_kernel.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace godot;

namespace {

// CaveBossMission.overlap
inline bool overlap(const double *a, const std::array<double, 4> &b) {
	return a[0] < b[0] + b[2] && a[0] + a[2] > b[0] && a[1] < b[1] + b[3] && a[1] + a[3] > b[1];
}

// CaveBossMission.sweep_box
double sweep_box(const double *start, const double *end, const double *size, const std::array<double, 4> &wall) {
	double enter = 0.0;
	double leave = 1.0;
	for (int j = 0; j < 2; j++) {
		double a = start[j];
		double b = end[j];
		double c = wall[j];
		double w = wall[j + 2];
		double s = size[j];
		double delta = b - a;
		double lo = c - s;
		double hi = c + w;
		if (std::abs(delta) < 1e-12) {
			if (a <= lo || a >= hi) {
				return -1.0;
			}
			continue;
		}
		double t0 = (lo - a) / delta;
		double t1 = (hi - a) / delta;
		enter = std::max(enter, std::min(t0, t1));
		leave = std::min(leave, std::max(t0, t1));
		if (enter > leave) {
			return -1.0;
		}
	}
	return enter >= 0.0 && enter <= 1.0 && leave > 0.0 ? enter : -1.0;
}

// CaveBossMission._dist (a Vector2's distance: 32-bit)
inline double dist(double ax, double ay, const Array &b) {
	return Vector2((real_t)ax, (real_t)ay).distance_to(Vector2((real_t)(double)b[0], (real_t)(double)b[1]));
}

inline Array pair(double a, double b) {
	Array out;
	out.push_back(a);
	out.push_back(b);
	return out;
}

} // namespace

void CaveBossKernel::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_solids", "list"), &CaveBossKernel::set_solids);
	ClassDB::bind_method(D_METHOD("fly", "row", "dt", "time", "players", "rules"), &CaveBossKernel::fly);
	ClassDB::bind_method(D_METHOD("seed", "value"), &CaveBossKernel::seed);
	ClassDB::bind_method(D_METHOD("sink_release", "rise"), &CaveBossKernel::sink_release);
	ClassDB::bind_method(D_METHOD("claw_release", "kind", "number"), &CaveBossKernel::claw_release);
}

// ---------------------------------------------------------------- fly releases
// MEASURED (2026-11-13; ~/Downloads/SBPE-Mac-Windows-Parity/efc_captures, 24
// boss-room visits, 11 whole fights; research/docs/EFC_BOSS_FLIES_2026-11-13.md):
// every one of 94 recorded sinks of the body (cave.bossmouth) back into its pit
// ended in roars (ANIMPROPS 1, 594 ms, cave.bossscream), exactly two flies
// (cave.lworm) each, out of the pit's mouth facing up. The claws release one fly
// each, never on pulling back. Logical px are 2 of these.
namespace {
// the first roar after the sink ends, then roar to roar
const double ROAR_FIRST_S[2] = { 0.066, 0.157 }, ROAR_GAP_S[2] = { 0.500, 0.554 };
// the flies' top left: x anywhere over the pit's mouth (logical 98.5-312 px), y 661
const double ROAR_X[2] = { 197.0, 624.0 }, ROAR_Y = 1322.0;
// roars per sink by rise: rise 1 two in 8 of 14 fights (else one), rise 2 three
// in 11 of 13 (else two), rise 3 five in 8 of 13 (else four), then always six
struct Roars {
	int64_t many, few;
	double p_many;
};
const Roars ROARS[3] = { { 2, 1, 8.0 / 14.0 }, { 3, 2, 11.0 / 13.0 }, { 5, 4, 8.0 / 13.0 } };
const int64_t ROARS_LATER = 6;
// a claw's fly 305-405 ms after it arrives for a round (none in round 1), with
// the share of claws that did: round 2 25 of 104, 3 34 of 104, 4 35 of 104,
// 5 and on 42 of 72
const double ENTRY_DELAY_S[2] = { 0.305, 0.405 };
const double ENTRY_P[] = { 0.0, 0.0, 25.0 / 104.0, 34.0 / 104.0, 35.0 / 104.0 };
const double ENTRY_P_LATER = 42.0 / 72.0;
// on the fast rises and the final rise the claws stay out and release 1.60-1.73 s
// after the rise starts: fast rise 1 68 of 128 claws, 2 33 of 56, 3 31 of 40,
// 4 and on 44 of 48; the final rise 104 of 128 (one fight's second volley left out)
const double RISE_DELAY_S[2] = { 1.601, 1.729 };
const double FAST_P[] = { 0.0, 68.0 / 128.0, 33.0 / 56.0, 31.0 / 40.0 };
const double FAST_P_LATER = 44.0 / 48.0, FINAL_P = 104.0 / 128.0;
} // namespace

double CaveBossKernel::uniform(double lo, double hi) {
	// 53 bits of the generator: the same on every platform
	double u = (double)(gen() >> 11) * (1.0 / 9007199254740992.0);
	return lo + (hi - lo) * u;
}

void CaveBossKernel::seed(int64_t value) {
	gen.seed((uint64_t)value ^ 0xCA7EF11E5ULL);
}

Array CaveBossKernel::sink_release(int64_t rise) {
	int64_t count = ROARS_LATER;
	if (rise >= 1 && rise <= 3) {
		const Roars &r = ROARS[rise - 1];
		count = uniform(0.0, 1.0) < r.p_many ? r.many : r.few;
	}
	Array out;
	double at = uniform(ROAR_FIRST_S[0], ROAR_FIRST_S[1]);
	for (int64_t i = 0; i < count; i++) {
		if (i > 0) {
			at += uniform(ROAR_GAP_S[0], ROAR_GAP_S[1]);
		}
		Array flies;
		for (int k = 0; k < 2; k++) {
			flies.push_back(pair(uniform(ROAR_X[0], ROAR_X[1]), ROAR_Y));
		}
		Dictionary roar;
		roar["at"] = at;
		roar["flies"] = flies;
		out.push_back(roar);
	}
	return out;
}

double CaveBossKernel::claw_release(const String &kind, int64_t number) {
	double p = 0.0;
	const double *delay = RISE_DELAY_S;
	if (kind == "entry") {
		p = number < 0 ? 0.0 : number <= 4 ? ENTRY_P[number] : ENTRY_P_LATER;
		delay = ENTRY_DELAY_S;
	} else if (kind == "fast") {
		p = number < 1 ? 0.0 : number <= 3 ? FAST_P[number] : FAST_P_LATER;
	} else if (kind == "final") {
		p = FINAL_P;
	}
	if (p <= 0.0 || uniform(0.0, 1.0) >= p) {
		return -1.0;
	}
	return uniform(delay[0], delay[1]);
}

void CaveBossKernel::set_solids(const Array &list) {
	solids.clear();
	for (int64_t i = 0; i < list.size(); i++) {
		Array w = list[i];
		solids.push_back({ (double)w[0], (double)w[1], (double)w[2], (double)w[3] });
	}
}

// Controller._fly
bool CaveBossKernel::fly(Dictionary row, double dt, double time, const Dictionary &players, const Dictionary &r) const {
	bool dart = false;
	double elapsed = time - (double)row["pulse_at"];
	if (elapsed >= (double)row["duration"]) {
		row["pulse_at"] = time;
		elapsed = 0.0;
		String pulse = row["pulse"];
		if (pulse == "flight" || pulse == "launch") {
			row["pulse"] = "pause";
			row["duration"] = (double)r["pause_s"];
			row["vel"] = pair(0.0, 0.0);
		} else {
			Array pos = row["pos"];
			double cx = (double)pos[0] + 24.0;
			double cy = (double)pos[1] + 15.0;
			Variant old = row["target"];
			if (old.get_type() == Variant::NIL || !players.has(old)
					|| dist(cx, cy, players[old]) > (double)r["release_px"]) {
				Variant best;
				double bd = std::numeric_limits<double>::infinity();
				Array keys = players.keys();
				for (int64_t i = 0; i < keys.size(); i++) {
					double d = dist(cx, cy, players[keys[i]]);
					if (d <= (double)r["acquire_px"] && d < bd) {
						bd = d;
						best = keys[i];
					}
				}
				row["target"] = best;
			}
			double speed;
			Variant target = row["target"];
			if (target.get_type() == Variant::NIL) {
				int64_t direction = -(int64_t)row["direction"];
				row["direction"] = direction;
				row["heading"] = pair((double)direction, 0.0);
				speed = r["patrol_px_s"];
			} else {
				Array tp = players[target];
				double dx = (double)tp[0] - cx;
				double dy = (double)tp[1] - cy;
				double length = std::sqrt(dx * dx + dy * dy);
				if (length > 0.0) {
					row["heading"] = pair(dx / length, dy / length);
				}
				speed = r["chase_px_s"];
				dart = true;
			}
			row["pulse"] = "flight";
			row["duration"] = (double)r["flight_s"];
			row["pulse_speed"] = speed;
		}
	}
	if (String(row["pulse"]) == "pause") {
		row["vel"] = pair(0.0, 0.0);
		return dart;
	}
	double speed2 = row.get("pulse_speed", r["patrol_px_s"]);
	double duration = row["duration"];
	double ramp = std::min(1.0, std::min(std::max(0.0, elapsed) / 0.15, std::max(0.0, duration - elapsed) / 0.15));
	Array heading = row["heading"];
	double vx = speed2 * ramp * (double)heading[0];
	double vy = speed2 * ramp * (double)heading[1];
	row["vel"] = pair(vx, vy);
	Array pos = row["pos"];
	double before[2] = { (double)pos[0], (double)pos[1] };
	double delta[2] = { vx * dt, vy * dt };
	double destination[2] = { before[0] + delta[0], before[1] + delta[1] };
	Array size_a = row["size"];
	double size[2] = { (double)size_a[0], (double)size_a[1] };
	double fraction = 1.0;
	double broad[4] = { std::min(before[0], destination[0]), std::min(before[1], destination[1]),
		std::abs(delta[0]) + size[0], std::abs(delta[1]) + size[1] };
	for (const std::array<double, 4> &wall : solids) {
		if (!overlap(broad, wall)) {
			continue;
		}
		double contact = sweep_box(before, destination, size, wall);
		if (contact >= 0.0) {
			fraction = std::min(fraction, contact);
		}
	}
	if (fraction < 1.0) {
		fraction = std::max(0.0, fraction - 0.05 / std::max(std::max(std::abs(delta[0]), std::abs(delta[1])), 0.01));
		row["pos"] = pair(before[0] + delta[0] * fraction, before[1] + delta[1] * fraction);
		row["pulse"] = "pause";
		row["pulse_at"] = time;
		row["duration"] = (double)r["pause_s"];
		row["vel"] = pair(0.0, 0.0);
		return dart;
	}
	row["pos"] = pair(destination[0], destination[1]);
	if (String(row["pulse"]) != "launch") {
		fraction = 1.0;
		const double bounds[2][2] = { { -448.0, 1160.0 }, { -180.0, 1280.0 } };
		for (int axis = 0; axis < 2; axis++) {
			double lo = bounds[axis][0];
			double hi = bounds[axis][1];
			double p = destination[axis];
			if (p < lo || p > hi) {
				double boundary = p < lo ? lo : hi;
				if (delta[axis] != 0.0) {
					fraction = std::min(fraction, std::max(0.0, (boundary - before[axis]) / delta[axis]));
				}
			}
		}
		if (fraction < 1.0) {
			row["pos"] = pair(before[0] + delta[0] * fraction, before[1] + delta[1] * fraction);
			row["pulse"] = "pause";
			row["pulse_at"] = time;
			row["duration"] = (double)r["pause_s"];
			row["vel"] = pair(0.0, 0.0);
		}
	}
	return dart;
}
