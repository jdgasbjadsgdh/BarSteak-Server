#include "sc_shot_kernel.h"

#include "names.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace godot;

namespace {

inline double end_x(const Rect2 &r) {
	return (double)(r.position.x + r.size.x);
}

inline double end_y(const Rect2 &r) {
	return (double)(r.position.y + r.size.y);
}

inline double axis(const Vector2 &v, int a) {
	return a == 0 ? (double)v.x : (double)v.y;
}

inline double lerpd(double from, double to, double w) {
	return from + (to - from) * w;
}

} // namespace

void ScShotKernel::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_solid", "rects"), &ScShotKernel::set_solid);
	ClassDB::bind_method(D_METHOD("set_surfaces", "list"), &ScShotKernel::set_surfaces);
	ClassDB::bind_method(D_METHOD("terrain_ahead", "pos", "step", "size", "mask"), &ScShotKernel::terrain_ahead);
	ClassDB::bind_method(D_METHOD("landing_top", "from", "to", "size"), &ScShotKernel::landing_top);
	ClassDB::bind_method(D_METHOD("plinko", "position", "velocity", "size", "dt", "support"), &ScShotKernel::plinko);
}

void ScShotKernel::set_solid(const Array &rects) {
	solid.clear();
	for (int64_t i = 0; i < rects.size(); i++) {
		solid.push_back(rects[i]);
	}
}

void ScShotKernel::set_surfaces(const Array &list) {
	const Names &n = N();
	surfaces.clear();
	surfaces.reserve(list.size());
	for (int64_t i = 0; i < list.size(); i++) {
		Dictionary s = list[i];
		Surface out;
		out.box = s[n.box];
		out.old = s[n.old];
		out.one_way = s[n.one_way];
		Object *node = s[n.id_key];
		out.id = node != nullptr ? (int64_t)node->get_instance_id() : 0;
		surfaces.push_back(out);
	}
}

// SCShotPhysics.sweep
bool ScShotKernel::sweep(Vector2 start, Vector2 end, Vector2 size, Rect2 box, double &fraction, Vector2 &normal) {
	if (Rect2(start, size).intersects(box)) {
		double depths[4] = {
			(double)start.x + (double)size.x - (double)box.position.x,
			end_x(box) - (double)start.x,
			(double)start.y + (double)size.y - (double)box.position.y,
			end_y(box) - (double)start.y,
		};
		const Vector2 normals[4] = { Vector2(-1, 0), Vector2(1, 0), Vector2(0, -1), Vector2(0, 1) };
		int best = 0;
		for (int i = 1; i < 4; i++) {
			if (depths[i] < depths[best]) {
				best = i;
			}
		}
		fraction = 0.0;
		normal = normals[best];
		return true;
	}
	double enter = 0.0;
	double leave = 1.0;
	Vector2 face_normal;
	for (int a = 0; a < 2; a++) {
		double origin = axis(start, a);
		double delta = axis(end, a) - origin;
		double lo = axis(box.position, a) - axis(size, a);
		double hi = a == 0 ? end_x(box) : end_y(box);
		if (std::abs(delta) < 1e-12) {
			if (origin <= lo || origin >= hi) {
				return false;
			}
			continue;
		}
		double near_t = (lo - origin) / delta;
		double far_t = (hi - origin) / delta;
		Vector2 face = a == 0 ? Vector2(-1, 0) : Vector2(0, -1);
		if (delta < 0) {
			face = -face;
		}
		if (near_t > far_t) {
			std::swap(near_t, far_t);
		}
		if (near_t >= enter) {
			enter = near_t;
			face_normal = face;
		}
		leave = std::min(leave, far_t);
		if (enter > leave) {
			return false;
		}
	}
	if (face_normal == Vector2() || enter < 0 || enter > 1 || leave <= 0) {
		return false;
	}
	fraction = enter;
	normal = face_normal;
	return true;
}

// SCShotPhysics.stop_at_face
Vector2 ScShotKernel::stop_at_face(Vector2 point, Vector2 size, Rect2 box, Vector2 normal) {
	if (normal.x < 0) {
		point.x = (real_t)((double)box.position.x - (double)size.x);
	} else if (normal.x > 0) {
		point.x = (real_t)end_x(box);
	} else if (normal.y < 0) {
		point.y = (real_t)((double)box.position.y - (double)size.y);
	} else {
		point.y = (real_t)end_y(box);
	}
	return point;
}

// SCShotPhysics.roll_velocity
double ScShotKernel::roll_velocity(double x, double width, double vx, double top) const {
	std::vector<Vector2> intervals;
	for (const Surface &s : surfaces) {
		if (std::abs((double)s.box.position.y - top) <= 1.0) {
			intervals.push_back(Vector2(s.box.position.x, (real_t)end_x(s.box)));
		}
	}
	std::stable_sort(intervals.begin(), intervals.end(), [](const Vector2 &a, const Vector2 &b) {
		return a.x < b.x || (a.x == b.x && a.y < b.y);
	});
	std::vector<Vector2> merged;
	for (const Vector2 &interval : intervals) {
		if (!merged.empty() && (double)interval.x - (double)merged.back().y < width) {
			merged.back().y = (real_t)std::max((double)merged.back().y, (double)interval.y);
		} else {
			merged.push_back(interval);
		}
	}
	const double slow = 6000.0 / 512.0;
	for (const Vector2 &band : merged) {
		if (x + width <= (double)band.x || x >= (double)band.y) {
			continue;
		}
		double left = x + width - (double)band.x + 0.5;
		double right = (double)band.y - x + 0.5;
		double direction;
		if (std::abs(vx) <= slow) {
			direction = left < right ? -1.0 : 1.0;
		} else {
			direction = vx > 0 ? 1.0 : (vx < 0 ? -1.0 : 0.0);
		}
		double distance = direction < 0 ? left : right;
		return direction * std::max(std::abs(vx), std::max(23000.0 / 512.0, std::min(76000.0 / 512.0, distance / 0.35)));
	}
	return vx;
}

// SCShot._terrain_ahead (and _sooner): the walls, then the solid pieces, the
// earliest sweep kept.
Array ScShotKernel::terrain_ahead(Vector2 pos, Vector2 step, Vector2 size, int64_t mask) const {
	Array out;
	if (mask == 0) {
		return out;
	}
	Vector2 to = pos + step;
	Rect2 swept = Rect2(pos, size).merge(Rect2(to, size)).grow(1.0);
	bool found = false;
	double best_fraction = 0.0;
	Vector2 best_normal;
	Rect2 best_box;
	auto consider = [&](const Rect2 &box) {
		if (!swept.intersects(box)) {
			return;
		}
		double fraction;
		Vector2 normal;
		if (!sweep(pos, to, size, box, fraction, normal)) {
			return;
		}
		if (!found || fraction < best_fraction) {
			found = true;
			best_fraction = fraction;
			best_normal = normal;
			best_box = box;
		}
	};
	if (mask & 0b01) {
		for (const Rect2 &box : solid) {
			consider(box);
		}
	}
	for (const Surface &s : surfaces) {
		if (!s.one_way) {
			consider(s.box);
		}
	}
	if (!found) {
		return out;
	}
	out.push_back(best_fraction);
	out.push_back(best_normal);
	out.push_back(best_box);
	out.push_back(stop_at_face(pos + step * (real_t)best_fraction, size, best_box, best_normal));
	return out;
}

// SCShot._landing_surface
double ScShotKernel::landing_top(Vector2 from, Vector2 to, Vector2 size) const {
	double top = std::numeric_limits<double>::infinity();
	for (const Surface &s : surfaces) {
		const Rect2 &box = s.box;
		if ((double)from.y + (double)size.y <= (double)box.position.y
				&& (double)to.y + (double)size.y >= (double)box.position.y
				&& (double)to.x + (double)size.x > (double)box.position.x
				&& (double)to.x < end_x(box)) {
			top = std::min(top, (double)box.position.y);
		}
	}
	return top;
}

// SCShot._step_plinko's motion (the bounce sound stays the GDScript's).
Array ScShotKernel::plinko(Vector2 position, Vector2 velocity, Vector2 size, double dt, int64_t support) const {
	Vector2 from = position;
	for (const Surface &s : surfaces) {
		if (support == 0 || s.id != support) {
			continue;
		}
		const Rect2 &old = s.old;
		if ((double)from.x + (double)size.x > (double)old.position.x && (double)from.x < end_x(old)
				&& std::abs((double)from.y + (double)size.y - (double)old.position.y) < 1.0) {
			from += s.box.position - old.position;
		}
	}
	int64_t next_support = 0;
	const double slow = 6000.0 / 512.0;
	if (std::abs((double)velocity.x) < slow) {
		velocity.x = (real_t)((velocity.x >= 0 ? 1.0 : -1.0) * slow);
	}
	const double g = 340000.0 / 512.0;
	double vy = velocity.y;
	Vector2 to = from + velocity * (real_t)dt + Vector2(0, (real_t)(0.5 * g * dt * dt));
	velocity.y = (real_t)std::min(180000.0 / 512.0, vy + g * dt);
	bool hit = false;
	double hit_fraction = 0.0;
	Vector2 hit_normal;
	Rect2 hit_box;
	int64_t hit_id = 0;
	for (const Surface &s : surfaces) {
		const Rect2 &box = s.box;
		bool candidate = false;
		double fraction = 0.0;
		Vector2 normal;
		if (s.one_way) {
			const Rect2 &old = s.old;
			double before = (double)from.y + (double)size.y - (double)old.position.y;
			double after = (double)to.y + (double)size.y - (double)box.position.y;
			if (before > 1.0 || after < 0 || after <= before) {
				continue;
			}
			double f = std::clamp(-before / (after - before), 0.0, 1.0);
			double cx = lerpd(from.x, to.x, f);
			double px = lerpd(old.position.x, box.position.x, f);
			if (cx + (double)size.x > px && cx < px + (double)box.size.x) {
				candidate = true;
				fraction = f;
				normal = Vector2(0, -1);
			}
		} else {
			candidate = sweep(from, to, size, box, fraction, normal);
		}
		if (candidate && (!hit || fraction < hit_fraction)) {
			hit = true;
			hit_fraction = fraction;
			hit_normal = normal;
			hit_box = box;
			hit_id = s.id;
		}
	}
	if (hit) {
		double f = hit_fraction;
		Vector2 point = stop_at_face(from.lerp(to, (real_t)f), size, hit_box, hit_normal);
		double rest = dt * (1 - f);
		if (hit_normal.y < 0) {
			double rebound = std::max(0.0, vy + g * dt * f) * 0.625;
			velocity.y = (real_t)(rebound >= 12000.0 / 512.0 ? -rebound : 0.0);
			if (velocity.y == 0) {
				velocity.x = (real_t)roll_velocity(point.x, size.x, velocity.x, hit_box.position.y);
				to.x = (real_t)((double)point.x + (double)velocity.x * rest);
			} else {
				to.x = (real_t)((double)from.x + (double)velocity.x * dt);
			}
			to.y = (real_t)((double)point.y - 1.0 / 512.0 + (double)velocity.y * rest);
			if (velocity.y == 0 && (double)to.x + (double)size.x > (double)hit_box.position.x && (double)to.x < end_x(hit_box)) {
				next_support = hit_id;
			}
		} else if (hit_normal.y > 0) {
			velocity.y = (real_t)(std::abs((double)velocity.y) * 0.625);
			to.x = (real_t)((double)from.x + (double)velocity.x * dt);
			to.y = (real_t)((double)point.y + 1.0 / 512.0 + (double)velocity.y * rest);
		} else {
			velocity.x = (real_t)((double)velocity.x * -0.8);
			to.x = (real_t)((double)point.x + (double)hit_normal.x / 512.0 + (double)velocity.x * rest);
		}
	}
	Array out;
	out.push_back(to);
	out.push_back(velocity);
	out.push_back(next_support);
	out.push_back(hit);
	return out;
}
