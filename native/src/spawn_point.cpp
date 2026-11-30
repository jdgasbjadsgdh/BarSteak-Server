#include "spawn_point.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>

#include <cmath>

using namespace godot;

Vector2 SpawnPoint::of_room(const Dictionary &data) {
	if (!data.has("spawn")) return Vector2(INFINITY, INFINITY);
	int64_t id = data["spawn"];
	Array rows = data.get("objects", Array());
	for (int64_t i = 0; i < rows.size(); i++) {
		if (rows[i].get_type() != Variant::ARRAY) continue;
		Array row = rows[i];
		if (row.size() < 2 || int64_t(row[0]) != id || row[1].get_type() != Variant::DICTIONARY) continue;
		Dictionary props = row[1];
		return Vector2(double(props.get("xmp", 0)) / 512.0, double(props.get("ymp", 0)) / 512.0);
	}
	return Vector2(INFINITY, INFINITY);
}

void SpawnPoint::_bind_methods() {
	ClassDB::bind_static_method("SpawnPoint", D_METHOD("of_room", "data"), &SpawnPoint::of_room);
}
