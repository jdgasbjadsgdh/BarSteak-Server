#include "loot_press.h"

#include <godot_cpp/core/class_db.hpp>

#include <cmath>
#include <limits>

using namespace godot;

Array LootPress::kit_lost(const Array &before, const Array &after) {
	Dictionary counts;
	for (int64_t i = 0; i < after.size(); ++i) counts[after[i]] = int64_t(counts.get(after[i], int64_t(0))) + 1;
	Array lost;
	for (int64_t i = 0; i < before.size(); ++i) {
		const Variant &type = before[i];
		if (int64_t(counts.get(type, int64_t(0))) > 0) counts[type] = int64_t(counts[type]) - 1;
		else lost.append(type);
	}
	return lost;
}

bool LootPress::kit_gained(const Array &before, const Array &after) {
	Dictionary counts;
	for (int64_t i = 0; i < before.size(); ++i) counts[before[i]] = int64_t(counts.get(before[i], int64_t(0))) + 1;
	for (int64_t i = 0; i < after.size(); ++i) {
		counts[after[i]] = int64_t(counts.get(after[i], int64_t(0))) - 1;
		if (int64_t(counts[after[i]]) < 0) return true;
	}
	return false;
}

int64_t LootPress::spot_near(const Array &spots, const Rect2 &body, double below_px) {
	// GDScript reads each real_t (float) component into a 64-bit float before
	// the arithmetic; so does this, in the same order.
	const Vector2 center = body.get_center();
	const Vector2 end = body.get_end();
	int64_t best = -1;
	double nearest = std::numeric_limits<double>::infinity();
	for (int64_t i = 0; i < spots.size(); ++i) {
		const Array spot = spots[i];
		const Vector2 at = spot[0];
		const double reach = spot[1];
		const double gap = std::fabs(double(at.x) - double(center.x)) - double(body.size.x) * 0.5;
		const double dx = 0.0 > gap ? 0.0 : gap; // maxf(0.0, gap): Godot's MAX(a, b)
		if (dx > reach || double(end.y) < double(at.y) - below_px) continue;
		if (dx < nearest) {
			nearest = dx;
			best = i;
		}
	}
	return best;
}

Array LootPress::kit_before(const Array &seen, const Array &watched, int64_t frame, const String &room) {
	Variant best = Array();
	int64_t best_frame = -1;
	for (int64_t i = 0; i < seen.size(); ++i) {
		const Array entry = seen[i];
		const int64_t at = entry[0];
		if (at < frame && at > best_frame) {
			best = entry[1];
			best_frame = at;
		}
	}
	if (!watched.is_empty()) {
		const int64_t at = watched[4];
		if (at < frame && at > best_frame && String(watched[3]) == room) {
			best = watched[2];
			best_frame = at;
		}
	}
	return Array::make(best_frame >= 0, best);
}

Dictionary LootPress::note_spot(const Dictionary &entry, const String &room, const Vector2 &at, double reach, int64_t max_spots) {
	Dictionary out = entry;
	if (String(out.get("room", "")) != room) {
		out = Dictionary();
		out["room"] = room;
		out["spots"] = Array();
	}
	Array spots = out["spots"];
	spots.append(Array::make(at, reach));
	if (spots.size() > max_spots) spots.pop_front();
	return out;
}

void LootPress::_bind_methods() {
	ClassDB::bind_static_method("LootPress", D_METHOD("kit_lost", "before", "after"), &LootPress::kit_lost);
	ClassDB::bind_static_method("LootPress", D_METHOD("kit_gained", "before", "after"), &LootPress::kit_gained);
	ClassDB::bind_static_method("LootPress", D_METHOD("spot_near", "spots", "body", "below_px"), &LootPress::spot_near);
	ClassDB::bind_static_method("LootPress", D_METHOD("kit_before", "seen", "watched", "frame", "room"), &LootPress::kit_before);
	ClassDB::bind_static_method("LootPress", D_METHOD("note_spot", "entry", "room", "at", "reach", "max_spots"), &LootPress::note_spot);
}
