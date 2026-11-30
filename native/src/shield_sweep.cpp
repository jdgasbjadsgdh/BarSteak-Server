#include "shield_sweep.h"

#include <godot_cpp/core/class_db.hpp>

#include <cmath>

using namespace godot;

bool ShieldSweep::touches(const Array &shields, const Rect2 &rect) {
	for (int64_t i = 0; i < shields.size(); ++i)
		if (Rect2(shields[i]).intersects(rect)) return true;
	return false;
}

bool ShieldSweep::swept_touches(const Array &shields, const Rect2 &rect, const Vector2 &moved) {
	if (touches(shields, rect)) return true;
	if (moved == Vector2()) return false;
	const Vector2 from = rect.position - moved; // real_t, as the script's Vector2
	for (int64_t i = 0; i < shields.size(); ++i) {
		const Rect2 shield = shields[i];
		const Rect2 grown(shield.position - rect.size, shield.size + rect.size);
		const Vector2 grown_end = grown.get_end();
		double t0 = 0.0, t1 = 1.0;
		bool hit = true;
		for (int axis = 0; axis < 2; ++axis) {
			const double lo = grown.position[axis];
			const double hi = grown_end[axis];
			const double m = moved[axis];
			const double f = from[axis];
			if (std::fabs(m) < 0.000001) {
				if (f <= lo || f >= hi) hit = false;
			} else {
				const double u = (lo - f) / m;
				const double v = (hi - f) / m;
				const double near = u < v ? u : v; // minf(u, v): Godot's MIN
				const double far = u > v ? u : v; // maxf(u, v): Godot's MAX
				t0 = t0 > near ? t0 : near; // maxf(t0, ...)
				t1 = t1 < far ? t1 : far; // minf(t1, ...)
				if (t0 >= t1) hit = false;
			}
			if (!hit) break;
		}
		if (hit) return true;
	}
	return false;
}

void ShieldSweep::_bind_methods() {
	ClassDB::bind_static_method("ShieldSweep", D_METHOD("touches", "shields", "rect"), &ShieldSweep::touches);
	ClassDB::bind_static_method("ShieldSweep", D_METHOD("swept_touches", "shields", "rect", "moved"), &ShieldSweep::swept_touches);
}
