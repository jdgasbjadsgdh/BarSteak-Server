#include "player_pose.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2.hpp>

using namespace godot;
using namespace script_values;

namespace player_pose {

// Vector2(x, y): MEASURED, an int, a float or a bool each
bool part_ok(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::INT || t == Variant::FLOAT || t == Variant::BOOL;
}

} // namespace player_pose

using namespace player_pose;

Variant PlayerPose::pose(const Dictionary &props, double mp) {
	const Variant w = props.get("wmp_", (int64_t)7680), h = props.get("hmp_", (int64_t)17920);
	const Variant x = props.get("xmp_", (int64_t)0), y = props.get("ymp_", (int64_t)0);
	if (!part_ok(w) || !part_ok(h) || !part_ok(x) || !part_ok(y)) return Variant();
	// Vector2 / float (the script's real_t vectors), then the feet below the
	// box's middle
	const Vector2 size = Vector2(double(w), double(h)) / (real_t)mp;
	const Vector2 feet = Vector2(double(x), double(y)) / (real_t)mp + Vector2((double)size.x * 0.5, (double)size.y);
	const Variant hp = props.get("hitpoints_", (int64_t)150), most = props.get("maxhitpoints_", (int64_t)150);
	const Variant facing = props.get("facing_", (int64_t)0);
	if (!num_ok(hp) || !num_ok(most) || !num_ok(facing)) return Variant();
	const int64_t degrees = as_int(facing);
	Dictionary out;
	out["size"] = size;
	out["feet"] = feet;
	out["health"] = as_int(hp);
	out["max"] = as_int(most);
	out["facing"] = degrees > 90 && degrees < 270 ? -1.0 : 1.0;
	return out;
}

int64_t PlayerPose::damage_gate(bool bullet, bool object_damage, bool client_hurts, bool hurt_boxes, bool can_damage, bool sink_valid, double amount) {
	// a shot, an object with its own damage, or an enemy whose touch the
	// client decides: the client applies it already
	if (bullet || object_damage || (client_hurts && hurt_boxes)) return -1;
	if (!can_damage || !sink_valid || amount <= 0.0) return -1;
	// (a hit under half a point still goes, as 0)
	return UtilityFunctions::roundi(amount);
}

Variant PlayerPose::held_due(const Array &rows, int64_t now, int64_t grace_ms) {
	// rows: [alive, taken ms, can end]; the freed are dropped
	Array kept, ending;
	for (int64_t i = 0; i < rows.size(); ++i) {
		if (rows[i].get_type() != Variant::ARRAY || Array(rows[i]).size() < 3) return Variant();
		const Array row = rows[i];
		if (!row[0].booleanize()) continue;
		if (!num_ok(row[1])) return Variant();
		if (now - as_int(row[1]) < grace_ms) kept.append((int64_t)i);
		else if (row[2].booleanize()) ending.append((int64_t)i);
	}
	return Array::make(kept, ending);
}

void PlayerPose::_bind_methods() {
	ClassDB::bind_static_method("PlayerPose", D_METHOD("pose", "props", "mp"), &PlayerPose::pose);
	ClassDB::bind_static_method("PlayerPose",
			D_METHOD("damage_gate", "bullet", "object_damage", "client_hurts", "hurt_boxes", "can_damage", "sink_valid", "amount"), &PlayerPose::damage_gate);
	ClassDB::bind_static_method("PlayerPose", D_METHOD("held_due", "rows", "now", "grace_ms"), &PlayerPose::held_due);
}
