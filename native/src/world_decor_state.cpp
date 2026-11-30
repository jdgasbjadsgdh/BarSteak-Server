#include "world_decor_state.h"

#include "rw_rules.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2i.hpp>

using namespace godot;

Variant WorldDecorState::bounds(const Array &objects) {
	Rect2i world, player;
	bool have_world = false, have_player = false;
	for (int64_t i = 0; i < objects.size(); ++i) {
		// var p: Dictionary = obj["props"]
		const Variant obj = objects[i];
		if (obj.get_type() != Variant::DICTIONARY) return Variant();
		const Dictionary o = obj;
		if (!o.has("props") || o["props"].get_type() != Variant::DICTIONARY) return Variant();
		const Dictionary p = o["props"];
		const Variant terrain = p.get("terraintype", int64_t(0));
		if (!rw::num_ok(terrain)) return Variant();
		if (rw::as_int(terrain) == 0) continue;
		const Variant draw = p.get("draw", true);
		if (!rw::bool_ok(draw)) return Variant();
		if (!rw::as_bool(draw)) continue;
		int64_t v[4];
		const char *names[4] = { "xmp", "ymp", "wmp", "hmp" };
		for (int k = 0; k < 4; ++k) {
			const Variant value = p.get(names[k], int64_t(0));
			if (!rw::num_ok(value)) return Variant();
			v[k] = rw::as_int(value) >> 8;
		}
		const Rect2i r = Rect2i(int32_t(v[0]), int32_t(v[1]), int32_t(v[2]), int32_t(v[3]));
		world = have_world ? world.merge(r) : r;
		have_world = true;
		const Variant flagged = p.get("boundsworld", true);
		if (!rw::bool_ok(flagged)) return Variant();
		if (rw::as_bool(flagged)) {
			player = have_player ? player.merge(r) : r;
			have_player = true;
		}
	}
	Array out;
	out.append(world);
	out.append(player);
	out.append(have_world);
	out.append(have_player);
	return out;
}

void WorldDecorState::_bind_methods() {
	ClassDB::bind_static_method("WorldDecorState", D_METHOD("bounds", "objects"), &WorldDecorState::bounds);
}
