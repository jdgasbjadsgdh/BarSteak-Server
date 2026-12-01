#include "zombie_interest.h"

#include "hp_object_cap.h"

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/string.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <utility>

using namespace godot;

namespace zombie_interest {

namespace {

const Variant &pogozombie() {
	static const Variant v = String("lab.pogozombie");
	return v;
}

bool has_hp(const Dictionary &props) {
	return props.has("hitpoints") && int64_t(props["hitpoints"]) != -1;
}

} // namespace

bool steered(const Variant &vid) {
	return vid == pogozombie();
}

bool budgeted(const Variant &vid) {
	return vid == pogozombie();
}

int64_t budget() {
	static const int64_t value = [] {
		String text = OS::get_singleton()->get_environment("BARSTEAK_CROWD_BUDGET");
		return text.is_valid_int() && text.to_int() > 0 ? text.to_int() : HpObjectCap::BUDGET;
	}();
	return value;
}

Crowd::Crowd(const Dictionary &objects, int64_t budget, bool compact) {
	Array keys = objects.keys();
	Array values = objects.values();
	// Every room is published through here: one with no crowd costs a vid
	// look per row and nothing more.
	int64_t members = 0;
	for (int64_t i = 0; i < values.size(); ++i) {
		if (values[i].get_type() == Variant::DICTIONARY && budgeted(Dictionary(values[i]).get("vid", Variant()))) ++members;
	}
	if (members == 0) return;
	rows_.reserve(size_t(members));
	int64_t others = 0, crowd = 0;
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (values[i].get_type() != Variant::DICTIONARY) continue;
		Dictionary props = values[i];
		if (!has_hp(props)) continue;
		int64_t id = keys[i].get_type() == Variant::INT ? int64_t(keys[i]) : 0;
		int64_t bytes = compact ? HpObjectCap::estimate_compact_row(id, props) : HpObjectCap::estimate_row(id, props);
		if (!budgeted(props.get("vid", Variant()))) {
			others += bytes;
			continue;
		}
		double x = double(props.get("xmp", (int64_t)0)) + double(props.get("wmp", (int64_t)0)) / 2.0;
		double y = double(props.get("ymp", (int64_t)0)) + double(props.get("hmp", (int64_t)0)) / 2.0;
		rows_.push_back({ keys[i], x, y, bytes });
		crowd += bytes;
	}
	room_ = std::max<int64_t>(0, budget - others);
	limited_ = !rows_.empty() && crowd > room_;
}

Array Crowd::left_out(const Vector2 &at, const Dictionary &known) const {
	Array out;
	if (!limited_) return out;
	std::vector<std::pair<double, size_t>> order;
	order.reserve(rows_.size());
	for (size_t i = 0; i < rows_.size(); ++i) {
		const Row &row = rows_[i];
		double d = std::hypot(row.x - double(at.x), row.y - double(at.y));
		if (known.has(row.id)) d *= 0.8;
		order.emplace_back(d, i);
	}
	std::sort(order.begin(), order.end());
	int64_t used = 0;
	for (const auto &entry : order) {
		const Row &row = rows_[entry.second];
		if (used + row.bytes <= room_) used += row.bytes;
		else out.push_back(row.id);
	}
	return out;
}

Dictionary without(const Dictionary &objects, const Array &left_out) {
	Dictionary view = objects.duplicate(false);
	for (int64_t i = 0; i < left_out.size(); ++i) view.erase(left_out[i]);
	return view;
}

namespace {

int64_t ival(const Dictionary &d, const char *key, int64_t fallback = 0) {
	const Variant v = d.get(key, Variant());
	return v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT ? int64_t(v) : fallback;
}

// a vel axis with an acceleration: the speed (law units: mp/ms * 256) steps
// by `accel` a ms within [lo, hi]; the distance (mp) after `ms`
double accel_axis(double v0, double accel, double lo, double hi, double ms) {
	double v = std::min(hi, std::max(lo, v0));
	double cap = accel > 0 ? hi : lo;
	double tc = accel != 0 ? std::max(0.0, (cap - v) / accel) : ms;
	if (ms <= tc) return (v * ms + .5 * accel * ms * ms) / 256.0;
	return (v * tc + .5 * accel * tc * tc + cap * (ms - tc)) / 256.0;
}

// a path's points ({xmp, ymp, dt}), from `from`
Array path_points(const Dictionary &law) {
	if (law.get("to", Variant()).get_type() == Variant::DICTIONARY) {
		Array one;
		one.push_back(law["to"]);
		return one;
	}
	const Variant waypoint = law.get("waypoint", Variant());
	return waypoint.get_type() == Variant::DICTIONARY ? Array(Dictionary(waypoint).get("points", Array())) : Array();
}

} // namespace

Vector2 law_position(const Dictionary &law, const Vector2 &from, double ms, bool *ended) {
	if (ended) *ended = false;
	const Variant vel_v = law.get("vel", Variant());
	if (vel_v.get_type() == Variant::DICTIONARY) {
		const Dictionary vel = vel_v;
		// x: (xvel >> 8) mp a ms (no xaccel is ever sent for these)
		double x = double(from.x) + double(ival(vel, "xvel") >> 8) * ms;
		double y = double(from.y);
		if (vel.has("yaccel")) {
			y += accel_axis(double(ival(vel, "yvel")), double(ival(vel, "yaccel")), double(ival(vel, "minyvel", -50000)), double(ival(vel, "maxyvel", 50000)), ms);
		} else {
			y += double(ival(vel, "yvel") >> 8) * ms;
		}
		return Vector2(real_t(x), real_t(y));
	}
	const Array points = path_points(law);
	if (points.is_empty()) return from;
	Vector2 at = from;
	double left = ms;
	for (int64_t i = 0; i < points.size(); ++i) {
		const Dictionary point = points[i];
		const Vector2 to(real_t(ival(point, "xmp")), real_t(ival(point, "ymp")));
		const double dt = double(std::max<int64_t>(1, ival(point, "dt", 1)));
		if (left < dt) return at + (to - at) * real_t(left / dt);
		left -= dt;
		at = to;
	}
	if (ended) *ended = true;
	return at;
}

Dictionary law_after(const Dictionary &law, const Vector2 &from, double ms) {
	const Variant vel_v = law.get("vel", Variant());
	if (vel_v.get_type() == Variant::DICTIONARY) {
		Dictionary vel = Dictionary(vel_v).duplicate();
		if (vel.has("yaccel")) {
			double v = double(ival(vel, "yvel")) + double(ival(vel, "yaccel")) * ms;
			v = std::min(double(ival(vel, "maxyvel", 50000)), std::max(double(ival(vel, "minyvel", -50000)), v));
			vel["yvel"] = int64_t(std::llround(v));
		}
		Dictionary out;
		out["vel"] = vel;
		return out;
	}
	const Array points = path_points(law);
	double left = ms;
	Array rest;
	for (int64_t i = 0; i < points.size(); ++i) {
		Dictionary point = Dictionary(points[i]).duplicate();
		const double dt = double(std::max<int64_t>(1, ival(point, "dt", 1)));
		if (left >= dt) {
			left -= dt;
			continue;
		}
		point["dt"] = std::max<int64_t>(1, std::llround(dt - left));
		left = 0;
		rest.push_back(point);
	}
	Dictionary out;
	if (rest.is_empty()) return out;
	if (rest.size() == 1) {
		out["to"] = rest[0];
	} else {
		Dictionary waypoint;
		waypoint["points"] = rest;
		out["waypoint"] = waypoint;
	}
	return out;
}

Dictionary Steering::publish(const Dictionary &objects, int64_t dt) {
	// A Delta's updates take effect at the start of its dt (a move-to reaches
	// its point at the end): a law taken up now begins at this window's
	// start, and a row (a create) is the state there; the client then runs
	// it for the window's dt.
	const double at = clock_;
	at_ = at;
	clock_ += double(std::max<int64_t>(0, dt));
	++publication_;
	Dictionary out;
	bool any = false;
	const Array keys = objects.keys();
	const Array values = objects.values();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (values[i].get_type() != Variant::DICTIONARY || keys[i].get_type() != Variant::INT) continue;
		const Dictionary row = values[i];
		if (!row.has("steered")) continue;
		if (!any) {
			out = objects.duplicate(false);
			any = true;
		}
		const int64_t id = keys[i];
		auto found = steer_.find(id);
		if (found == steer_.end()) {
			Steer fresh;
			fresh.from = Vector2(real_t(ival(row, "xmp")), real_t(ival(row, "ymp")));
			fresh.start = at;
			fresh.end_at = std::numeric_limits<double>::infinity();
			found = steer_.emplace(id, fresh).first;
		}
		Steer &s = found->second;
		s.seen = publication_;
		// unchanged, its law running on: the row that went out last time
		if (UtilityFunctions::is_same(row, s.input) && at < s.end_at && (uint64_t(id) + publication_) % REFRESH_EVERY != 0) {
			out[keys[i]] = s.published;
			continue;
		}
		bool ended = false;
		Vector2 now = s.law.is_empty() ? s.from : law_position(s.law, s.from, at - s.start, &ended);
		if (ended) {
			s.from = now;
			s.law = Dictionary();
			s.start = at;
			s.origin = Array();
		}
		const Array taken = row.get("law_taken", Array());
		int64_t first = 0;
		for (int64_t j = taken.size() - 1; j >= 0; --j) {
			if (UtilityFunctions::is_same(taken[j], s.last_taken)) {
				first = j + 1;
				break;
			}
		}
		if (!taken.is_empty()) s.last_taken = taken[taken.size() - 1];
		for (int64_t j = first; j < taken.size(); ++j) {
			const Dictionary law = taken[j];
			if (j + 1 < taken.size()) {
				// a path this publication never carried: its end
				const Array points = path_points(law);
				if (!points.is_empty()) {
					const Dictionary last = points[points.size() - 1];
					now = Vector2(real_t(ival(last, "xmp")), real_t(ival(last, "ymp")));
				}
				continue;
			}
			s.from = now;
			s.law = law;
			s.start = at;
			s.origin = Array();
			s.origin.push_back(int64_t(std::llround(double(now.x))));
			s.origin.push_back(int64_t(std::llround(double(now.y))));
			s.origin.push_back(law);
		}
		// where its path ends (a vel runs on until the next law)
		s.end_at = std::numeric_limits<double>::infinity();
		const Array points = s.law.is_empty() ? Array() : path_points(s.law);
		if (!points.is_empty()) {
			double total = 0;
			for (int64_t j = 0; j < points.size(); ++j) total += double(std::max<int64_t>(1, ival(Dictionary(points[j]), "dt", 1)));
			s.end_at = s.start + total;
		}
		Dictionary next = row.duplicate(false);
		next.erase("law_taken");
		next.erase("steered");
		next["xmp"] = int64_t(std::llround(double(now.x)));
		next["ymp"] = int64_t(std::llround(double(now.y)));
		const Dictionary running = s.law.is_empty() ? Dictionary() : law_after(s.law, s.from, at - s.start);
		if (running.is_empty()) {
			next.erase("move");
			next.erase("law_origin");
		} else {
			next["move"] = running;
			next["law_origin"] = s.origin;
		}
		s.input = row;
		s.published = next;
		out[keys[i]] = next;
	}
	for (auto it = steer_.begin(); it != steer_.end();) it = it->second.seen == publication_ ? std::next(it) : steer_.erase(it);
	return any ? out : objects;
}

Dictionary Steering::current(int64_t id) const {
	const auto found = steer_.find(id);
	if (found == steer_.end() || found->second.published.is_empty()) return Dictionary();
	const Steer &s = found->second;
	bool ended = false;
	const Vector2 now = s.law.is_empty() ? s.from : law_position(s.law, s.from, at_ - s.start, &ended);
	Dictionary row = s.published.duplicate(false);
	row["xmp"] = int64_t(std::llround(double(now.x)));
	row["ymp"] = int64_t(std::llround(double(now.y)));
	const Dictionary running = s.law.is_empty() || ended ? Dictionary() : law_after(s.law, s.from, at_ - s.start);
	if (running.is_empty()) {
		row.erase("move");
		row.erase("law_origin");
	} else {
		row["move"] = running;
		row["law_origin"] = s.origin;
	}
	return row;
}

} // namespace zombie_interest
