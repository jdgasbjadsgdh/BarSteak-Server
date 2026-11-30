#include "ma_hulk_pack.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/core/class_db.hpp>

#include <cmath>

using namespace godot;

// HulkMidMission.Pack's statics and rolled_objects, statement for statement.

namespace {

inline int64_t roundi(double x) { return (int64_t)std::round(x); }
inline int64_t posmod(int64_t x, int64_t y) {
	int64_t value = x % y;
	if ((value < 0 && y > 0) || (value > 0 && y < 0)) value += y;
	return value;
}
inline Array arr(std::initializer_list<Variant> values) {
	Array a;
	for (const Variant &v : values) a.push_back(v);
	return a;
}

// Pack.BODY_GEOMETRY
struct Geometry {
	const char *vid;
	double size[2], offset[2], rp[2];
	int64_t angle;
	bool flip_y;
};
const Geometry GEOMETRY[] = {
	{ "hulk.vconduit", { 96, 62 }, { -49, 5 }, { 0, -17 }, 270, false },
	{ "hulk.lconduit", { 96, 96 }, { 70, 11 }, { 0, 0 }, 270, true },
	{ "hulk.vtconduitleft", { 96, 96 }, { -56, 10 }, { 0, 0 }, 270, false },
	{ "hulk.vtconduitright", { 96, 96 }, { 57, -85 }, { 0, 0 }, 90, false },
};

} // namespace

void HulkPack::_bind_methods() {
	ClassDB::bind_static_method("HulkPack", D_METHOD("trap_visual", "directions", "side"), &HulkPack::trap_visual);
	ClassDB::bind_static_method("HulkPack", D_METHOD("quarter_turn", "point", "angle"), &HulkPack::quarter_turn);
	ClassDB::bind_static_method("HulkPack", D_METHOD("body_bounds", "props"), &HulkPack::body_bounds);
	ClassDB::bind_static_method("HulkPack", D_METHOD("seat_side", "props", "slot", "overlap_px"), &HulkPack::seat_side);
	ClassDB::bind_static_method("HulkPack", D_METHOD("rolled_objects", "scene", "templates", "entities", "seed_value"),
			&HulkPack::rolled_objects);
}

Array HulkPack::trap_visual(const Array &directions, const Variant &side) {
	Dictionary ports;
	for (int64_t i = 0; i < directions.size(); i++) ports[(int64_t)directions[i]] = true;
	if (ports.size() == 3) {
		return arr({ String(ports.has(0) ? "hulk.vtconduitleft" : "hulk.vtconduitright"), (int64_t)0, false });
	}
	if (ports.size() == 1) {
		if (side == Variant("left") || side == Variant("right")) return arr({ String("hulk.vconduit"), (int64_t)0, false });
		return arr({ String(ports.has(270) ? "hulk.terminalup" : "hulk.terminaldown"), (int64_t)0, false });
	}
	Array key = ports.keys();
	key.sort();
	int64_t k0 = key[0], k1 = key[1];
	int64_t rotation = 0;
	if (k0 == 0 && k1 == 270) rotation = 0;
	else if (k0 == 0 && k1 == 90) rotation = 90;
	else if (k0 == 180 && k1 == 270) rotation = 270;
	else if (k0 == 90 && k1 == 180) rotation = 180;
	return arr({ String("hulk.lconduit"), rotation, true });
}

Array HulkPack::quarter_turn(const Array &point, int64_t angle) {
	double x = point[0];
	double y = point[1];
	switch (posmod(angle, 360) / 90) {
		case 1:
			return arr({ -y, x });
		case 2:
			return arr({ -x, -y });
		case 3:
			return arr({ y, -x });
		default:
			return arr({ x, y });
	}
}

Array HulkPack::body_bounds(const Dictionary &props) {
	String vid = props["vid"];
	const Geometry *g = nullptr;
	for (const Geometry &geo : GEOMETRY) {
		if (vid == geo.vid) g = &geo;
	}
	ERR_FAIL_NULL_V(g, Array());
	double w = g->size[0];
	double h = g->size[1];
	double rx = g->rp[0];
	double ry = g->rp[1];
	if (g->flip_y) ry = h - ry;
	bool rotate = (bool)props.get("rotate", false);
	const double corners[4][2] = { { -rx, -ry }, { w - rx, -ry }, { w - rx, h - ry }, { -rx, h - ry } };
	Array xs, ys;
	for (const auto &c : corners) {
		Array q = quarter_turn(arr({ c[0], c[1] }), g->angle);
		q = arr({ (double)q[0] + g->offset[0], (double)q[1] + g->offset[1] });
		if (rotate) q = quarter_turn(q, (int64_t)props.get("facing", 0));
		double denom = rotate ? 512.0 : 256.0;
		xs.push_back((double)q[0] + (double)props["wmp"] / 512.0);
		ys.push_back((double)q[1] + (double)props["hmp"] / denom);
	}
	return arr({ xs.min(), ys.min(), xs.max(), ys.max() });
}

Array HulkPack::seat_side(Dictionary props, const Dictionary &slot, double overlap_px) {
	Array b = body_bounds(props);
	double b0 = b[0], b1 = b[1], b2 = b[2], b3 = b[3];
	double width = b2 - b0;
	double height = b3 - b1;
	double x = (double)slot["x"] / 256.0;
	double y = (double)slot["y"] / 256.0;
	double px = slot["side"] == Variant("left") ? x - overlap_px - b0 : x + 96.0 + overlap_px - b2;
	double py = y + (96.0 - height) / 2.0 - b1;
	props["xmp"] = roundi(px * 256.0);
	props["ymp"] = roundi(py * 256.0);
	return arr({ std::round((px + b0) * 256.0), std::round((py + b1) * 256.0), std::round(width * 256.0),
			std::round(height * 256.0) });
}

Array HulkPack::rolled_objects(const Dictionary &scene, const Dictionary &templates, const Dictionary &entities,
		int64_t seed_value) {
	Ref<RandomNumberGenerator> rng;
	rng.instantiate();
	rng->set_seed(seed_value);
	Dictionary omit;
	Array trap_ids = scene["trap_ids"];
	for (int64_t i = 0; i < trap_ids.size(); i++) omit[(int64_t)trap_ids[i]] = true;
	Dictionary objects;
	Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		int64_t k = String(keys[i]).to_int();
		if (!omit.has(k)) objects[k] = Dictionary(templates[keys[i]]).duplicate(true);
	}
	Dictionary traps;
	int64_t oid = 200;
	Dictionary tr = entities["traps"];
	Array slots = scene["slots"];
	for (int64_t i = 0; i < slots.size(); i++) {
		Dictionary slot = slots[i];
		String side = slot["side"];
		int64_t x = slot["x"];
		int64_t y = slot["y"];
		int64_t inward = side == "left" ? 0 : 180;
		Array directions;
		int64_t terrain;
		if (side == "top" || side == "bottom") {
			directions = arr({ (int64_t)(side == "top" ? 90 : 270) });
			terrain = 2;
		} else {
			if (rng->randf() < (double)tr["inward_weight"]) {
				const Array choices[3] = { arr({ (int64_t)270, inward }), arr({ (int64_t)90, inward }),
					arr({ (int64_t)270, (int64_t)90, inward }) };
				directions = choices[rng->randi_range(0, 2)];
			} else {
				const Array choices[2] = { arr({ (int64_t)270 }), arr({ (int64_t)90 }) };
				directions = choices[rng->randi_range(0, 1)];
			}
			terrain = 1;
		}
		Array vis = trap_visual(directions, side);
		Dictionary props;
		props["xmp"] = x;
		props["ymp"] = y;
		props["wmp"] = (int64_t)24576;
		props["hmp"] = (int64_t)24576;
		props["hitpoints"] = (int64_t)800;
		props["terraintype"] = terrain;
		props["vid"] = vis[0];
		props["soundprefix"] = "hulk.energyconduit";
		props["facing"] = vis[1];
		props["rotate"] = vis[2];
		props["draw"] = true;
		Array visible = arr({ (double)x, (double)y, 24576.0, 24576.0 });
		if (side == "left" || side == "right") visible = seat_side(props, slot, (double)tr.get("mount_overlap_px", 2));
		objects[oid] = props;
		Dictionary trap;
		trap["directions"] = directions;
		trap["side"] = side;
		trap["mount"] = arr({ x, y });
		trap["body_bounds_mp"] = visible;
		traps[oid] = trap;
		oid += 1;
	}
	return arr({ objects, traps });
}
