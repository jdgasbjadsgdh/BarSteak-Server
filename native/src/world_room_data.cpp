#include "world_room_data.h"

#include <godot_cpp/core/class_db.hpp>

#include <cmath>

using namespace godot;

namespace {

constexpr double MP = 512.0; // WorldRoom.MP, native mPixels per logical pixel.

// The script accepts StringName through String. An unsupported type needs
// the reference path so Godot reports the same error and partial effects.
bool read_int(const Variant &value, int64_t &out) {
	switch (value.get_type()) {
		case Variant::STRING:
		case Variant::STRING_NAME:
			out = String(value).to_int();
			return true;
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::BOOL:
			out = int64_t(value);
			return true;
		default:
			return false;
	}
}

bool string_like(const Variant &value) {
	return value.get_type() == Variant::STRING || value.get_type() == Variant::STRING_NAME ||
			value.get_type() == Variant::NODE_PATH;
}

bool rect_from_props(const Dictionary &props, Rect2 &rect) {
	int64_t x, y, w, h;
	if (!read_int(props.get("xmp", 0), x) || !read_int(props.get("ymp", 0), y) ||
			!read_int(props.get("wmp", 0), w) || !read_int(props.get("hmp", 0), h)) return false;
	rect = Rect2(double(x) / MP, double(y) / MP, double(w) / MP, double(h) / MP);
	return true;
}

Dictionary object_row(int64_t id, const Dictionary &props) {
	Dictionary row;
	row["id"] = id;
	row["props"] = WorldRoomData::with_defaults(WorldRoomData::ints(props));
	return row;
}

Variant static_terrain(const Dictionary &props, bool dynamic, const Callable &is_tiles) {
	if (dynamic) return false;
	int64_t terrain;
	if (!read_int(props.get("terraintype", 0), terrain)) return Variant();
	if (terrain != 1 && terrain != 2) return false;
	// Hurting terrain, such as the Vanquished's lava, belongs to the fight.
	int64_t damage;
	if (!read_int(props.get("damage", 0), damage)) return Variant();
	if (damage > 0) return false;
	if (!read_int(props.get("hitboxdamage", 0), damage)) return Variant();
	if (damage > 0) return false;
	const Variant vid = props.get("vid", "");
	if (!string_like(vid)) return Variant();
	if (String(vid).is_empty() || !bool(props.get("draw", true))) return true;
	return is_tiles.call(String(vid));
}

} // namespace

Variant WorldRoomData::ints(const Variant &value) {
	switch (value.get_type()) {
		case Variant::DICTIONARY: {
			const Dictionary source = value;
			const Array keys = source.keys();
			Dictionary out;
			for (int64_t i = 0; i < keys.size(); ++i) out[keys[i]] = ints(source[keys[i]]);
			return out;
		}
		case Variant::ARRAY: {
			const Array source = value;
			Array out;
			out.resize(source.size());
			for (int64_t i = 0; i < source.size(); ++i) out[i] = ints(source[i]);
			return out;
		}
		case Variant::FLOAT: {
			const double number = value;
			if (std::isfinite(number) && number == std::floor(number) && std::fabs(number) < 9.0e15) return int64_t(number);
			return value;
		}
		default:
			return value;
	}
}

Dictionary WorldRoomData::with_defaults(Dictionary props) {
	// DECOMPILED Properties::SharedCtor, in WorldData.CLIENT_DEFAULTS order.
	// Hit points and lifetime must stay absent if the server did not send them.
	for (const char *key : {"draw", "decorate", "boundsworld", "knockback"}) {
		if (!props.has(key)) props[key] = true;
	}
	if (!props.has("removetype")) props["removetype"] = int64_t(1);
	if (!props.has("pose")) props["pose"] = int64_t(1);
	if (!props.has("isinternal")) props["isinternal"] = false;
	return props;
}

Variant WorldRoomData::object_rows(const Variant &objects) {
	if (objects.get_type() != Variant::ARRAY) return Variant();
	const Array rows = objects;
	Array out;
	for (int64_t i = 0; i < rows.size(); ++i) {
		if (rows[i].get_type() != Variant::ARRAY) return Variant();
		const Array pair = rows[i];
		int64_t id;
		if (pair.size() < 2 || !read_int(pair[0], id) || pair[1].get_type() != Variant::DICTIONARY) return Variant();
		out.push_back(object_row(id, pair[1]));
	}
	return out;
}

Variant WorldRoomData::template_rows(const Dictionary &templates) {
	const Array keys = templates.keys();
	Array ids;
	for (int64_t i = 0; i < keys.size(); ++i) {
		int64_t id;
		if (!read_int(keys[i], id)) return Variant();
		ids.push_back(id);
	}
	ids.sort();
	Array out;
	for (int64_t i = 0; i < ids.size(); ++i) {
		const int64_t id = ids[i];
		const Variant props = templates.get(String::num_int64(id), Variant());
		if (props.get_type() != Variant::DICTIONARY) return Variant();
		out.push_back(object_row(id, props));
	}
	return out;
}

Variant WorldRoomData::partition(const Array &objects, const Variant &spawn_id, const Dictionary &spawn,
		const Dictionary &dynamic_ids, const Array &extra_dynamic, const Callable &is_tiles) {
	Dictionary dynamic = dynamic_ids.duplicate();
	for (int64_t i = 0; i < extra_dynamic.size(); ++i) {
		int64_t id;
		if (!read_int(extra_dynamic[i], id)) return Variant();
		dynamic[id] = true;
	}
	int64_t explicit_spawn;
	if (!read_int(spawn_id, explicit_spawn)) return Variant();
	Dictionary spawn_props = spawn;
	Array solid_rects, ledge_rects, solid_polygons, ledge_polygons, fight_objects;
	for (int64_t i = 0; i < objects.size(); ++i) {
		if (objects[i].get_type() != Variant::DICTIONARY) return Variant();
		const Dictionary row = objects[i];
		const Variant raw = row.get("props", Variant());
		int64_t id;
		if (raw.get_type() != Variant::DICTIONARY || !read_int(row.get("id", Variant()), id)) return Variant();
		const Dictionary props = raw;
		if (id == explicit_spawn || (bool(props.get("spawn", false)) && spawn_props.is_empty())) spawn_props = props;
		const Variant ground = static_terrain(props, dynamic.has(id), is_tiles);
		if (ground.get_type() != Variant::BOOL) return Variant();
		if (!bool(ground)) {
			if (id == explicit_spawn) {
				// Drawn spawns, such as Strands entrance doors, remain fight objects.
				const Variant vid = props.get("vid", "");
				if (!string_like(vid)) return Variant();
				if (String(vid).is_empty() || !bool(props.get("draw", true))) continue;
			}
			fight_objects.push_back(row);
			continue;
		}
		Rect2 rect;
		if (!rect_from_props(props, rect)) return Variant();
		if (rect.size.x <= 0.0 || rect.size.y <= 0.0) continue;
		int64_t terrain, shape;
		if (!read_int(props.get("terraintype", 0), terrain) || !read_int(props.get("shapetype", 0), shape)) return Variant();
		const bool ledge = terrain == 2;
		if (shape == 0) (ledge ? ledge_rects : solid_rects).push_back(rect);
		else (ledge ? ledge_polygons : solid_polygons).push_back(Array(shape_polygon(rect, shape)));
	}
	Dictionary out;
	out["spawn"] = spawn_props;
	out["dynamic"] = dynamic;
	out["solid_rects"] = solid_rects;
	out["ledge_rects"] = ledge_rects;
	out["solid_polygons"] = solid_polygons;
	out["ledge_polygons"] = ledge_polygons;
	out["fight_objects"] = fight_objects;
	return out;
}

Variant WorldRoomData::player_bounds(const Array &objects, const Rect2 &fallback) {
	Rect2 out;
	bool have_bounds = false;
	for (int64_t i = 0; i < objects.size(); ++i) {
		if (objects[i].get_type() != Variant::DICTIONARY) return Variant();
		const Variant raw = Dictionary(objects[i]).get("props", Variant());
		if (raw.get_type() != Variant::DICTIONARY) return Variant();
		const Dictionary props = raw;
		int64_t terrain;
		if (!read_int(props.get("terraintype", 0), terrain)) return Variant();
		if (terrain == 0 || !bool(props.get("draw", true)) || !bool(props.get("boundsworld", true))) continue;
		Rect2 rect;
		if (!rect_from_props(props, rect)) return Variant();
		out = have_bounds ? out.merge(rect) : rect;
		have_bounds = true;
	}
	return have_bounds ? out : fallback;
}

PackedVector2Array WorldRoomData::shape_polygon(const Rect2 &rect, int64_t shape) {
	// ShapeType RECT=0, LR_TRI=1, LL_TRI=2, UL_TRI=3, UR_TRI=4. The corner
	// order is INFERRED from the public shape names, as in WorldRoom.
	const Vector2 a = rect.position, c = rect.get_end();
	const Vector2 b(c.x, a.y), d(a.x, c.y);
	PackedVector2Array out;
	if (shape != 1) out.push_back(a);
	if (shape != 2) out.push_back(b);
	if (shape != 3) out.push_back(c);
	if (shape != 4) out.push_back(d);
	return out;
}

void WorldRoomData::_bind_methods() {
	ClassDB::bind_static_method("WorldRoomData", D_METHOD("with_defaults", "props"), &WorldRoomData::with_defaults);
	ClassDB::bind_static_method("WorldRoomData", D_METHOD("object_rows", "objects"), &WorldRoomData::object_rows);
	ClassDB::bind_static_method("WorldRoomData", D_METHOD("template_rows", "templates"), &WorldRoomData::template_rows);
	ClassDB::bind_static_method("WorldRoomData", D_METHOD("partition", "objects", "spawn_id", "spawn", "dynamic_ids", "extra_dynamic", "is_tiles"),
			&WorldRoomData::partition);
	ClassDB::bind_static_method("WorldRoomData", D_METHOD("player_bounds", "objects", "fallback"), &WorldRoomData::player_bounds);
	ClassDB::bind_static_method("WorldRoomData", D_METHOD("shape_polygon", "rect", "shape"), &WorldRoomData::shape_polygon);
}
