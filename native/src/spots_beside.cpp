#include "spots_beside.h"

#include "group_arrival.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/rect2.hpp>

#include <vector>

using namespace godot;

namespace {

// GDScript int(x) / float(x) without an error (MEASURED, Godot 4.7.1)
bool num_ok(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::INT || t == Variant::FLOAT || t == Variant::BOOL || t == Variant::STRING || t == Variant::STRING_NAME;
}
double as_float(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::STRING || t == Variant::STRING_NAME ? String(v).to_float() : double(v);
}
int64_t as_int(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::STRING || t == Variant::STRING_NAME ? String(v).to_int() : int64_t(v);
}

} // namespace

Variant SpotsBeside::spots_beside(const Dictionary &record, const Vector2 &feet, int64_t count) {
	// `var objects: Dictionary = record.get("objects", {})`
	Dictionary objects;
	if (record.has("objects")) {
		const Variant value = record["objects"];
		if (value.get_type() != Variant::DICTIONARY) return Variant();
		objects = value;
	}
	std::vector<Rect2> walls;
	const Array rows = objects.values();
	for (int64_t i = 0; i < rows.size(); ++i) {
		if (rows[i].get_type() != Variant::DICTIONARY) continue;
		const Dictionary row = rows[i];
		const Variant terrain = row.get("terraintype", 0);
		if (!num_ok(terrain)) return Variant();
		if (as_int(terrain) != 1) continue;
		const Variant x = row.get("xmp", 0), y = row.get("ymp", 0), w = row.get("wmp", 0), h = row.get("hmp", 0);
		if (!num_ok(x) || !num_ok(y) || !num_ok(w) || !num_ok(h)) return Variant();
		// float(...) / 512.0 in double, then each a real_t, as Rect2(...) takes them
		walls.push_back(Rect2(real_t(as_float(x) / 512.0), real_t(as_float(y) / 512.0), real_t(as_float(w) / 512.0), real_t(as_float(h) / 512.0)));
	}
	Array out;
	for (int64_t step = 1; step <= SPOTS; ++step) {
		for (const double side : { 1.0, -1.0 }) {
			if (out.size() >= count) return out;
			const Vector2 probe(real_t(double(feet.x) + side * double(step) * STEP), real_t(double(feet.y) - 48.0));
			const Vector2 ground = GroupArrival::ground_under(objects, probe);
			if (!ground.is_finite()) continue;
			// REVIVE_ALL_BODY is a (real_t) Vector2: its components widen to double here
			const Rect2 body(real_t(double(ground.x) - double(real_t(BODY_W)) * 0.5 + 1.0), real_t(double(ground.y) - double(real_t(BODY_H)) + 1.0),
					real_t(double(real_t(BODY_W)) - 2.0), real_t(double(real_t(BODY_H)) - 2.0));
			bool blocked = false;
			for (const Rect2 &wall : walls) {
				if (wall.intersects(body)) {
					blocked = true;
					break;
				}
			}
			if (blocked) continue;
			out.append(ground);
		}
	}
	while (out.size() < count) out.append(feet);
	return out;
}

Array SpotsBeside::constants() { return Array::make(STEP, SPOTS, Vector2(BODY_W, BODY_H)); }

void SpotsBeside::_bind_methods() {
	ClassDB::bind_static_method("SpotsBeside", D_METHOD("spots_beside", "record", "feet", "count"), &SpotsBeside::spots_beside);
	ClassDB::bind_static_method("SpotsBeside", D_METHOD("constants"), &SpotsBeside::constants);
}
