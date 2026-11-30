#include "shot_rows.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rect2i.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector2i.hpp>

using namespace godot;
using namespace script_values;

namespace shot_rows {

bool rect_ok(const Variant &v) { return v.get_type() == Variant::RECT2 || v.get_type() == Variant::RECT2I; }
Rect2 as_rect(const Variant &v) { return v.get_type() == Variant::RECT2I ? Rect2(Rect2i(v)) : Rect2(v); }
bool vec_ok(const Variant &v) { return v.get_type() == Variant::VECTOR2 || v.get_type() == Variant::VECTOR2I; }
Vector2 as_vec(const Variant &v) { return v.get_type() == Variant::VECTOR2I ? Vector2(Vector2i(v)) : Vector2(v); }
// `for hit: Array in list`: an Array (a PackedStringArray converts; its
// texts are no boxes, so the script stops at the box anyway)
bool row_ok(const Variant &v) { return v.get_type() == Variant::ARRAY; }
int64_t mp(double px) { return UtilityFunctions::roundi(px * 512.0); }

} // namespace shot_rows

using namespace shot_rows;

Variant ShotRows::shot_boxes(const Dictionary &info, bool held) {
	const Variant shield = info.get("shield", false);
	if (!bool_ok(shield)) return Variant();
	// one an original client's shield took: hurts no one, stays shieldable
	const bool shieldable = shield.booleanize() || held;
	const Variant list_v = info.get("boxes", Array());
	if (list_v.get_type() != Variant::ARRAY) return Variant();
	const Array list = list_v;
	Array out;
	for (int64_t i = 0; i < list.size(); ++i) {
		if (!row_ok(list[i])) return Variant();
		const Array hit = list[i];
		if (hit.size() < 1 || !rect_ok(hit[0])) return Variant();
		int64_t damage = 0;
		if (!held) {
			if (hit.size() < 2 || !num_ok(hit[1])) return Variant();
			damage = as_int(hit[1]);
		}
		if (hit.size() < 3) return Variant();
		// REMOVETYPE: bit 2, a shield removes it; bit 4, it ends on its first hurt
		const int64_t removetype = (hit[2].booleanize() ? 4 : 0) | (shieldable ? 3 : 0);
		out.append(Array::make(as_rect(hit[0]), damage, removetype));
	}
	return out;
}

Variant ShotRows::touch_boxes(const Array &hits, const Array &feet, double reach) {
	// published only near a player (each box is a move-to per publication)
	bool near = false;
	for (int64_t i = 0; i < hits.size(); ++i) {
		if (!row_ok(hits[i])) return Variant();
		if (near) continue;
		const Array hit = hits[i];
		if (hit.size() < 1 || !rect_ok(hit[0])) return Variant();
		const Rect2 grown = as_rect(hit[0]).grow((real_t)reach);
		for (int64_t j = 0; j < feet.size(); ++j) {
			if (!vec_ok(feet[j])) return Variant();
			if (grown.has_point(as_vec(feet[j]))) {
				near = true;
				break;
			}
		}
	}
	Array out;
	if (!near) return out;
	for (int64_t i = 0; i < hits.size(); ++i) {
		const Array hit = hits[i];
		if (out.size() >= PER_NODE) continue;
		if (hit.size() < 2 || !num_ok(hit[1])) return Variant();
		const int64_t damage = as_int(hit[1]);
		if (damage < 1) continue;
		if (!rect_ok(hit[0])) return Variant();
		out.append(Array::make(as_rect(hit[0]), damage, (int64_t)0));
	}
	return out;
}

int64_t ShotRows::box_rows(int64_t id, const Array &boxes, Dictionary out) {
	for (int64_t i = 0; i < boxes.size(); ++i) {
		const Array b = boxes[i];
		const Rect2 box = b[0];
		Dictionary row;
		row["xmp"] = mp(box.position.x);
		row["ymp"] = mp(box.position.y);
		row["wmp"] = mp(box.size.x);
		row["hmp"] = mp(box.size.y);
		row["draw"] = false;
		row["damage"] = b[1];
		row["ownertype"] = (int64_t)2;
		row["boundsworld"] = false;
		row["removetype"] = b[2];
		out[BASE + id * PER_NODE + i] = row;
	}
	return boxes.size();
}

void ShotRows::_bind_methods() {
	ClassDB::bind_static_method("ShotRows", D_METHOD("shot_boxes", "info", "held"), &ShotRows::shot_boxes);
	ClassDB::bind_static_method("ShotRows", D_METHOD("touch_boxes", "hits", "feet", "reach"), &ShotRows::touch_boxes);
	ClassDB::bind_static_method("ShotRows", D_METHOD("box_rows", "id", "boxes", "out"), &ShotRows::box_rows);
}
