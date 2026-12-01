#include "run_objects.h"

#include "client_math.h"
#include "rw_rules.h"
#include "world_room_data.h"
#include "zombie_interest.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/string.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

using namespace godot;

namespace run_objects {

const int64_t REASON_INTERNAL = 1; // WorldObject.REASON_INTERNAL

// ServerGlue's event_int / event_float / event_text (server_glue_run_events.cpp)
std::optional<int64_t> event_int(const Variant &value) {
	switch (value.get_type()) {
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::BOOL: return int64_t(value);
		case Variant::STRING:
		case Variant::STRING_NAME: return String(value).to_int();
		default: return std::nullopt;
	}
}

std::optional<double> event_float(const Variant &value) {
	switch (value.get_type()) {
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::BOOL: return double(value);
		case Variant::STRING:
		case Variant::STRING_NAME: return String(value).to_float();
		default: return std::nullopt;
	}
}

std::optional<String> event_text(const Variant &value) {
	switch (value.get_type()) {
		case Variant::STRING:
		case Variant::STRING_NAME:
		case Variant::NODE_PATH: return String(value);
		default: return std::nullopt;
	}
}

// int() of a kernel value (ints after WorldData.ints; others as GDScript's int())
int64_t int_of(const Variant &v, int64_t fallback = 0) {
	return rw::num_ok(v) ? rw::as_int(v) : fallback;
}

Dictionary table(const Dictionary &store, const char *key) {
	if (!store.has(key) || store[key].get_type() != Variant::DICTIONARY) {
		Dictionary made;
		const_cast<Dictionary &>(store)[key] = made;
	}
	return store[key];
}

Dictionary meta_of(const Dictionary &store, int64_t id) {
	Dictionary metas = table(store, "meta");
	if (!metas.has(id)) metas[id] = Dictionary();
	return metas[id];
}

// WorldHost.without_prompt
Dictionary without_prompt(Dictionary values) {
	for (const char *key : { "INTERACT", "interact" }) {
		if (int_of(values.get(key, int64_t(0))) != 0) {
			values = values.duplicate();
			values[key] = int64_t(0);
		}
	}
	return values;
}

// WorldObject.PROPERTY_NAMES' answer for a key (each name's lower case)
String canonical(const Variant &key) {
	return String(key).to_lower();
}

// WorldObject.set_props (_set_props_script's props-level work)
void object_set_props(const Dictionary &store, int64_t id, const Dictionary &values) {
	Dictionary objects = table(store, "objects");
	if (!objects.has(id)) return;
	Dictionary props = objects[id];
	Dictionary meta = meta_of(store, id);
	// its props' revision: a publication may reuse a row built at the same
	// one (run_room.cpp object_rows: the Temple mid's steered zombies)
	meta["rev"] = int_of(meta.get("rev", int64_t(0))) + 1;
	if (values.has("hitpoints")) meta["most_hitpoints"] = std::max<int64_t>(int_of(meta.get("most_hitpoints", int64_t(0))), int_of(values["hitpoints"]));
	bool new_clip = false, vid_changed = false;
	const Array keys = values.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const String k = canonical(keys[i]);
		if (k == "animprops") new_clip = true;
		else if (k == "vid" && String(values[keys[i]]) != String(props.get("vid", ""))) vid_changed = true;
	}
	if (vid_changed && !new_clip && props.has("animprops")) {
		props.erase("animprops");
		meta["anim_ms"] = 0.0;
	}
	for (int64_t i = 0; i < keys.size(); ++i) {
		const String k = canonical(keys[i]);
		Variant v = values[keys[i]];
		if (k == "pose") {
			if (int_of(props.get("pose", int64_t(0))) != int_of(v)) props["prevpose"] = int_of(props.get("pose", int64_t(0)));
		} else if (k == "animprops") {
			meta["anim_ms"] = v.get_type() == Variant::DICTIONARY ? double(int_of(Dictionary(v).get("pos", int64_t(0)))) : 0.0;
		} else if (k == "hitpoints") {
			if (int_of(v) >= 0) meta["hp_known"] = true;
		} else if (k == "move") {
			// the law is the object's own copy, changed as it runs
			if (v.get_type() == Variant::DICTIONARY) {
				v = Dictionary(v).duplicate(true);
				if (zombie_interest::steered(props.get("vid", Variant()))) {
					Array queue = meta.get("law_queue", Array());
					queue.append(v);
					if (queue.size() > 8) queue.pop_front();
					meta["law_queue"] = queue;
					continue;
				}
			}
		}
		props[k] = v;
	}
}

// WorldHost.hp_answer, on the store's metas
Dictionary hp_answer(const Dictionary &store, int64_t id, const Dictionary &values, const String &key) {
	Dictionary meta = meta_of(store, id);
	const int64_t answer = int_of(values[key]);
	const int64_t last = int_of(meta.get("encounter_hp", answer));
	meta["encounter_hp"] = answer;
	meta["hp_answers"] = int_of(meta.get("hp_answers", int64_t(0))) + 1;
	int64_t pending = int_of(meta.get("hp_pending", int64_t(0)));
	if (pending <= 0) return values;
	pending = answer > last ? 0 : std::max<int64_t>(0, pending - (last - answer));
	if (pending == 0) {
		meta.erase("hp_pending");
		return values;
	}
	meta["hp_pending"] = pending;
	Dictionary held = values.duplicate();
	const Dictionary props = Dictionary(table(store, "objects")[id]);
	held[key] = answer - pending > 0 ? answer - pending : (int_of(props.get("hitpoints", int64_t(0))) >= 1 ? std::min<int64_t>(1, answer) : int64_t(0));
	return held;
}

// ---------------------------------------------------------------- motion (W14)

int32_t i32(int64_t v) {
	return int32_t(v); // GDScript's Vector2i components
}

int64_t I(const Dictionary &d, const char *key, int64_t fallback = 0) {
	return int_of(d.get(key, fallback), fallback);
}

const int64_t VEL_MIN = -50000;
const int64_t VEL_MAX = 50000;

int64_t vel_step(int64_t v, int64_t dv, int64_t lo, int64_t hi) {
	const int64_t n = v + dv;
	if (n < lo) return lo;
	return n > hi ? hi : n;
}

int64_t cos16(int64_t a) {
	return client_math::sin16((a + 0x1000) & 0x3fff);
}

// _elliptical (MoveUtil::evaluateElliptical)
void elliptical(const Dictionary &e, int64_t &ox, int64_t &oy) {
	using client_math::cdiv;
	using client_math::sin16;
	const int64_t ra = I(e, "radiusamp");
	const int64_t rb = e.has("radiusbmp") ? I(e, "radiusbmp") : ra;
	const int64_t a = cdiv(I(e, "pos") << 14, std::max<int64_t>(I(e, "period", 1), 1));
	const int64_t x = I(e, "xmp"), y = I(e, "ymp");
	if (!e.has("angle")) {
		ox = i32(x + cdiv(cos16(a) * ra, 0x7fff));
		oy = i32(y + cdiv(sin16(a) * rb, 0x7fff));
		return;
	}
	const int64_t r = cdiv(int_of(e["angle"]) << 14, 360);
	const int64_t ca = cdiv(cos16(r) * ra, 0x7fff), sb = cdiv(sin16(r) * rb, 0x7fff);
	const int64_t sa = cdiv(sin16(r) * ra, 0x7fff), cb = cdiv(cos16(r) * rb, 0x7fff);
	ox = i32(x + cdiv(cos16(a) * ca, 0x7fff) - cdiv(sin16(a) * sb, 0x7fff));
	oy = i32(y + cdiv(cos16(a) * sa, 0x7fff) + cdiv(sin16(a) * cb, 0x7fff));
}

// _sinusoidal (MoveUtil::evaluateSinusoidal)
void sinusoidal(const Dictionary &sd, int64_t &ox, int64_t &oy) {
	using client_math::cdiv;
	using client_math::sin16;
	const int64_t vel = I(sd, "vel"), pos = I(sd, "pos");
	const int64_t period = std::max<int64_t>(I(sd, "period", 1), 1);
	const int64_t along = (vel >> 8) * pos;
	const int64_t phase = vel == 0 ? I(sd, "offset") + cdiv(pos * 360, period) : I(sd, "offset") + cdiv(along * 360, period << 8);
	const int64_t wave_angle = cdiv(phase * 0x4000, 360);
	const int64_t amp = I(sd, "amp"), x = I(sd, "xmp"), y = I(sd, "ymp"), angle = I(sd, "angle");
	if (angle == 0) {
		ox = i32(x + along);
		oy = i32(y + cdiv(sin16(wave_angle) * amp, 0x7fff));
		return;
	}
	const int64_t r = cdiv(angle * 0x4000, 360);
	const int64_t w = cdiv(sin16(wave_angle) * amp, 0x7fff);
	ox = i32(cdiv(cos16(r) * along, 0x7fff) + x - cdiv(sin16(r) * w, 0x7fff));
	oy = i32(y + cdiv(sin16(r) * along, 0x7fff) + cdiv(cos16(r) * w, 0x7fff));
}

// _linear_move (WorldObject::doLinearMove); true at its end, `left` the time over
bool linear_move(Dictionary props, Dictionary linear, int64_t offx, int64_t offy, int64_t &left) {
	using client_math::cdiv;
	using client_math::crem;
	const bool has_dt = linear.has("dt");
	if (has_dt && !linear.has("start")) {
		Dictionary start;
		start["xmp"] = I(props, "xmp") - offx;
		start["ymp"] = I(props, "ymp") - offy;
		linear["start"] = start;
	}
	if (has_dt) {
		const int64_t lin_dt = int_of(linear["dt"]);
		const int64_t pos = I(linear, "pos");
		const int64_t now = pos + left;
		if (now < lin_dt) {
			linear["pos"] = now;
			const Dictionary start = linear["start"];
			const int64_t sx = I(start, "xmp"), sy = I(start, "ymp");
			const int64_t dx = I(linear, "xmp") - sx, dy = I(linear, "ymp") - sy;
			if (lin_dt < 0x100) {
				props["xmp"] = cdiv(dx * now, lin_dt) + sx + offx;
				props["ymp"] = cdiv(now * dy, lin_dt) + offy + sy;
			} else {
				props["xmp"] = cdiv(dx, lin_dt) * now + cdiv(now * crem(dx, lin_dt), lin_dt) + offx + sx;
				props["ymp"] = cdiv(now * crem(dy, lin_dt), lin_dt) + cdiv(dy, lin_dt) * now + offy + sy;
			}
			return false;
		}
	}
	props["xmp"] = offx + I(linear, "xmp");
	props["ymp"] = offy + I(linear, "ymp");
	if (!has_dt) return false;
	left = left + I(linear, "pos") - int_of(linear["dt"]);
	linear["pos"] = int64_t(0);
	linear.erase("start");
	return true;
}

void vel_move(Dictionary props, Dictionary v, int64_t dt) {
	using client_math::cdiv;
	const int64_t xvel = I(v, "xvel");
	if (I(v, "xaccel") == 0) {
		props["xmp"] = (xvel >> 8) * dt + I(props, "xmp");
	} else {
		const int64_t nx = vel_step(xvel, int_of(v["xaccel"]) * dt, I(v, "minxvel", VEL_MIN), I(v, "maxxvel", VEL_MAX));
		props["xmp"] = cdiv(((xvel + nx) >> 8) * dt, 2) + I(props, "xmp");
		v["xvel"] = nx;
	}
	const int64_t yvel = I(v, "yvel");
	if (!v.has("yaccel")) {
		props["ymp"] = (yvel >> 8) * dt + I(props, "ymp");
	} else {
		const int64_t ny = vel_step(yvel, int_of(v["yaccel"]) * dt, I(v, "minyvel", VEL_MIN), I(v, "maxyvel", VEL_MAX));
		props["ymp"] = cdiv(((yvel + ny) >> 8) * dt, 2) + I(props, "ymp");
		v["yvel"] = ny;
	}
}

// _key_object: the live object an ObjKeyMessage names (empty: none)
bool key_props(const Dictionary &objects, const Variant &key, Dictionary &out) {
	if (key.get_type() != Variant::DICTIONARY) return false;
	const int64_t id = int_of(Dictionary(key).get("objid", int64_t(0)));
	if (!objects.has(id)) return false;
	out = objects[id];
	return true;
}

// _add_time (the general law; the read-once laws give the same)
void add_time(const Dictionary &objects, Dictionary props, int64_t dt) {
	using client_math::cdiv;
	const Variant law = props["move"];
	if (law.get_type() != Variant::DICTIONARY) return;
	Dictionary move = law;
	int64_t bx = 0, by = 0;
	Dictionary base_props;
	bool has_base = false;
	if (move.has("relativeto")) {
		if (!key_props(objects, move["relativeto"], base_props)) {
			props.erase("move");
			return;
		}
		has_base = true;
		bx = i32(I(base_props, "xmp"));
		by = i32(I(base_props, "ymp"));
	}
	if (move.has("to")) {
		int64_t left = dt;
		if (move["to"].get_type() == Variant::DICTIONARY && linear_move(props, move["to"], bx, by, left)) props.erase("move");
	} else if (move.has("vel")) {
		if (move["vel"].get_type() == Variant::DICTIONARY) vel_move(props, move["vel"], dt);
	} else if (move.has("waypoint")) {
		int64_t left = dt;
		Dictionary wp = move["waypoint"];
		Array points = wp.get("points", Array());
		while (!points.is_empty()) {
			if (!linear_move(props, points[0], bx, by, left)) return;
			points.append(points.pop_front());
			if (rw::as_bool(wp.get("loop", false))) continue;
			points.pop_back();
		}
		props.erase("move");
	} else if (move.has("elliptical")) {
		Dictionary e = move["elliptical"];
		int64_t step = dt;
		bool ends = false;
		if (e.has("dt")) {
			if (step < int_of(e["dt"])) e["dt"] = int_of(e["dt"]) - step;
			else {
				ends = true;
				step = int_of(e["dt"]);
			}
		}
		const int64_t period = std::max<int64_t>(I(e, "period", 1), 1);
		e["pos"] = (I(e, "pos") + step) % period;
		if (e.has("ravel")) e["radiusamp"] = I(e, "radiusamp") + step * int_of(e["ravel"]);
		if (e.has("rbvel")) e["radiusbmp"] = I(e, "radiusbmp") + step * int_of(e["rbvel"]);
		int64_t x = 0, y = 0;
		elliptical(e, x, y);
		props["xmp"] = bx + x;
		props["ymp"] = by + y;
		if (ends) props.erase("move");
	} else if (move.has("follow")) {
		const int64_t maxd = I(Dictionary(move["follow"]), "maxdist");
		const int64_t dx = (I(props, "xmp") >> 8) - (bx >> 8);
		const int64_t dy = (I(props, "ymp") >> 8) - (by >> 8);
		const int64_t d2 = dx * dx + dy * dy;
		if (d2 > maxd * maxd) {
			const int64_t s = (maxd << 10) / int64_t(std::sqrt(double(d2)));
			props["xmp"] = cdiv(dx * s, 1024) * 256 + bx;
			props["ymp"] = cdiv(dy * s, 1024) * 256 + by;
		}
	} else if (move.has("lerp")) {
		const Dictionary l = move["lerp"];
		Dictionary target;
		if (!key_props(objects, l.get("target", Variant()), target) || !has_base) {
			props.erase("move");
			return;
		}
		int64_t b_x = bx, b_y = by;
		int64_t t_x = i32(I(target, "xmp")), t_y = i32(I(target, "ymp"));
		const bool centre = rw::as_bool(l.get("center", false));
		if (centre) {
			b_x = i32(b_x + I(base_props, "wmp") / 2);
			b_y = i32(b_y + I(base_props, "hmp") / 2);
			t_x = i32(t_x + I(target, "wmp") / 2);
			t_y = i32(t_y + I(target, "hmp") / 2);
		}
		const int64_t pct = I(l, "percentage");
		int64_t x = pct * (t_x - b_x) / 100 + b_x;
		int64_t y = (t_y - b_y) * pct / 100 + b_y;
		if (centre) {
			x -= I(props, "wmp") / 2;
			y -= I(props, "hmp") / 2;
		}
		props["xmp"] = x;
		props["ymp"] = y;
	} else if (move.has("sin")) {
		Dictionary sd = move["sin"];
		sd["pos"] = I(sd, "pos") + dt;
		int64_t x = 0, y = 0;
		sinusoidal(sd, x, y);
		props["xmp"] = bx + x;
		props["ymp"] = by + y;
	}
}

// ---------------------------------------------------------------- terrain (W15)

const int64_t LEDGE_KEY = int64_t(1) << 24;
const int64_t POLYGON_SOLID_KEY = int64_t(1) << 25;
const int64_t POLYGON_LEDGE_KEY = int64_t(1) << 26;
const int64_t REASON_BLOCKED = 5;

// WorldObject.rect_logical: the mp rect as Rect2i, then / 512 in real_t
Rect2 rect_logical(const Dictionary &props) {
	const int32_t x = i32(I(props, "xmp")), y = i32(I(props, "ymp")), w = i32(I(props, "wmp")), h = i32(I(props, "hmp"));
	return Rect2(Vector2(real_t(x), real_t(y)) / real_t(512.0), Vector2(real_t(w), real_t(h)) / real_t(512.0));
}

PackedVector2Array points_of(const Variant &v) {
	if (v.get_type() == Variant::PACKED_VECTOR2_ARRAY) return v;
	PackedVector2Array out;
	if (v.get_type() != Variant::ARRAY) return out;
	const Array list = v;
	for (int64_t i = 0; i < list.size(); ++i)
		out.push_back(list[i].get_type() == Variant::VECTOR2 ? Vector2(list[i]) : Vector2());
	return out;
}

// WorldHost._polygon_overlaps: Geometry2D.intersect_polygons(points, rect) is
// not empty. The polygons are the room's slopes (triangles): clipped by the
// box on Clipper's grid (Godot runs Clipper2 at precision 5: coordinates
// times 10^5, rounded; MEASURED against Geometry2D, a 3e-6 px sliver is no
// overlap there), an overlap is a clipped piece of positive area.
bool polygon_overlaps(const PackedVector2Array &points, const Rect2 &rect) {
	// Clipper's own grid: every coordinate times 10^5, rounded
	const double SCALE = 100000.0;
	auto grid = [&](real_t v) { return std::round(double(v) * SCALE); };
	std::vector<std::pair<double, double>> poly;
	for (int64_t i = 0; i < points.size(); ++i) poly.push_back({ grid(points[i].x), grid(points[i].y) });
	const double edges[4] = { grid(rect.position.x), grid(rect.position.y), grid(rect.get_end().x), grid(rect.get_end().y) };
	for (int side = 0; side < 4 && !poly.empty(); ++side) {
		std::vector<std::pair<double, double>> next;
		auto inside = [&](const std::pair<double, double> &p) {
			switch (side) {
				case 0: return p.first >= edges[0];
				case 1: return p.second >= edges[1];
				case 2: return p.first <= edges[2];
				default: return p.second <= edges[3];
			}
		};
		auto cross = [&](const std::pair<double, double> &a, const std::pair<double, double> &b) {
			double t;
			if (side == 0 || side == 2) {
				const double x = side == 0 ? edges[0] : edges[2];
				t = (x - a.first) / (b.first - a.first);
				return std::pair<double, double>(x, a.second + t * (b.second - a.second));
			}
			const double y = side == 1 ? edges[1] : edges[3];
			t = (y - a.second) / (b.second - a.second);
			return std::pair<double, double>(a.first + t * (b.first - a.first), y);
		};
		for (size_t i = 0; i < poly.size(); ++i) {
			const auto &cur = poly[i];
			const auto &prev = poly[(i + poly.size() - 1) % poly.size()];
			const bool in_cur = inside(cur), in_prev = inside(prev);
			if (in_cur) {
				if (!in_prev) next.push_back(cross(prev, cur));
				next.push_back(cur);
			} else if (in_prev) {
				next.push_back(cross(prev, cur));
			}
		}
		poly.swap(next);
	}
	if (poly.size() < 3) return false;
	double area = 0.0;
	for (size_t i = 0; i < poly.size(); ++i) {
		const auto &a = poly[i];
		const auto &b = poly[(i + 1) % poly.size()];
		area += a.first * b.second - b.first * a.second;
	}
	return std::fabs(area) * 0.5 > 1e-6; // in grid units: a piece Clipper keeps
}

// the bounds _grid_add_polygon files a polygon by (points[0], expanded)
Rect2 bounds_of(const PackedVector2Array &points) {
	Rect2 out(points[0], Vector2());
	for (int64_t i = 0; i < points.size(); ++i) out = out.expand(points[i]);
	return out;
}

// WorldRoomData::shape_polygon's triangles for a sloped terrain object
PackedVector2Array shape_polygon(const Rect2 &r, int64_t shape) {
	return WorldRoomData::shape_polygon(r, shape);
}

double ledge_top(const Dictionary &store, int64_t key) {
	const Dictionary terrain = table(store, "terrain");
	const Array ledges = terrain.get("ledges", Array());
	const Array ledge_polygons = terrain.get("ledge_polygons", Array());
	if (key >= LEDGE_KEY && key < POLYGON_SOLID_KEY) {
		const int64_t j = key - LEDGE_KEY;
		if (j < ledges.size()) return double(Rect2(ledges[j]).position.y);
	} else if (key >= POLYGON_LEDGE_KEY) {
		const int64_t j = key - POLYGON_LEDGE_KEY;
		if (j < ledge_polygons.size()) {
			const PackedVector2Array points = points_of(ledge_polygons[j]);
			if (points.size() >= 3) {
				double top = std::numeric_limits<double>::infinity();
				for (int64_t i = 0; i < points.size(); ++i) top = std::min(top, double(points[i].y));
				return top;
			}
		}
	} else if (key < 0) {
		const Dictionary objects = table(store, "objects");
		const int64_t id = -key - 1;
		if (objects.has(id) && int_of(Dictionary(objects[id]).get("terraintype", int64_t(0))) == 2) return double(rect_logical(objects[id]).position.y);
	}
	return std::numeric_limits<double>::quiet_NaN();
}

// WorldHost's terrain objects for one physics frame: each one's box grown by
// TERRAIN_SLACK, taken at the frame's first query (the exact test reads the
// object as it is then)
struct TerrainFrame {
	bool made = false;
	std::vector<std::pair<int64_t, Rect2>> boxes;
};

Dictionary overlaps(const Dictionary &store, const Rect2 &rect, bool solid_only, TerrainFrame &frame);

} // namespace run_objects

using namespace run_objects;

bool RunObjects::publish_steered(const Dictionary &props, const Dictionary &meta, Dictionary row) {
	if (!meta.has("law_queue") || !zombie_interest::steered(props.get("vid", Variant()))) return false;
	const Array queue = meta["law_queue"];
	const Variant applied = meta.get("law_applied", Variant());
	int64_t first = 0;
	for (int64_t i = queue.size() - 1; i >= 0; --i) {
		if (UtilityFunctions::is_same(queue[i], applied)) {
			first = i + 1;
			break;
		}
	}
	if (first < queue.size()) {
		Dictionary live = props, state = meta;
		for (int64_t i = first; i + 1 < queue.size(); ++i) {
			const Dictionary skipped = queue[i];
			Dictionary end = skipped.get("to", Dictionary());
			if (skipped.has("waypoint")) {
				const Array points = Dictionary(skipped["waypoint"]).get("points", Array());
				if (!points.is_empty()) end = points[points.size() - 1];
			}
			if (!end.is_empty()) {
				live["xmp"] = end.get("xmp", live.get("xmp", int64_t(0)));
				live["ymp"] = end.get("ymp", live.get("ymp", int64_t(0)));
			}
		}
		live["move"] = Dictionary(queue[queue.size() - 1]).duplicate(true);
		state["law_applied"] = queue[queue.size() - 1];
	}
	row["steered"] = true;
	row["law_taken"] = queue;
	row.erase("move");
	return true;
}

Dictionary RunObjects::make_store(bool keep_removed_reasons) {
	Dictionary store;
	store["objects"] = Dictionary();
	store["meta"] = Dictionary();
	store["walk_in_doors"] = Dictionary();
	store["removed_reasons"] = Dictionary();
	store["keep_removed_reasons"] = keep_removed_reasons;
	return store;
}

void RunObjects::begin(Dictionary store, const Array &fight_objects) {
	for (int64_t i = 0; i < fight_objects.size(); ++i) {
		const Dictionary obj = fight_objects[i];
		create(store, int_of(obj.get("id", int64_t(0))), obj.get("props", Dictionary()));
	}
}

Dictionary RunObjects::run_props(const Variant &props) {
	const Variant converted = WorldRoomData::ints(props);
	Dictionary out = converted.get_type() == Variant::DICTIONARY ? Dictionary(converted) : Dictionary();
	out = WorldRoomData::with_defaults(out);
	// full_run.gd _hurting_volume
	if (!out.has("ownertype") && String(out.get("vid", "")) == String() && !bool(out.get("draw", true)) && (int64_t)out.get("damage", (int64_t)0) > 0)
		out["ownertype"] = (int64_t)2;
	return out;
}

Variant RunObjects::create(Dictionary store, int64_t id, const Dictionary &given) {
	Dictionary objects = table(store, "objects");
	if (objects.has(id)) destroy(store, id, REASON_INTERNAL);
	Dictionary props = given;
	if (table(store, "walk_in_doors").has(id)) props = without_prompt(props);
	// WorldObject.setup
	props = WorldRoomData::with_defaults(props.duplicate(true));
	Dictionary meta;
	meta["hp_known"] = props.has("hitpoints") && int_of(props["hitpoints"]) >= 0;
	meta["most_hitpoints"] = int_of(props.get("hitpoints", int64_t(0)));
	// the encounter's own hit points (retail_game._refused)
	if (props.has("hitpoints")) meta["encounter_hp"] = int_of(props["hitpoints"]);
	// made during a physics frame: not stepped until the next (WorldStepper.add)
	if (rw::as_bool(store.get("frame_open", false))) meta["skip_step"] = true;
	table(store, "meta")[id] = meta;
	objects[id] = props;
	return props;
}

void RunObjects::set_props(Dictionary store, int64_t id, const Dictionary &given) {
	if (!table(store, "objects").has(id)) return;
	Dictionary values = given;
	if (table(store, "walk_in_doors").has(id)) values = without_prompt(values);
	// placed by the mission, not by its law
	if (values.has("xmp") || values.has("ymp")) meta_of(store, id)["placed"] = true;
	for (const char *key : { "HITPOINTS", "hitpoints" })
		if (values.has(key)) values = hp_answer(store, id, values, key);
	object_set_props(store, id, values);
}

void RunObjects::set_object_props(Dictionary store, int64_t id, const Dictionary &values) {
	object_set_props(store, id, values);
}

void RunObjects::clear_props(Dictionary store, int64_t id, const Array &fields) {
	if (!table(store, "objects").has(id)) return;
	Dictionary defaults = WorldRoomData::with_defaults(Dictionary());
	Dictionary values;
	for (int64_t i = 0; i < fields.size(); ++i) {
		const String key = fields[i];
		if (key == "hitpoints") {
			meta_of(store, id)["hp_known"] = false;
			values[key] = int64_t(-1);
		} else if (key == "maxhitpoints" || key == "lifetime") {
			values[key] = int64_t(-1);
		} else if (key == "move" || key == "animprops" || key == "drawmods" || key == "interactreaction" || key == "triggerreaction" ||
				key == "interactdescription") {
			values[key] = Dictionary();
		} else if (key == "vid" || key == "displayname") {
			values[key] = String();
		} else {
			values[key] = defaults.get(key, int64_t(0));
		}
	}
	object_set_props(store, id, values);
	// optional messages lose their has-bit
	Dictionary props = table(store, "objects")[id];
	const Array keys = values.keys();
	for (int64_t i = 0; i < keys.size(); ++i)
		if (!defaults.has(keys[i])) props.erase(keys[i]);
}

void RunObjects::move_to_mp(Dictionary store, int64_t id, double xmp, double ymp, int64_t dt_ms) {
	Dictionary objects = table(store, "objects");
	if (!objects.has(id)) return;
	Dictionary props = objects[id];
	Dictionary to;
	to["xmp"] = int64_t(std::round(xmp));
	to["ymp"] = int64_t(std::round(ymp));
	to["dt"] = dt_ms;
	Dictionary move;
	move["to"] = to;
	props["move"] = move;
}

void RunObjects::destroy(Dictionary store, int64_t id, int64_t reason) {
	Dictionary objects = table(store, "objects");
	if (!objects.has(id)) return;
	objects.erase(id);
	table(store, "meta").erase(id);
	if (rw::as_bool(store.get("keep_removed_reasons", false))) table(store, "removed_reasons")[id] = reason;
}

Dictionary RunObjects::apply_events(Dictionary store, const Variant &raw, const Dictionary &local_ids) {
	Dictionary out;
	Array created, changed, touched, destroyed, deferred, effects;
	out["handled"] = false;
	out["created"] = created;
	out["changed"] = changed;
	out["touched"] = touched;
	out["destroyed"] = destroyed;
	out["deferred"] = deferred;
	out["effects"] = effects;
	// a list with an entry that is no Dictionary is the script's loop's
	if (raw.get_type() != Variant::ARRAY) return out;
	const Array events = raw;
	for (int64_t i = 0; i < events.size(); ++i)
		if (events[i].get_type() != Variant::DICTIONARY) return out;
	out["handled"] = true;
	for (int64_t i = 0; i < events.size(); ++i) {
		const Dictionary event = events[i];
		const auto id = event_int(event.get("id", event.get("objid", int64_t(0))));
		if (!id) {
			deferred.append(event);
			continue;
		}
		if (local_ids.has(*id)) continue;
		const auto kind = event_text(event.get("kind", ""));
		if (!kind) {
			deferred.append(event);
			continue;
		}
		const Dictionary objects = table(store, "objects");
		bool ok = true;
		if (*kind == "create") {
			if (!event.has("props")) ok = false;
			else {
				create(store, *id, run_props(event["props"]));
				created.append(*id);
				touched.append(*id);
			}
		} else if (*kind == "destroy") {
			const auto reason = event_int(event.get("reason", int64_t(1)));
			if (!reason) ok = false;
			else {
				Array fell;
				fell.append(*id);
				fell.append(objects.has(*id) ? Variant(Dictionary(objects[*id]).duplicate(true)) : Variant());
				fell.append(*reason); // [id, props, reason]
				destroyed.append(fell);
				destroy(store, *id, *reason);
			}
		} else if (*kind == "clear_props") {
			if (objects.has(*id)) {
				const Variant fields = event.get("fields", Array());
				if (fields.get_type() != Variant::ARRAY) ok = false;
				else clear_props(store, *id, fields);
			}
		} else if (*kind == "props") {
			const Variant values = event.get("values", Variant());
			if (values.get_type() != Variant::DICTIONARY) ok = false;
			else {
				set_props(store, *id, WorldRoomData::ints(values));
				changed.append(*id);
				touched.append(*id);
			}
		} else if (*kind == "move") {
			if (objects.has(*id)) {
				Variant raw_x = event.get("x", Variant());
				Variant raw_y = event.get("y", Variant());
				const Dictionary props = objects[*id];
				if (raw_x.get_type() == Variant::NIL) raw_x = props.get("xmp", int64_t(0));
				if (raw_y.get_type() == Variant::NIL) raw_y = props.get("ymp", int64_t(0));
				const auto x = event_float(raw_x), y = event_float(raw_y);
				const auto duration = event_int(event.get("dt", int64_t(50)));
				if (!x || !y || !duration) ok = false;
				else move_to_mp(store, *id, *x, *y, *duration);
			}
		} else if (*kind == "playsound") {
			ok = bool(event_text(event.get("soundname", "")));
			if (ok) effects.append(event);
		} else if (*kind == "screenshake") {
			ok = event_int(event.get("magnitude", int64_t(0))) && event_int(event.get("duration", int64_t(0)));
			if (ok) effects.append(event);
		} else if (*kind == "screenflash") {
			ok = event_int(event.get("start", int64_t(0))) && event_int(event.get("hold", int64_t(0))) && event_int(event.get("end", int64_t(0))) &&
					event_int(event.get("color", int64_t(0xffffffff)));
			if (ok) effects.append(event);
		} else if (*kind == "worldtitle") {
			ok = event_text(event.get("text", event.get("title", ""))) && event_float(event.get("x", 50.0)) && event_float(event.get("y", 20.0));
			if (ok) effects.append(event);
		} else if (*kind == "announcement") {
			ok = bool(event_text(event.get("text", "")));
			if (ok) effects.append(event);
		} else if (*kind == "npc_say") {
			ok = event_text(event.get("speaker", "")) && event_text(event.get("text", ""));
			if (ok) effects.append(event);
		} else if (*kind == "damage") {
			ok = bool(event_int(event.get("val", int64_t(0))));
			if (ok) effects.append(event);
		}
		// createloot and anything else: nothing (MissionDrops and MissionChest award)
		if (!ok) deferred.append(event);
	}
	return out;
}

Dictionary RunObjects::apply_snapshot(Dictionary store, const Variant &raw, const Dictionary &local_ids, bool cathedral, const Dictionary &replaced,
		const Dictionary &static_ids) {
	Dictionary out;
	Array touched;
	out["handled"] = false;
	out["touched"] = touched;
	if (raw.get_type() != Variant::ARRAY) return out;
	const Array rows = raw;
	// the rows' shape first: a bad row leaves it all to the script
	std::vector<std::pair<int64_t, Dictionary>> snapshots;
	for (int64_t i = 0; i < rows.size(); ++i) {
		if (rows[i].get_type() != Variant::ARRAY) return out;
		const Array row = rows[i];
		if (row.size() < 2 || row[1].get_type() != Variant::DICTIONARY) return out;
		const Variant raw_id = row[0];
		int64_t id = 0;
		switch (raw_id.get_type()) {
			case Variant::STRING:
			case Variant::STRING_NAME: id = String(raw_id).to_int(); break;
			case Variant::INT:
			case Variant::FLOAT:
			case Variant::BOOL: id = int64_t(raw_id); break;
			default: return out;
		}
		snapshots.emplace_back(id, Dictionary(row[1]));
	}
	out["handled"] = true;
	Dictionary present;
	for (const auto &snapshot : snapshots) {
		const int64_t id = snapshot.first;
		present[id] = true;
		if (local_ids.has(id)) continue;
		const Dictionary objects = table(store, "objects");
		if (objects.has(id)) {
			if (replaced.has(id)) continue;
			Dictionary values = cathedral ? run_props(snapshot.second) : Dictionary(WorldRoomData::ints(snapshot.second));
			if (cathedral) {
				const Array keys = Dictionary(objects[id]).keys();
				Array missing;
				for (int64_t k = 0; k < keys.size(); ++k)
					if (!values.has(keys[k])) missing.append(keys[k]);
				clear_props(store, id, missing);
			}
			// a walk-in door may carry a trigger, but no prompt
			if (table(store, "walk_in_doors").has(id)) values = without_prompt(values);
			object_set_props(store, id, values);
		} else if (!rw::as_bool(static_ids.get(id, false))) {
			create(store, id, run_props(snapshot.second));
		}
	}
	const Array existing = table(store, "objects").keys();
	for (int64_t i = 0; i < existing.size(); ++i) {
		const int64_t id = existing[i];
		if (!present.has(id)) destroy(store, id, REASON_INTERNAL);
		else touched.append(id);
	}
	return out;
}

Dictionary RunObjects::step(Dictionary store, double dt_ms) {
	Dictionary out;
	Array expired, blocked;
	out["expired"] = expired;
	out["blocked"] = blocked;
	Dictionary objects = table(store, "objects");
	run_objects::TerrainFrame frame; // this step's terrain object boxes, at its first query
	store["frame_open"] = false;
	const Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const int64_t id = ids[i];
		if (!objects.has(id)) continue;
		Dictionary props = objects[id];
		Dictionary meta = meta_of(store, id);
		// WorldStepper: an object added in this physics frame steps from the next
		if (meta.has("skip_step")) {
			meta.erase("skip_step");
			continue;
		}
		// the lifetime: whole milliseconds, the fraction carried
		if (props.has("lifetime") && int_of(props["lifetime"]) > 0) {
			double carry = double(meta.get("life_carry", 0.0)) + dt_ms;
			const int64_t whole = int64_t(carry);
			carry -= double(whole);
			meta["life_carry"] = carry;
			const int64_t left = int_of(props["lifetime"]);
			if (left <= whole) {
				props["lifetime"] = int64_t(0);
				expired.append(id);
				destroy(store, id, 6); // REASON_LIFETIME
				continue;
			}
			props["lifetime"] = left - whole;
		}
		const double bottom_before = (double(I(props, "ymp")) + double(I(props, "hmp"))) / 512.0;
		// _advance_motion: the client steps whole milliseconds
		double ms_carry = double(meta.get("ms_carry", 0.0)) + dt_ms;
		const int64_t dt = int64_t(ms_carry);
		ms_carry -= double(dt);
		meta["ms_carry"] = ms_carry;
		if (dt > 0 && props.has("move")) add_time(objects, props, dt);
		// _advance_anim
		if (props.has("animprops") && props["animprops"].get_type() == Variant::DICTIONARY) {
			const Dictionary ap = props["animprops"];
			double anim = double(meta.get("anim_ms", 0.0)) + dt_ms;
			const double length = double(int_of(ap.get("time", int64_t(1)), 1));
			if (anim >= length) {
				if (rw::as_bool(ap.get("loop", false))) anim = std::fmod(anim, length);
				else props.erase("animprops");
			}
			meta["anim_ms"] = anim;
		}
		// _check_blocked: into terrain it was not in already (a one-way
		// platform only from above)
		const int64_t block = I(props, "blocktype");
		if (block == 3 || block == 4) {
			const Dictionary now = overlaps(store, rect_logical(props), block == 4, frame);
			const Dictionary before = meta.get("overlaps", Dictionary());
			const Array keys = now.keys();
			bool removed = false;
			for (int64_t k = 0; k < keys.size(); ++k) {
				if (before.has(keys[k])) continue;
				const double top = ledge_top(store, keys[k]);
				if (!std::isnan(top) && bottom_before > top + 0.5) continue;
				blocked.append(id);
				destroy(store, id, REASON_BLOCKED);
				removed = true;
				break;
			}
			if (!removed) meta["overlaps"] = now;
		}
	}
	return out;
}

void RunObjects::set_terrain(Dictionary store, const Array &solids, const Array &ledges, const Array &solid_polygons, const Array &ledge_polygons) {
	Dictionary terrain;
	terrain["solids"] = solids;
	terrain["ledges"] = ledges;
	terrain["solid_polygons"] = solid_polygons;
	terrain["ledge_polygons"] = ledge_polygons;
	store["terrain"] = terrain;
}

Dictionary RunObjects::terrain_overlaps(const Dictionary &store, const Rect2 &rect, bool solid_only) {
	TerrainFrame frame;
	return overlaps(store, rect, solid_only, frame);
}

Dictionary run_objects::overlaps(const Dictionary &store, const Rect2 &rect, bool solid_only, TerrainFrame &frame) {
	Dictionary out;
	if (!store.has("terrain")) return out; // a WorldHost without a world room
	const Dictionary terrain = store["terrain"];
	const Array solids = terrain.get("solids", Array()), ledges = terrain.get("ledges", Array());
	const Array solid_polygons = terrain.get("solid_polygons", Array()), ledge_polygons = terrain.get("ledge_polygons", Array());
	for (int64_t i = 0; i < solids.size(); ++i)
		if (Rect2(solids[i]).intersects(rect)) out[i] = true;
	if (!solid_only)
		for (int64_t j = 0; j < ledges.size(); ++j)
			if (Rect2(ledges[j]).intersects(rect)) out[LEDGE_KEY + j] = true;
	for (int pass = 0; pass < 2; ++pass) {
		if (pass == 1 && solid_only) break;
		const Array &list = pass == 0 ? solid_polygons : ledge_polygons;
		const int64_t base = pass == 0 ? POLYGON_SOLID_KEY : POLYGON_LEDGE_KEY;
		for (int64_t i = 0; i < list.size(); ++i) {
			const PackedVector2Array points = points_of(list[i]);
			if (points.size() < 3) continue;
			if (bounds_of(points).intersects(rect) && polygon_overlaps(points, rect)) out[base + i] = true;
		}
	}
	// the room's terrain objects (a lift, a moving wall)
	const Dictionary objects = table(store, "objects");
	if (!frame.made) {
		frame.made = true;
		const Array ids = objects.keys();
		for (int64_t i = 0; i < ids.size(); ++i) {
			const Dictionary props = objects[ids[i]];
			const int64_t t = int_of(props.get("terraintype", int64_t(0)));
			if (t == 1 || t == 2) frame.boxes.push_back({ int64_t(ids[i]), rect_logical(props).grow(32.0) });
		}
	}
	for (const auto &entry : frame.boxes) {
		if (!entry.second.intersects(rect) || !objects.has(entry.first)) continue;
		const Dictionary props = objects[entry.first];
		const int64_t t = int_of(props.get("terraintype", int64_t(0)));
		if (!(t == 1 || (t == 2 && !solid_only))) continue;
		const Rect2 r = rect_logical(props);
		if (!r.intersects(rect)) continue;
		const int64_t shape = int_of(props.get("shapetype", int64_t(0)));
		if (shape >= 1 && shape <= 4 && !polygon_overlaps(shape_polygon(r, shape), rect)) continue;
		out[-(entry.first + 1)] = true;
	}
	return out;
}

namespace run_objects {

// world_object.gd (snap58) _swept_through: box `before` moved in a straight
// line to `box`; does it pass through `r`? (its centre's path against `r`
// grown by half the box, slab by slab)
bool swept_through(const Variant &before_v, const Rect2 &box, const Rect2 &r) {
	if (before_v.get_type() != Variant::RECT2) return false;
	const Rect2 before = before_v;
	if (before.size != box.size) return false;
	const Vector2 a = before.get_center();
	const Vector2 d = box.get_center() - a;
	if (std::max(std::fabs(double(d.x)), std::fabs(double(d.y))) > 600.0) return false;
	const Vector2 half = box.size * 0.5;
	const Vector2 low = r.position - half;
	const Vector2 high = r.get_end() + half;
	double t0 = 0.0, t1 = 1.0;
	for (int i = 0; i < 2; ++i) {
		const double di = i == 0 ? d.x : d.y, ai = i == 0 ? a.x : a.y;
		const double lo = i == 0 ? low.x : low.y, hi = i == 0 ? high.x : high.y;
		if (std::fabs(di) < 0.00001) { // is_zero_approx
			if (!(lo < ai && ai < hi)) return false;
			continue;
		}
		const double u = (lo - ai) / di, v = (hi - ai) / di;
		t0 = std::max(t0, std::min(u, v));
		t1 = std::min(t1, std::max(u, v));
		if (t0 >= t1) return false;
	}
	return true;
}

} // namespace run_objects

Array RunObjects::check_triggers(Dictionary store, const Array &players, bool sweep) {
	Array out;
	const Dictionary objects = table(store, "objects");
	const Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const int64_t id = ids[i];
		const Dictionary props = objects[id];
		if (int_of(props.get("trigger", int64_t(0))) == 0) continue;
		Dictionary meta = meta_of(store, id);
		if (!meta.has("triggered")) meta["triggered"] = Dictionary();
		if (!meta.has("trigger_seen")) meta["trigger_seen"] = Dictionary();
		Dictionary triggered = meta["triggered"];
		Dictionary seen = meta["trigger_seen"];
		const Rect2 r = rect_logical(props);
		for (int64_t p = 0; p < players.size(); ++p) {
			if (players[p].get_type() != Variant::ARRAY) continue;
			const Array player = players[p];
			if (player.size() < 2 || player[1].get_type() != Variant::RECT2) continue;
			const Variant key = player[0];
			const Rect2 box = player[1];
			bool inside = box.intersects(r);
			if (sweep) {
				inside = inside || swept_through(seen.get(key, Variant()), box, r);
				seen[key] = box;
			}
			if (inside && !triggered.has(key)) {
				triggered[key] = true;
				Array hit;
				hit.append(id);
				hit.append(key);
				out.append(hit);
			} else if (!inside) {
				triggered.erase(key);
			}
		}
	}
	return out;
}

Dictionary RunObjects::dynamic_ids(const Dictionary &store) {
	Dictionary out;
	const Array ids = table(store, "objects").keys();
	for (int64_t i = 0; i < ids.size(); ++i) out[ids[i]] = true;
	return out;
}

Dictionary RunObjects::published(const Dictionary &store) {
	Dictionary out;
	const Dictionary objects = table(store, "objects");
	const Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		Dictionary row = Dictionary(objects[ids[i]]).duplicate(true);
		// the client destroys a boundsworld object outside the world bounds:
		// the encounter owns its damageable enemies' lifetime
		if (row.has("hitpoints") && int_of(row.get("ownertype", int64_t(0))) != 1) row["boundsworld"] = false;
		// Godot-only prompt text (no such field in the native schema)
		row.erase("interactlabel");
		out[ids[i]] = row;
	}
	return out;
}

void RunObjects::begin_frame(Dictionary store) {
	store["frame_open"] = true;
}

void RunObjects::_bind_methods() {
	ClassDB::bind_static_method("RunObjects", D_METHOD("begin_frame", "store"), &RunObjects::begin_frame);
	ClassDB::bind_static_method("RunObjects", D_METHOD("set_object_props", "store", "id", "values"), &RunObjects::set_object_props);
	ClassDB::bind_static_method("RunObjects", D_METHOD("make_store", "keep_removed_reasons"), &RunObjects::make_store);
	ClassDB::bind_static_method("RunObjects", D_METHOD("begin", "store", "fight_objects"), &RunObjects::begin);
	ClassDB::bind_static_method("RunObjects", D_METHOD("run_props", "props"), &RunObjects::run_props);
	ClassDB::bind_static_method("RunObjects", D_METHOD("create", "store", "id", "props"), &RunObjects::create);
	ClassDB::bind_static_method("RunObjects", D_METHOD("set_props", "store", "id", "values"), &RunObjects::set_props);
	ClassDB::bind_static_method("RunObjects", D_METHOD("clear_props", "store", "id", "fields"), &RunObjects::clear_props);
	ClassDB::bind_static_method("RunObjects", D_METHOD("move_to_mp", "store", "id", "xmp", "ymp", "dt_ms"), &RunObjects::move_to_mp);
	ClassDB::bind_static_method("RunObjects", D_METHOD("destroy", "store", "id", "reason"), &RunObjects::destroy);
	ClassDB::bind_static_method("RunObjects", D_METHOD("apply_events", "store", "events", "local_ids"), &RunObjects::apply_events);
	ClassDB::bind_static_method("RunObjects", D_METHOD("apply_snapshot", "store", "rows", "local_ids", "cathedral", "replaced", "static_ids"),
			&RunObjects::apply_snapshot);
	ClassDB::bind_static_method("RunObjects", D_METHOD("step", "store", "dt_ms"), &RunObjects::step);
	ClassDB::bind_static_method("RunObjects", D_METHOD("set_terrain", "store", "solids", "ledges", "solid_polygons", "ledge_polygons"), &RunObjects::set_terrain);
	ClassDB::bind_static_method("RunObjects", D_METHOD("terrain_overlaps", "store", "rect", "solid_only"), &RunObjects::terrain_overlaps);
	ClassDB::bind_static_method("RunObjects", D_METHOD("check_triggers", "store", "players", "sweep"), &RunObjects::check_triggers);
	ClassDB::bind_static_method("RunObjects", D_METHOD("dynamic_ids", "store"), &RunObjects::dynamic_ids);
	ClassDB::bind_static_method("RunObjects", D_METHOD("published", "store"), &RunObjects::published);
}
