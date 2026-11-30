// The Elite Temple of the Lost's boss fought on its own (see
// mb_lab_hard_mission.h).

#include "mb_lab_hard_mission.h"

#include "mb_lab_missions.h"
#include "mission_kernel.h"
#include "world_room_data.h"

#include "../standalone/data/world_data.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

using namespace godot;

namespace mbmission {

namespace {

const char *MAP = "lab_hard";
constexpr double EPS = 1e-9;
constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double PI = 3.141592653589793;
constexpr double TAU = 6.283185307179586;
constexpr int64_t HISTORY_SAMPLES = 180;
constexpr double TRIPLE_SPREAD_DEG = 10.0;
constexpr double RING_STEP_DEG = 14.4;
constexpr double BULLET_SPEED = 440.0 * 256.0;
constexpr double BULLET_LIFETIME = 6.5;
constexpr double BULLET_MOVE_STEP = 0.05;
constexpr int64_t BULLET_MOVE_MS = 50;
constexpr int64_t ARM_MOVE_MS = 50;
constexpr double ARM_MOVE_STEP = 0.05;
constexpr double CLAW_SPED_MP_S = 157000.0;
constexpr double SPIKE_PLATFORM_ARMING_S = 1.0;
constexpr double SPIKE_GRAVITY_MP_S2 = 20000.0;
constexpr double WALL_MIN_GAP_PX = 160.0;
constexpr double WALL_NEAR_RANGE_PX = 500.0;
constexpr double WALL_NEAR_GAP_PX = 280.0;
constexpr double WALL_FAR_GAP_CAP_PX = 360.0;
constexpr double WALL_MIN_MOVE_S = 0.001;
constexpr double CLAW_TELEGRAPH_S = 1.122;
constexpr double CLAW_REACH_MP_S = 156314.0;
constexpr double WALL_LINK_DELAY_S = 0.2;
constexpr double CLAW_DRAG_MP_S = 78080.0;
constexpr double WALL_RETURN_SPED_MP_S = 78080.0;
constexpr double ADD_LIFETIME = 60.0;
constexpr int64_t ADD_HITPOINTS = 75;
constexpr double SEEKER_SPED = 58009.0;
constexpr double SEEKER_MOVE_STEP = 0.05;
constexpr int64_t SEEKER_MOVE_MS = 50;
constexpr int64_t SEEKER_HITPOINTS = 200;
constexpr double SBULLET_SPED = 77621.0;
constexpr int64_t SBULLET_DAMAGE = 30;
constexpr double SBULLET_LIFETIME = 8.0;
constexpr double SEEKER_FIRE_DELAY = 2.114;
constexpr double SEEKER_FIRE_PERIOD = 2.355;
constexpr int64_t DEATH_BURSTS = 45;
constexpr double DEATH_BURST_SECONDS = 2.6;
constexpr double DEATH_CORPSE_DELAY = 2.765;
constexpr double DEATH_END = 6.0;
constexpr double BOSS_SPEED[5] = { 0.0, 20000.0, 19000.0, 62000.0, 80000.0 };
constexpr double BOSS_MOVE_STEP = 0.05;
constexpr int64_t BOSS_MOVE_MS = 50;
constexpr double BOSS_INERTIA_TAU = 2.5;
constexpr double BOSS_PURSUIT_LAG_S = 0.75;
constexpr int64_t BOUNDARY_OUTWARD_MP = 1024 * 256;
constexpr int64_t LAYOUTS = 46;

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline bool B(const Variant &v) { return v.booleanize(); }
inline bool nil(const Variant &v) { return v.get_type() == Variant::NIL; }
inline Dictionary D(const Variant &v) { return v.get_type() == Variant::DICTIONARY ? Dictionary(v) : Dictionary(); }
inline Array A(const Variant &v) { return v.get_type() == Variant::ARRAY ? Array(v) : Array(); }
inline int64_t roundi(double v) { return int64_t(std::round(v)); }
inline double rad_to_deg(double r) { return r * (180.0 / PI); }
inline double deg_to_rad(double d) { return d * (PI / 180.0); }
inline bool is_num(const Variant &v) { return v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT; }

// GDScript ==: numbers by value, else the Variant's own
bool veq(const Variant &a, const Variant &b) {
	if (is_num(a) && is_num(b)) return F(a) == F(b);
	if (nil(a) || nil(b)) return nil(a) && nil(b);
	return a == b;
}

double fposmod(double x, double y) {
	double value = std::fmod(x, y);
	if ((value < 0 && y > 0) || (value > 0 && y < 0)) value += y;
	value += 0.0;
	return value;
}

int64_t posmod(int64_t a, int64_t b) {
	int64_t value = a % b;
	if ((value < 0 && b > 0) || (value > 0 && b < 0)) value += b;
	return value;
}

// Vector2(x, y).length(): real_t, as the script's
double vlen(double x, double y) { return double(Vector2(real_t(x), real_t(y)).length()); }

// LabHardMission._dist
double dist(const Array &a, const Array &b) { return vlen(F(a[0]) - F(b[0]), F(a[1]) - F(b[1])); }

Variant load(const String &file) {
	return bs::data::WorldData::load(MAP, file);
}

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> items) {
	Dictionary d;
	for (const auto &it : items) d[it.first] = it.second;
	return d;
}

Array arr(std::initializer_list<Variant> items) {
	Array out;
	for (const auto &v : items) out.push_back(v);
	return out;
}

// MissionAdapter.slice_count
int64_t slice_count(double dt) { return std::max<int64_t>(1, int64_t(std::ceil(dt * 60.0 - 1e-6))); }

// BOSS_ANIM
bool boss_anim(const String &name, int64_t *anim_id, int64_t *time_ms) {
	struct Row {
		const char *name;
		int64_t id, ms;
	};
	static const Row rows[] = { { "SHOOT", 1, 1320 }, { "SHOOT4", 2, 396 }, { "SHOOT3", 4, 1320 }, { "SUMMON", 5, 2640 }, { "SHOOT2", 6, 1320 },
		{ "DESTROY", 7, 1848 }, { "INTERACT", 8, 594 }, { "INTERACT2", 9, 264 } };
	for (const Row &r : rows) {
		if (name == r.name) {
			*anim_id = r.id;
			*time_ms = r.ms;
			return true;
		}
	}
	return false;
}

// BOUNDARY_WALLS: [axis, side, size]
bool boundary_wall(int64_t objid, bool *width, bool *low_side, int64_t *size) {
	switch (objid) {
		case 223: *width = true, *low_side = true, *size = 24576; return true;
		case 224: *width = true, *low_side = false, *size = 24576; return true;
		case 225: *width = false, *low_side = true, *size = 16384; return true;
		case 226: *width = false, *low_side = false, *size = 16384; return true;
		default: return false;
	}
}

bool dynamic_only(const String &vid) {
	for (const char *v : { "lab.bbullet", "lab.sbullet", "lab.blaser", "lab.bossx", "lab.bramble", "lab.brambled", "lab.seeker", "lab.bosscorpse" })
		if (vid == v) return true;
	return false;
}

// swept_hit: first contact of a swept point with a box grown by `radius`
Variant swept_hit(double x, double y, double tx, double ty, const Array &box, double radius) {
	double lo = 0.0, hi = 1.0;
	const double axes[2][4] = { { x, tx - x, F(box[0]) - radius, F(box[2]) + radius }, { y, ty - y, F(box[1]) - radius, F(box[3]) + radius } };
	for (const auto &axis : axes) {
		const double origin = axis[0], delta = axis[1];
		if (std::fabs(delta) < 1e-12) {
			if (origin < axis[2] || origin > axis[3]) return Variant();
			continue;
		}
		const double a = (axis[2] - origin) / delta, b = (axis[3] - origin) / delta;
		lo = std::max(lo, std::min(a, b));
		hi = std::min(hi, std::max(a, b));
		if (lo > hi) return Variant();
	}
	return lo >= 0.0 && lo <= 1.0 ? Variant(lo) : Variant();
}

// wall_normal: a crush wall's inward normal
Array wall_normal(const Dictionary &props, const Array &bounds) {
	const double x = F(props["xmp"]), y = F(props["ymp"]), w = F(props["wmp"]), h = F(props["hmp"]);
	const double faces[4] = { std::fabs(x + w - F(bounds[0])), std::fabs(x - F(bounds[2])), std::fabs(y + h - F(bounds[1])), std::fabs(y - F(bounds[3])) };
	const int64_t normals[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
	int best = 0;
	for (int i = 0; i < 4; i++)
		if (faces[i] < faces[best]) best = i;
	return arr({ normals[best][0], normals[best][1] });
}

Array box_normal(const Array &box, double hx, double hy, double radius) {
	const double edges[4] = { std::fabs(hy - (F(box[1]) - radius)), std::fabs(hy - (F(box[3]) + radius)), std::fabs(hx - (F(box[0]) - radius)),
		std::fabs(hx - (F(box[2]) + radius)) };
	const int64_t normals[4][2] = { { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 } };
	int best = 0;
	for (int i = 0; i < 4; i++)
		if (edges[i] < edges[best]) best = i;
	return arr({ normals[best][0], normals[best][1] });
}

Dictionary flat_ints(const Variant &v) { return D(LabMid::flat(WorldRoomData::ints(v))); }

} // namespace

// ------------------------------------------------------------------ Pack

bool LabHard::Pack::load_all() {
	const Variant sc = load("scene"), tp = load("templates"), ph = load("phases"), dyn = load("dynamic-templates");
	if (sc.get_type() != Variant::DICTIONARY || tp.get_type() != Variant::DICTIONARY || ph.get_type() != Variant::DICTIONARY ||
			dyn.get_type() != Variant::DICTIONARY)
		return false;
	scene = WorldRoomData::ints(sc);
	templates = flat_ints(tp);
	phase_doc = WorldRoomData::ints(ph);
	cadence = D(WorldRoomData::ints(load("cadence")));
	dynamic_templates = flat_ints(dyn);
	struct Rule {
		Dictionary *field;
		const char *file;
	};
	const Rule rules[] = { { &gas_mode, "gas-mode" }, { &line_gas, "line-gas" }, { &attack_policy, "attack-policy" }, { &seeker_policy, "seeker-policy" },
		{ &add_mechanics, "add-mechanics" }, { &claw_motion, "claw-motion" }, { &arm_motion, "arm-motion" }, { &boss_movement, "boss-movement" },
		{ &special_gas, "special-gas" }, { &death_sequence, "death-sequence" } };
	for (const Rule &r : rules) {
		const Variant doc = load(String("rules/") + r.file);
		*r.field = doc.get_type() == Variant::DICTIONARY ? Dictionary(WorldRoomData::ints(doc)) : Dictionary();
	}
	boss_objid = I(Dictionary(scene["boss"])["objid"]);
	index();
	return true;
}

void LabHard::Pack::index() {
	claw_ids = object_ids("lab.armclaw");
	segment_ids = object_ids("lab.barmsegment");
	wall_ids = object_ids("lab.crushwall");
}

// r4 apply_room: the chosen layout's terrain replaces the pack's
void LabHard::Pack::apply_room(const Array &objs) {
	Dictionary grouped;
	for (int64_t i = 0; i < objs.size(); i++) {
		const Dictionary obj = objs[i];
		const String vid = String(Dictionary(obj["props"]).get("vid", ""));
		if (vid == "lab.ledge" || vid == "lab.wall" || vid == "lab.crushwall") {
			if (!grouped.has(vid)) grouped[vid] = Array();
			Array(grouped[vid]).push_back(obj);
		}
	}
	Dictionary inventory = scene["inventory"];
	const Array vids = grouped.keys();
	for (int64_t g = 0; g < vids.size(); g++) {
		Array ids;
		const Array group = grouped[vids[g]];
		for (int64_t i = 0; i < group.size(); i++) {
			const Dictionary obj = group[i];
			ids.push_back(I(obj["id"]));
			templates[String::num_int64(I(obj["id"]))] = Dictionary(obj["props"]).duplicate(true);
		}
		ids.sort();
		inventory[vids[g]] = ids;
	}
	Variant boss_obj;
	for (int64_t i = 0; i < objs.size(); i++)
		if (I(Dictionary(objs[i])["id"]) == boss_objid) boss_obj = objs[i];
	const String key = String::num_int64(boss_objid);
	if (!nil(boss_obj) && templates.has(key)) {
		Dictionary t = templates[key];
		const Dictionary props = Dictionary(boss_obj)["props"];
		t["xmp"] = I(props.get("xmp", 0));
		t["ymp"] = I(props.get("ymp", 0));
	}
	index();
}

Dictionary LabHard::Pack::tpl(int64_t objid) const { return D(templates.get(String::num_int64(objid), Dictionary())); }

Array LabHard::Pack::object_ids(const String &vid) const {
	return A(D(scene.get("inventory", Dictionary())).get(vid, Array())).duplicate();
}

// a fresh copy of the create-props for a dynamic object of `vid`
Dictionary LabHard::Pack::wire_props(const String &vid) {
	if (!wire_cache.has(vid)) {
		Dictionary props = D(dynamic_templates.get(vid, Dictionary())).duplicate(true);
		if (props.is_empty()) {
			const Array values = templates.values();
			for (int64_t i = 0; i < values.size(); i++) {
				const Dictionary p = values[i];
				if (String(p.get("vid", "")) == vid) {
					props = p.duplicate(true);
					break;
				}
			}
		}
		props.erase("move");
		wire_cache[vid] = props;
	}
	return Dictionary(wire_cache[vid]).duplicate(true);
}

// LabHardMission.pack_data: the fields the controller reads
Dictionary LabHard::Pack::data() const {
	return kv({ { "templates", templates }, { "phase_doc", phase_doc }, { "gas_mode", gas_mode }, { "line_gas", line_gas }, { "special_gas", special_gas },
			{ "attack_policy", attack_policy }, { "arm_motion", arm_motion }, { "add_mechanics", add_mechanics }, { "wall_ids", wall_ids },
			{ "claw_ids", claw_ids }, { "bounds", play_bounds() } });
}

// ------------------------------------------------------------------ the room

LabHard::LabHard(int64_t room_seed) {
	map_id = MAP;
	seed_value = room_seed;
	rng.instantiate();
	rng->set_seed(uint64_t(room_seed));
	boss_pos = arr({ 0.0, 0.0 });
	boss_vel = arr({ 0.0, 0.0 });
	lock.instantiate();
}

Variant LabHard::objects(std::string *r_error) {
	if (!pack.load_all()) {
		*r_error = "the boss's pack is missing";
		return Variant();
	}
	boss_pos[0] = 0.0;
	boss_pos[1] = 0.0;
	// r4 terrain.choose_variant: one captured layout, for every machine alike
	const int64_t pick = posmod(seed_value, LAYOUTS);
	Array files;
	for (const std::string &f : bs::data::WorldData::files(String(MAP) + "/variants")) {
		const String name = String::bs_from_utf8(f);
		if (name.ends_with(".world")) files.push_back(name);
	}
	files.sort();
	Variant world;
	if (!files.is_empty()) {
		layout_name = files[pick % files.size()];
		world = load(String("variants/") + layout_name);
	}
	if (world.get_type() != Variant::DICTIONARY) {
		world = load("world");
		layout_name = "createworld";
	}
	Array out;
	const Variant rows = WorldRoomData::object_rows(D(world).get("objects", Array()));
	const Array all = A(rows);
	for (int64_t i = 0; i < all.size(); i++) {
		const Dictionary obj = all[i];
		if (dynamic_only(String(Dictionary(obj["props"]).get("vid", "")))) continue;
		out.push_back(obj);
	}
	pack.apply_room(out);
	thicken_boundary(out);
	return out;
}

// _thicken_boundary: the four fixed walls grown outward and their corners
// closed; the backing r4 adds beyond them
void LabHard::thicken_boundary(Array &out) {
	Dictionary walls;
	for (int64_t i = 0; i < out.size(); i++) {
		const Dictionary obj = out[i];
		bool w, low;
		int64_t size;
		if (boundary_wall(I(obj["id"]), &w, &low, &size) && String(Dictionary(obj["props"]).get("vid", "")) == "lab.wall")
			walls[I(obj["id"])] = obj["props"];
	}
	if (walls.size() != 4) return;
	const Array ids = walls.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		thicken_props(I(ids[i]), walls[ids[i]]);
		const Dictionary t = pack.tpl(I(ids[i]));
		if (!t.is_empty()) thicken_props(I(ids[i]), t);
	}
	const Dictionary left = walls[223], right = walls[224], top = walls[225], bottom = walls[226];
	const int64_t xmin = I(left["xmp"]), xmax = I(right["xmp"]) + I(right["wmp"]), ymin = I(top["ymp"]), ymax = I(bottom["ymp"]) + I(bottom["hmp"]);
	struct Span {
		int64_t id;
		const char *pos, *size;
		int64_t lo, hi;
	};
	const Span spans[] = { { 223, "ymp", "hmp", ymin, ymax }, { 224, "ymp", "hmp", ymin, ymax }, { 225, "xmp", "wmp", xmin, xmax },
		{ 226, "xmp", "wmp", xmin, xmax } };
	for (const Span &row : spans) {
		Dictionary both[2] = { Dictionary(walls[row.id]), pack.tpl(row.id) };
		for (Dictionary &props : both) {
			if (props.is_empty()) continue;
			const int64_t start = std::min(I(props[row.pos]), row.lo);
			const int64_t end = std::max(I(props[row.pos]) + I(props[row.size]), row.hi);
			props[row.pos] = start;
			props[row.size] = end - start;
		}
	}
	const int64_t rects[4][4] = { { xmin, ymin, I(left["wmp"]) - 24576, ymax - ymin }, { I(right["xmp"]) + 24576, ymin, I(right["wmp"]) - 24576, ymax - ymin },
		{ xmin, ymin, xmax - xmin, I(top["hmp"]) - 16384 }, { xmin, I(bottom["ymp"]) + 16384, xmax - xmin, I(bottom["hmp"]) - 16384 } };
	const int64_t border = 32 * 256;
	struct Layer {
		const char *vid;
		int64_t r[4];
	};
	std::vector<Layer> layers;
	for (const auto &r : rects) layers.push_back({ "lab.transition", { r[0], r[1], r[2], r[3] } });
	for (const auto &r : rects) layers.push_back({ "lab.external", { r[0] + 2 * border, r[1] + 2 * border, r[2] - 4 * border, r[3] - 4 * border } });
	const int64_t edges[4][4] = { { xmin, ymin, border, ymax - ymin }, { xmax - border, ymin, border, ymax - ymin }, { xmin, ymin, xmax - xmin, border },
		{ xmin, ymax - border, xmax - xmin, border } };
	for (const auto &r : edges) layers.push_back({ "lab.wall", { r[0], r[1], r[2], r[3] } });
	for (size_t i = 0; i < layers.size(); i++) {
		const Layer &l = layers[i];
		out.push_back(kv({ { "id", int64_t(5000 + i) },
				{ "props", WorldRoomData::with_defaults(kv({ { "xmp", l.r[0] }, { "ymp", l.r[1] }, { "wmp", l.r[2] }, { "hmp", l.r[3] }, { "vid", l.vid },
								   { "terraintype", int64_t(1) }, { "isinternal", true }, { "draw", true }, { "boundsworld", true }, { "z", int64_t(60) } })) } }));
	}
}

void LabHard::thicken_props(int64_t objid, Dictionary props) {
	bool width, low;
	int64_t size;
	boundary_wall(objid, &width, &low, &size);
	const char *size_key = width ? "wmp" : "hmp";
	const char *pos_key = width ? "xmp" : "ymp";
	const int64_t current = I(props.get(size_key, 0));
	const int64_t target = std::max(current, size + BOUNDARY_OUTWARD_MP);
	if (current >= target) return;
	if (low) props[pos_key] = I(props.get(pos_key, 0)) - (target - current);
	props[size_key] = target;
}

Array LabHard::dynamic_ids() {
	Array out;
	out.push_back(pack.boss_objid);
	out.append_array(pack.claw_ids);
	out.append_array(pack.segment_ids);
	out.append_array(pack.wall_ids);
	return out;
}

// ------------------------------------------------------------------ wire

int64_t LabHard::alloc() {
	next_objid += 1;
	while (pack.templates.has(String::num_int64(next_objid))) next_objid += 1;
	return next_objid;
}

void LabHard::w_create(int64_t oid, const Dictionary &props) {
	created[oid] = true;
	host->create(oid, WorldRoomData::with_defaults(Dictionary(WorldRoomData::ints(props))));
}

void LabHard::w_props(int64_t oid, const Dictionary &values) { host->set_props(oid, values); }

void LabHard::w_destroy(int64_t oid, const String &reason) {
	retired[oid] = true;
	host->destroy(oid, reason_code(reason));
}

void LabHard::w_move_to(int64_t oid, double x, double y, int64_t dt_ms) { host->move_to_mp(oid, x, y, dt_ms); }

void LabHard::w_anim(int64_t oid, int64_t animid, int64_t time_ms) { host->anim(oid, animid, time_ms); }

void LabHard::w_sound(int64_t oid, const String &name) { host->sound(oid, name); }

void LabHard::w_shake(int64_t magnitude, int64_t duration_ms) { host->shake(magnitude, duration_ms); }

Array LabHard::mpos(int64_t objid, double now) { return motion->position(objid, now, Variant(), Variant()); }

// ------------------------------------------------------------------ players

// _refresh_players: [{key, center, node}] (here the objid is the key)
void LabHard::refresh_players(const Dictionary &players) {
	players_now = Array();
	const Array keys = players.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		const Dictionary p = players[keys[i]];
		players_now.push_back(kv({ { "key", I(keys[i]) }, { "center", p["center"] }, { "node", Variant() } }));
	}
}

void LabHard::track_players() {
	Dictionary live;
	for (int64_t i = 0; i < players_now.size(); i++) {
		const Dictionary p = players_now[i];
		const Variant key = p["key"];
		live[key] = true;
		Array h = histories.get(key, Array());
		const Array c = p["center"];
		if (!h.is_empty() && F(Array(h[h.size() - 1])[0]) == room_time) h[h.size() - 1] = arr({ room_time, c[0], c[1] });
		else h.push_back(arr({ room_time, c[0], c[1] }));
		while (h.size() > HISTORY_SAMPLES) h.pop_front();
		histories[key] = h;
	}
	const Array keys = histories.keys();
	for (int64_t i = 0; i < keys.size(); i++)
		if (!live.has(keys[i])) histories.erase(keys[i]);
}

Variant LabHard::nearest(const Array &list, const Array &origin) {
	Variant best;
	double bd = INF;
	for (int64_t i = 0; i < list.size(); i++) {
		const Dictionary p = list[i];
		const double d = dist(p["center"], origin);
		if (d < bd || (d == bd && !nil(best) && I(p["key"]) < I(Dictionary(best)["key"]))) {
			bd = d;
			best = p;
		}
	}
	return best;
}

Variant LabHard::lagged_player_center(double lag_s, const Variant &who) {
	const Variant p = !nil(who) ? who : player;
	if (nil(p)) return Variant();
	const Dictionary pd = p;
	const Array history = histories.get(pd["key"], Array());
	if (history.is_empty()) return pd["center"];
	const double when = room_time - lag_s;
	for (int64_t i = history.size() - 1; i >= 0; i--) {
		const Array h = history[i];
		if (F(h[0]) <= when + EPS) return arr({ h[1], h[2] });
	}
	const Array h0 = history[0];
	return arr({ h0[1], h0[2] });
}

// ------------------------------------------------------------------ reports

void LabHard::on_damage(int64_t id, int64_t dealt) {
	if (dealt <= 0) return;
	if (id == pack.boss_objid) {
		if (phase == "fighting" && ctl.is_valid()) {
			ctl->add_damage(double(dealt));
			Variant who;
			for (int64_t i = 0; i < players_now.size(); i++)
				if (I(Dictionary(players_now[i])["key"]) == hitter) who = players_now[i];
			if (nil(who) && players_now.size() == 1) who = players_now[0];
			lock->add_damage(who, double(dealt), room_time);
			boss_readout();
		}
	} else if (adds.has(id)) {
		damage_add(id, dealt);
	} else if (seekers.has(id)) {
		damage_seeker(id, dealt);
	}
}

// _boss_readout: what the phase still needs (INFERRED display)
void LabHard::boss_readout() {
	if (!ctl.is_valid() || ctl->machine->finished) return;
	const Ref<LabHardPhaseSpec> spec = ctl->machine->spec();
	w_props(pack.boss_objid, kv({ { "HITPOINTS", std::max<int64_t>(1, int64_t(std::ceil(spec->damage_required - ctl->machine->damage_in_phase))) } }));
}

void LabHard::on_native_destroy(int64_t id, int64_t reason) {
	retired[id] = true;
	bullets.erase(id);
	if (adds.has(id)) adds.erase(id);
	if (seekers.has(id)) {
		const Dictionary s = seekers[id];
		seekers.erase(id);
		if (reason == 2) supply_at(F(s["x"]) + F(s.get("wmp", 0)) / 2.0, F(s["y"]) + F(s.get("hmp", 0)) / 2.0);
	}
	blasers.erase(id);
	gas_cores.erase(id);
}

void LabHard::supply_at(double x_mp, double y_mp) { host->drop_supply(map_id, Vector2(real_t(x_mp / 256.0), real_t(y_mp / 256.0))); }

// ------------------------------------------------------------------ session

void LabHard::step(double dt, const Dictionary &players) {
	refresh_players(players);
	const int64_t slices = slice_count(dt);
	for (int64_t i = 0; i < slices; i++) lab_slice(dt / double(slices));
}

void LabHard::lab_slice(double dt) {
	track_players();
	const double reach = F(D(pack.attack_policy.get("claw", Dictionary())).get("max_reach_mp", 140000));
	player = lock->select(players_now, boss_center(), room_time, reach, rng);
	room_time += dt;
	if (phase == "waiting" && !players_now.is_empty()) begin_fight();
	if (phase == "fighting") {
		const Variant aim = aim_deg();
		const Array events = ctl->step(dt, aim);
		for (int64_t i = 0; i < events.size(); i++) {
			handle_event(events[i]);
			if (phase != "fighting") break;
		}
		if (phase == "fighting") {
			step_pending_wall_groups();
			step_boss(dt);
			step_claw_attacks();
			step_motion(dt);
			step_bullets(dt);
			step_arms(dt);
			step_adds(dt);
			step_seekers(dt);
			step_gas(dt);
			step_blasers(dt);
		}
	} else if (phase == "death") {
		step_bullets(dt);
		step_blasers(dt);
		step_motion(dt);
		step_death(dt);
	}
	step_shakes(room_time);
	step_death_fx();
}

void LabHard::begin_fight() {
	const Dictionary bt = pack.tpl(pack.boss_objid);
	boss_pos[0] = F(bt.get("xmp", 0));
	boss_pos[1] = F(bt.get("ymp", 0));
	const Variant live = host->object_props(pack.boss_objid);
	if (live.get_type() == Variant::DICTIONARY) {
		const Dictionary props = live;
		boss_pos[0] = double(I(props.get("xmp", boss_pos[0])));
		boss_pos[1] = double(I(props.get("ymp", boss_pos[1])));
	}
	motion.instantiate();
	motion->setup(pack.templates, pack.boss_objid, boss_pos);
	phase = "fighting";
	fight_room_start = room_time;
	ctl.instantiate();
	ctl->setup(pack.data(), rng);
	// ctl.wall_clock.available_claws = _idle_wall_claws
	ctl->wall_clock->available_claws = Callable([this](const Variant **, int) -> Variant { return idle_wall_claws(); });
	const Array events = ctl->events;
	for (int64_t i = 0; i < events.size(); i++) handle_event(events[i]);
	boss_readout();
}

void LabHard::queue_shake(double when, int64_t magnitude, int64_t duration) { pending_shakes.push_back(arr({ when, magnitude, duration })); }

void LabHard::step_shakes(double now) {
	Array keep;
	for (int64_t i = 0; i < pending_shakes.size(); i++) {
		const Array s = pending_shakes[i];
		if (F(s[0]) <= now + EPS) w_shake(I(s[1]), I(s[2]));
		else keep.push_back(s);
	}
	pending_shakes = keep;
}

void LabHard::handle_event(const Dictionary &event) {
	const String kind = String(event.get("kind", ""));
	if (kind == "boss_anim") {
		if (!nil(event.get("animid", Variant()))) w_anim(pack.boss_objid, I(event["animid"]), I(event["time_ms"]));
		else anim(String(event.get("anim", "SHOOT")));
	} else if (kind == "phase_change") {
		anim(String(event.get("anim", "INTERACT2")));
		w_shake(6, 1500);
		if (String(event.get("phase", "")) == "p2") w_props(pack.boss_objid, kv({ { "VID", "lab.zomputer" } }));
		boss_readout();
	} else if (kind == "volley") {
		emit_volley(event);
	} else if (kind == "arm_pull") {
		emit_arm(event);
	} else if (kind == "seeker_spawn") {
		spawn_seeker_wave(event);
	} else if (kind == "wall_pull") {
		queue_wall_pull(event);
	} else if (kind == "gas_start") {
		begin_gas(event);
	} else if (kind == "gas_wave") {
		emit_gas_wave(event);
	} else if (kind == "gas_stop") {
		stop_gas();
	} else if (kind == "special_gas_anim") {
		w_anim(pack.boss_objid, I(event.get("animid", 5)), I(event.get("time_ms", 2640)));
	} else if (kind == "special_gas_core") {
		spawn_special_gas_core(F(event.get("life_s", 0.2)));
	} else if (kind == "special_gas_ring") {
		spawn_special_gas_ring(event);
	} else if (kind == "death") {
		begin_death();
	}
}

int64_t LabHard::boss_anim_time_ms(const String &anim_name) {
	int64_t id = 0, fallback = 0;
	boss_anim(anim_name, &id, &fallback);
	const Array specs = A(pack.phase_doc.get("phases", Array()));
	const int64_t index = ctl.is_valid() ? ctl->machine->index : 0;
	if (index >= 0 && index < specs.size()) {
		const Variant row = D(D(specs[index]).get("boss_anims", Dictionary())).get(anim_name, Variant());
		if (row.get_type() == Variant::DICTIONARY && !nil(Dictionary(row).get("time_ms", Variant()))) return I(Dictionary(row)["time_ms"]);
	}
	return fallback;
}

void LabHard::anim(const String &anim_name) {
	int64_t id = 0, ms = 0;
	if (boss_anim(anim_name, &id, &ms)) w_anim(pack.boss_objid, id, boss_anim_time_ms(anim_name));
}

Array LabHard::boss_center() {
	const Dictionary t = pack.tpl(pack.boss_objid);
	return arr({ F(boss_pos[0]) + double(int64_t(F(t.get("wmp", 0)) / 2.0)), F(boss_pos[1]) + double(int64_t(F(t.get("hmp", 0)) / 2.0)) });
}

double LabHard::aim_angle(double x, double y) {
	if (nil(player)) return 90.0;
	const Array c = Dictionary(player)["center"];
	return rad_to_deg(std::atan2(F(c[1]) - y, F(c[0]) - x));
}

Variant LabHard::aim_deg() {
	if (nil(player)) return Variant();
	const Variant target = lagged_player_center(0.0);
	if (nil(target)) return Variant();
	const Array c = boss_center();
	const Array t = target;
	return fposmod(rad_to_deg(std::atan2(F(t[1]) - F(c[1]), F(t[0]) - F(c[0]))), 360.0);
}

double LabHard::aim_angle_lagged(double x, double y, double lag_s) {
	if (nil(player)) return 90.0;
	const Array p = lagged_player_center(lag_s);
	return rad_to_deg(std::atan2(F(p[1]) - y, F(p[0]) - x));
}

// ------------------------------------------------------------------ volleys

void LabHard::emit_volley(const Dictionary &event) {
	const String pattern = String(event.get("pattern", ""));
	const int64_t count = I(event.get("count", 1));
	const Array c = boss_center();
	const double cx = F(c[0]), cy = F(c[1]);
	double aim = aim_angle(cx, cy);
	const double spawn_x = cx - 512.0, spawn_y = cy + 2048.0;
	Array angles;
	if (pattern == "single") {
		const Dictionary spread = D(pack.phase_doc.get("single_spread", Dictionary()));
		aim = aim_angle_lagged(cx, cy, F(spread.get("aim_lag_s", 0.98)));
		const double scatter = F(spread.get("half_width_deg", 10.0));
		angles.push_back(fposmod(aim + double(rng->randf_range(real_t(-scatter), real_t(scatter))), 360.0));
	} else if (pattern == "triple") {
		const Array offsets = A(event.get("offsets_deg", Array()));
		if (offsets.size() == 3) {
			const double lagged = aim_angle_lagged(cx, cy, F(D(pack.phase_doc.get("triple_spread", Dictionary())).get("aim_lag_s", 0.0)));
			for (int64_t i = 0; i < offsets.size(); i++) angles.push_back(fposmod(lagged + F(offsets[i]), 360.0));
		} else {
			angles = arr({ aim - TRIPLE_SPREAD_DEG, aim, aim + TRIPLE_SPREAD_DEG });
		}
	} else if (!nil(event.get("facing_deg", Variant()))) {
		angles.push_back(fposmod(F(event["facing_deg"]), 360.0));
	} else {
		const double step_deg = F(event.get("step_deg", RING_STEP_DEG));
		const double base = F(event.get("base_deg", 0.0));
		for (int64_t index = 0; index < count; index++) angles.push_back(fposmod(base + double(index) * step_deg, 360.0));
	}
	const Dictionary t = pack.wire_props("lab.bbullet");
	for (int64_t i = 0; i < angles.size(); i++)
		spawn_bullet(spawn_x - F(t.get("wmp", 0)) / 2.0, spawn_y - F(t.get("hmp", 0)) / 2.0, F(angles[i]));
}

int64_t LabHard::spawn_bullet(double x, double y, double angle) {
	const int64_t objid = alloc();
	Dictionary props = pack.wire_props("lab.bbullet");
	props["xmp"] = int64_t(x);
	props["ymp"] = int64_t(y);
	props["facing"] = posmod(int64_t(angle), 360);
	props["pose"] = int64_t(3);
	w_create(objid, props);
	w_sound(objid, "lab.bbullet");
	const double r = deg_to_rad(angle);
	bullets[objid] = kv({ { "x", x }, { "y", y }, { "vx", std::cos(r) * BULLET_SPEED }, { "vy", std::sin(r) * BULLET_SPEED }, { "born", room_time },
			{ "next_move", room_time }, { "lifetime", BULLET_LIFETIME }, { "spike", false } });
	return objid;
}

void LabHard::step_bullets(double dt) {
	const Array bounds = pack.play_bounds();
	const Array terrain = blocker_boxes();
	Ref<MissionKernel> kernel;
	kernel.instantiate();
	const Array ids = bullets.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		const Variant objid = ids[i];
		Dictionary b = bullets[objid];
		const double x = F(b["x"]), y = F(b["y"]);
		const double tx = x + F(b["vx"]) * dt, ty = y + F(b["vy"]) * dt;
		// (LabMidMission.mission_kernel: the library has MissionKernel)
		const double best = kernel->lab_sweep(x, y, tx, ty, terrain, 0.0);
		if (best < INF) {
			b["x"] = x + (tx - x) * best;
			b["y"] = y + (ty - y) * best;
			w_move_to(I(objid), F(b["x"]), F(b["y"]), BULLET_MOVE_MS);
			w_destroy(I(objid), "BLOCKED");
			bullets.erase(objid);
			continue;
		}
		b["x"] = tx;
		b["y"] = ty;
		if (tx < F(bounds[0]) || tx > F(bounds[2]) || ty < F(bounds[1]) || ty > F(bounds[3])) {
			w_destroy(I(objid), "BLOCKED");
			bullets.erase(objid);
			continue;
		}
		if (room_time - F(b["born"]) >= F(b["lifetime"])) {
			w_destroy(I(objid), "LIFETIME");
			bullets.erase(objid);
			continue;
		}
		if (room_time + EPS >= F(b["next_move"])) {
			w_move_to(I(objid), F(b["x"]), F(b["y"]), BULLET_MOVE_MS);
			b["next_move"] = room_time + BULLET_MOVE_STEP;
		}
	}
}

// _blocker_boxes: only walls stop the shots (ledges are one-way)
Array LabHard::blocker_boxes() {
	Array out;
	const Array walls = pack.object_ids("lab.wall");
	for (int64_t i = 0; i < walls.size(); i++) {
		const Dictionary p = pack.tpl(I(walls[i]));
		out.push_back(arr({ I(walls[i]), arr({ F(p["xmp"]), F(p["ymp"]), F(p["xmp"]) + F(p["wmp"]), F(p["ymp"]) + F(p["hmp"]) }) }));
	}
	for (int64_t i = 0; i < pack.wall_ids.size(); i++) {
		const int64_t objid = I(pack.wall_ids[i]);
		const Dictionary p2 = pack.tpl(objid);
		const Array at = mpos(objid, room_time);
		out.push_back(arr({ objid, arr({ at[0], at[1], F(at[0]) + F(p2["wmp"]), F(at[1]) + F(p2["hmp"]) }) }));
	}
	return out;
}

// _terrain_boxes: [[objid, box, vid]]
Array LabHard::terrain_boxes() {
	if (nil(static_terrain)) {
		Array st;
		for (const char *vid : { "lab.ledge", "lab.wall" }) {
			const Array ids = pack.object_ids(vid);
			for (int64_t i = 0; i < ids.size(); i++) {
				const Dictionary p = pack.tpl(I(ids[i]));
				st.push_back(arr({ I(ids[i]), arr({ F(p["xmp"]), F(p["ymp"]), F(p["xmp"]) + F(p["wmp"]), F(p["ymp"]) + F(p["hmp"]) }), String(vid) }));
			}
		}
		static_terrain = st;
	}
	Array out = Array(static_terrain).duplicate();
	for (int64_t i = 0; i < pack.wall_ids.size(); i++) {
		const int64_t objid = I(pack.wall_ids[i]);
		const Dictionary p2 = pack.tpl(objid);
		const Array at = mpos(objid, room_time);
		out.push_back(arr({ objid, arr({ at[0], at[1], F(at[0]) + F(p2["wmp"]), F(at[1]) + F(p2["hmp"]) }), "lab.crushwall" }));
	}
	return out;
}

Array LabHard::terrain_groups() {
	Array ledges, walls;
	const Array rows = terrain_boxes();
	for (int64_t i = 0; i < rows.size(); i++) {
		const Array row = rows[i];
		if (String(row[2]) == "lab.ledge") ledges.push_back(arr({ row[0], row[1] }));
		else walls.push_back(arr({ row[0], row[1] }));
	}
	return arr({ ledges, walls });
}

// ------------------------------------------------------------------ spikes

void LabHard::emit_arm(const Dictionary &event) {
	const Dictionary wave = D(event.get("wave", Dictionary()));
	const Array tendrils = A(wave.get("tendrils", Array()));
	if (tendrils.is_empty()) return;
	const Array c = boss_center();
	const Array p0 = Array(Dictionary(tendrils[0])["points"])[0];
	const double ox = F(p0[1]), oy = F(p0[2]);
	const int64_t dx = int64_t(F(c[0]) - ox), dy = int64_t(F(c[1]) - oy);
	for (int64_t t = 0; t < tendrils.size(); t++) {
		const Dictionary tendril = tendrils[t];
		const int64_t objid = alloc();
		Dictionary props = flat_ints(Dictionary(tendril["props"]).duplicate(true));
		props["xmp"] = I(props.get("xmp", ox)) + dx;
		props["ymp"] = I(props.get("ymp", oy)) + dy;
		w_create(objid, props);
		Array points;
		const Array raw = tendril["points"];
		for (int64_t i = 0; i < raw.size(); i++) {
			const Array p = raw[i];
			points.push_back(arr({ F(p[0]), F(p[1]) + double(dx), F(p[2]) + double(dy), I(p[3]) }));
		}
		const Dictionary recipe = D(tendril.get("landing", Dictionary()));
		const Array clipped = clip_arm(points, props, recipe);
		points = clipped[0];
		const double life = std::max(F(tendril["life_s"]), F(Array(points[points.size() - 1])[0]) + 0.1);
		const double start = room_time + F(tendril.get("delay_s", 0.0));
		arms[objid] = kv({ { "start", start }, { "expire", start + life }, { "next_move", start }, { "points", points }, { "cursor", int64_t(0) },
				{ "landed", false }, { "anchor", clipped[1] }, { "recipe", recipe },
				{ "half", arr({ F(props.get("wmp", 6144)) / 2.0, F(props.get("hmp", 6144)) / 2.0 }) },
				{ "poses", A(tendril.get("poses", Array())).duplicate(true) } });
	}
}

Array LabHard::clip_arm(const Array &points, const Dictionary &props, const Dictionary &recipe) {
	const double half_x = F(props.get("wmp", 6144)) / 2.0, half_y = F(props.get("hmp", 6144)) / 2.0;
	const double radius = std::max(half_x, half_y);
	const Array groups = terrain_groups();
	const Array ledges = groups[0];
	Array walls;
	const Array all_walls = groups[1];
	for (int64_t i = 0; i < all_walls.size(); i++)
		if (!pack.wall_ids.has(I(Array(all_walls[i])[0]))) walls.push_back(all_walls[i]);
	Array clipped;
	clipped.push_back(Array(points[0]).duplicate());
	Array sequence = points.slice(1);
	if (points.size() > 1) {
		const Array a = points[points.size() - 2], b = points[points.size() - 1];
		const double span = std::max(0.001, F(b[0]) - F(a[0]));
		const double vx = (F(b[1]) - F(a[1])) / span, vy = (F(b[2]) - F(a[2])) / span;
		for (int64_t index = 1; index < 241; index++) {
			const double t = double(index) * ARM_MOVE_STEP;
			sequence.push_back(arr({ F(b[0]) + t, F(b[1]) + vx * t, F(b[2]) + vy * t + 0.5 * SPIKE_GRAVITY_MP_S2 * t * t,
					posmod(int64_t(rad_to_deg(std::atan2(vy + SPIKE_GRAVITY_MP_S2 * t, vx))), 360) }));
		}
	}
	for (int64_t s = 0; s < sequence.size(); s++) {
		const Array point = sequence[s];
		const Array previous = clipped[clipped.size() - 1];
		const double t0 = F(previous[0]), t1 = F(point[0]);
		const int64_t facing = I(point[3]);
		const double x = F(previous[1]) + half_x, y = F(previous[2]) + half_y;
		const double px = F(point[1]) + half_x, py = F(point[2]) + half_y;
		Variant contact = arm_contact(x, y, px, py, walls, radius);
		Variant landing;
		if (t1 >= SPIKE_PLATFORM_ARMING_S) {
			const double start = std::max(t0, SPIKE_PLATFORM_ARMING_S);
			const double fraction = t1 > t0 ? (start - t0) / (t1 - t0) : 0.0;
			const double ax = x + (px - x) * fraction, ay = y + (py - y) * fraction;
			for (int64_t l = 0; l < ledges.size(); l++) {
				const Array row = ledges[l];
				const Array box = row[1];
				if (std::max(ax, px) + radius < F(box[0]) || std::min(ax, px) - radius > F(box[2]) || std::max(ay, py) + radius < F(box[1]) ||
						std::min(ay, py) - radius > F(box[3]))
					continue;
				const Variant hit = swept_hit(ax, ay, px, py, box, radius);
				if (nil(hit)) continue;
				const double total = fraction + (1.0 - fraction) * F(hit);
				const double hx = x + (px - x) * total, hy = y + (py - y) * total;
				if (nil(landing) || total < F(Array(landing)[0])) landing = arr({ total, row[0], box, box_normal(box, hx, hy, radius) });
			}
		}
		if (!nil(landing) && (nil(contact) || F(Array(landing)[0]) < F(Array(contact)[0]))) contact = landing;
		if (!nil(contact)) {
			const Array ct = contact;
			const double f = F(ct[0]);
			const Array box2 = ct[2];
			const Array normal = ct[3];
			double hx2 = x + (px - x) * f, hy2 = y + (py - y) * f;
			const double rest = std::clamp(F(recipe.get("rest_mp", 6 * 256)), -2.0 * 256, 12.0 * 256);
			if (I(normal[0]) != 0) hx2 = (I(normal[0]) < 0 ? F(box2[0]) : F(box2[2])) + double(I(normal[0])) * rest;
			if (I(normal[1]) != 0) hy2 = (I(normal[1]) < 0 ? F(box2[1]) : F(box2[3])) + double(I(normal[1])) * rest;
			clipped.push_back(arr({ t0 + (t1 - t0) * f, hx2 - half_x, hy2 - half_y, facing }));
			return arr({ clipped, kv({ { "objid", I(ct[1]) }, { "box", box2 }, { "x", int64_t(hx2 - F(box2[0])) }, { "y", int64_t(hy2 - F(box2[1])) },
										  { "hit", arr({ int64_t(hx2), int64_t(hy2) }) }, { "normal", normal } }) });
		}
		clipped.push_back(point.duplicate());
	}
	return arr({ clipped, Variant() });
}

Variant LabHard::arm_contact(double x, double y, double tx, double ty, const Array &walls, double radius) {
	Variant contact;
	for (int64_t i = 0; i < walls.size(); i++) {
		const Array row = walls[i];
		const Array box = row[1];
		if (F(box[0]) - radius <= x && x <= F(box[2]) + radius && F(box[1]) - radius <= y && y <= F(box[3]) + radius) continue;
		const Variant hit = swept_hit(x, y, tx, ty, box, radius);
		if (!nil(hit) && (nil(contact) || F(hit) < F(Array(contact)[0]))) {
			const double hx = x + (tx - x) * F(hit), hy = y + (ty - y) * F(hit);
			contact = arr({ F(hit), row[0], box, box_normal(box, hx, hy, radius) });
		}
	}
	return contact;
}

Array LabHard::arm_point(Dictionary arm, double age) {
	const Array points = arm["points"];
	const Array last = points[points.size() - 1];
	if (age >= F(last[0])) return arr({ F(last[1]), F(last[2]), I(last[3]) });
	int64_t index = I(arm["cursor"]);
	while (index > 0 && F(Array(points[index])[0]) > age) index -= 1;
	while (index + 1 < points.size() && F(Array(points[index + 1])[0]) <= age + EPS) index += 1;
	arm["cursor"] = index;
	const Array p = points[index];
	if (index + 1 >= points.size()) return arr({ F(p[1]), F(p[2]), I(p[3]) });
	const Array n = points[index + 1];
	const double span = F(n[0]) - F(p[0]);
	if (span <= 0.0) return arr({ F(n[1]), F(n[2]), I(n[3]) });
	const double f = (age - F(p[0])) / span;
	return arr({ F(p[1]) + (F(n[1]) - F(p[1])) * f, F(p[2]) + (F(n[2]) - F(p[2])) * f, f >= 0.5 ? I(n[3]) : I(p[3]) });
}

void LabHard::arm_moving_wall_contact(Dictionary arm, double age, double aim) {
	if (aim <= age) return;
	const Array a = arm_point(arm, age), b = arm_point(arm, aim);
	const Array half = arm["half"];
	const double x = F(a[0]) + F(half[0]), y = F(a[1]) + F(half[1]);
	const double tx = F(b[0]) + F(half[0]), ty = F(b[1]) + F(half[1]);
	const double radius = std::max(F(half[0]), F(half[1]));
	Variant best;
	for (int64_t i = 0; i < pack.wall_ids.size(); i++) {
		const int64_t objid = I(pack.wall_ids[i]);
		const Dictionary props = pack.tpl(objid);
		const Array w = mpos(objid, room_time);
		const Array e = motion->projected_position(objid, room_time + aim - age);
		const Array box = arr({ w[0], w[1], F(w[0]) + F(props["wmp"]), F(w[1]) + F(props["hmp"]) });
		const double ex = F(e[0]) - F(w[0]), ey = F(e[1]) - F(w[1]);
		const Variant hit = swept_hit(x, y, tx - ex, ty - ey, box, radius);
		if (nil(hit) || (!nil(best) && F(hit) >= F(Array(best)[0]))) continue;
		const double h = F(hit);
		const Array live_box = arr({ F(box[0]) + ex * h, F(box[1]) + ey * h, F(box[2]) + ex * h, F(box[3]) + ey * h });
		best = arr({ h, objid, live_box, wall_normal(props, pack.play_bounds()) });
	}
	if (nil(best)) return;
	const Array bt = best;
	const double f = F(bt[0]);
	const Array box2 = bt[2];
	const Array normal = bt[3];
	double hx = x + (tx - x) * f, hy = y + (ty - y) * f;
	const double rest = std::clamp(F(D(arm["recipe"]).get("rest_mp", 6 * 256)), -2.0 * 256, 12.0 * 256);
	if (I(normal[0]) != 0) hx = (I(normal[0]) < 0 ? F(box2[0]) : F(box2[2])) + double(I(normal[0])) * rest;
	if (I(normal[1]) != 0) hy = (I(normal[1]) < 0 ? F(box2[1]) : F(box2[3])) + double(I(normal[1])) * rest;
	const double when = age + (aim - age) * f;
	Array kept;
	const Array points = arm["points"];
	for (int64_t i = 0; i < points.size(); i++)
		if (F(Array(points[i])[0]) < when) kept.push_back(points[i]);
	kept.push_back(arr({ when, hx - F(half[0]), hy - F(half[1]), I(b[2]) }));
	arm["points"] = kept;
	arm["cursor"] = std::min(I(arm["cursor"]), int64_t(kept.size() - 1));
	arm["anchor"] = kv({ { "objid", I(bt[1]) }, { "box", box2 }, { "x", int64_t(hx - F(box2[0])) }, { "y", int64_t(hy - F(box2[1])) },
			{ "hit", arr({ int64_t(hx), int64_t(hy) }) }, { "normal", normal } });
}

void LabHard::step_arms(double) {
	const double lead = double(ARM_MOVE_MS) / 1000.0;
	const Array ids = arms.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		const Variant key = ids[i];
		const int64_t objid = I(key);
		Dictionary arm = arms[key];
		const double age = room_time - F(arm["start"]);
		if (age < 0.0) continue;
		Array poses = arm["poses"];
		while (!poses.is_empty() && F(Array(poses[0])[0]) <= age + EPS) {
			const Array pose = poses.pop_front();
			w_props(objid, kv({ { "POSE", I(pose[1]) } }));
		}
		double last = F(Array(Array(arm["points"])[Array(arm["points"]).size() - 1])[0]);
		if (age + EPS >= last) {
			if (!B(arm["landed"])) {
				arm["landed"] = true;
				land_spike(arm);
			}
			w_destroy(objid, "INTERNAL");
			arms.erase(key);
			continue;
		}
		if (room_time + EPS >= F(arm["next_move"])) {
			double aim = std::min(age + lead, last);
			arm_moving_wall_contact(arm, age, aim);
			last = F(Array(Array(arm["points"])[Array(arm["points"]).size() - 1])[0]);
			aim = std::min(aim, last);
			const Array at = arm_point(arm, aim);
			w_move_to(objid, std::round(F(at[0])), std::round(F(at[1])), std::max<int64_t>(1, roundi((aim - age) * 1000.0)));
			w_props(objid, kv({ { "FACING", I(at[2]) } }));
			arm["next_move"] = room_time + ARM_MOVE_STEP;
		} else if (room_time >= F(arm["expire"])) {
			w_destroy(objid, "INTERNAL");
			arms.erase(key);
		}
	}
}

void LabHard::land_spike(const Dictionary &arm) {
	const Variant anchor_v = arm.get("anchor", Variant());
	if (nil(anchor_v)) return;
	const Dictionary anchor = anchor_v;
	const Dictionary recipe = D(arm.get("recipe", Dictionary()));
	const Dictionary props = flat_ints(D(recipe.get("props", Dictionary())).duplicate(true));
	const int64_t objid = alloc();
	Dictionary wire = pack.wire_props("lab.brambled");
	wire["hitpoints"] = I(props.get("hitpoints", ADD_HITPOINTS));
	wire["lifetime"] = I(props.get("lifetime", 60000));
	for (const char *key : { "wmp", "hmp", "hitboxdamage" })
		if (!nil(props.get(key, Variant()))) wire[key] = I(props[key]);
	const double half_w = F(wire.get("wmp", 12800)) / 2.0, half_h = F(wire.get("hmp", 12800)) / 2.0;
	const Array hit = anchor["hit"];
	const int64_t left = roundi(F(hit[0]) - half_w), top = roundi(F(hit[1]) - half_h);
	wire["xmp"] = left;
	wire["ymp"] = top;
	const Array box = anchor["box"];
	// hung from the surface it struck, so it rides a moving crush wall
	wire["move"] = kv({ { "relativeto", kv({ { "objid", I(anchor["objid"]) } }) },
			{ "to", kv({ { "xmp", int64_t(double(left) - F(box[0])) }, { "ymp", int64_t(double(top) - F(box[1])) } }) } });
	w_create(objid, wire);
	w_anim(objid, 3, 396);
	adds[objid] = kv({ { "hp", I(wire["hitpoints"]) }, { "max", I(wire["hitpoints"]) }, { "expire", room_time + ADD_LIFETIME }, { "anchor", I(anchor["objid"]) } });
	spike_balls += 1;
}

void LabHard::step_adds(double) {
	const Array ids = adds.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		if (room_time >= F(Dictionary(adds[ids[i]])["expire"])) {
			w_destroy(I(ids[i]), "LIFETIME");
			adds.erase(ids[i]);
		}
	}
}

void LabHard::damage_add(int64_t objid, int64_t value) {
	const Variant v = adds.get(objid, Variant());
	if (nil(v)) return;
	Dictionary add = v;
	add["hp"] = I(add["hp"]) - value;
	if (I(add["hp"]) <= 0) {
		w_destroy(objid, "HITPOINTS");
		adds.erase(objid);
	} else {
		w_props(objid, kv({ { "HITPOINTS", I(add["hp"]) } }));
	}
}

// ------------------------------------------------------------------ claws

bool LabHard::wall_claw_idle(int64_t claw) {
	if (claw_states.has(claw) || F(claw_busy.get(claw, 0.0)) > room_time) return false;
	const Dictionary home = D(pack.tpl(claw).get("move", Dictionary()));
	const Variant root = D(home.get("relativeto", Dictionary())).get("objid", Variant());
	if (nil(root)) return false;
	const Variant track = motion->tracks.get(claw, Variant());
	const Dictionary mv = !nil(track) ? D(Dictionary(track)["move"]) : home;
	if (!veq(D(mv.get("relativeto", Dictionary())).get("objid", Variant()), root)) return false;
	if (F(D(mv.get("to", Dictionary())).get("dt", 0)) > 0) return false;
	const Array r = mpos(I(root), room_time);
	const Dictionary off = D(home.get("to", Dictionary()));
	return dist(mpos(claw, room_time), arr({ F(r[0]) + F(off.get("xmp", 0)), F(r[1]) + F(off.get("ymp", 0)) })) <= 5 * 256;
}

Array LabHard::idle_wall_claws() {
	const Ref<LabHardWallPullClock> clock = ctl->wall_clock;
	Array out;
	const Array bases = clock->wall_bases.values();
	for (int64_t i = 0; i < bases.size(); i++)
		if (clock->claws.has(bases[i]) && wall_claw_idle(I(clock->claws[bases[i]]))) out.push_back(I(clock->claws[bases[i]]));
	return out;
}

bool LabHard::wall_pull_waiting_for(int64_t claw) {
	if (!ctl.is_valid()) return false;
	const Ref<LabHardWallPullClock> clock = ctl->wall_clock;
	Dictionary pull_claws;
	const Array bases = clock->wall_bases.values();
	for (int64_t i = 0; i < bases.size(); i++)
		if (clock->claws.has(bases[i])) pull_claws[I(clock->claws[bases[i]])] = true;
	return pull_claws.has(claw) && (clock->waiting_for_claws || !pending_wall_groups.is_empty());
}

Dictionary LabHard::claw_policy() { return D(pack.attack_policy.get("claw", Dictionary())); }

void LabHard::claw_reserve_wall(int64_t claw, double home_at) { claw_ready[claw] = home_at + F(claw_policy().get("cooldown_s", 4.1)); }

// _claw_move: a uniform leg toward a centre point; only the outward leg sets facing
double LabHard::claw_move(int64_t claw, const Array &target_center, bool face) {
	const Dictionary props = pack.tpl(claw);
	const double half_w = F(props.get("wmp", 0)) / 2.0, half_h = F(props.get("hmp", 0)) / 2.0;
	const Array origin = mpos(claw, room_time);
	const double dx = F(target_center[0]) - (F(origin[0]) + half_w), dy = F(target_center[1]) - (F(origin[1]) + half_h);
	if (face && (std::fabs(dx) > 1 || std::fabs(dy) > 1)) w_props(claw, kv({ { "FACING", posmod(roundi(rad_to_deg(std::atan2(dy, dx))), 360) } }));
	const double top0 = F(target_center[0]) - half_w, top1 = F(target_center[1]) - half_h;
	const double seconds = std::max(0.001, vlen(top0 - F(origin[0]), top1 - F(origin[1])) / CLAW_SPED_MP_S);
	motion->schedule(room_time, claw, kv({ { "to", kv({ { "xmp", roundi(top0) }, { "ymp", roundi(top1) }, { "dt", roundi(seconds * 1000.0) } }) } }), false);
	return room_time + seconds;
}

void LabHard::step_claw_attacks() {
	const Dictionary policy = claw_policy();
	if (!B(policy.get("enabled", false)) || nil(player)) return;
	const double now = room_time;
	if (nil(claw_started)) claw_started = now;
	const Array states = claw_states.keys();
	for (int64_t i = 0; i < states.size(); i++) {
		const int64_t claw = I(states[i]);
		Dictionary state = claw_states[states[i]];
		if (now + EPS < F(state["due"])) continue;
		if (String(state["mode"]) == "warning") {
			state["mode"] = "out";
			state["due"] = claw_move(claw, state["target"], true);
			continue;
		}
		const Dictionary home = pack.tpl(claw)["move"];
		const int64_t root = I(Dictionary(home["relativeto"])["objid"]);
		const Array r = mpos(root, now);
		const Dictionary to = D(home.get("to", Dictionary()));
		const Dictionary props = pack.tpl(claw);
		const double half_w = F(props.get("wmp", 0)) / 2.0, half_h = F(props.get("hmp", 0)) / 2.0;
		const Array target_top = arr({ F(r[0]) + F(to.get("xmp", 0)), F(r[1]) + F(to.get("ymp", 0)) });
		const Array origin = mpos(claw, now);
		if (dist(origin, target_top) <= 5 * 256) {
			Dictionary persistent;
			const Array keys = to.keys();
			for (int64_t k = 0; k < keys.size(); k++)
				if (String(keys[k]) != "dt") persistent[keys[k]] = to[keys[k]];
			Dictionary settled = home.duplicate(true);
			settled["to"] = persistent;
			motion->schedule(now, claw, settled, false);
			w_props(claw, kv({ { "FACING", I(props.get("facing", 0)) } }));
			claw_ready[claw] = now + F(policy.get("cooldown_s", 4.1));
			claw_busy[claw] = now;
			claw_states.erase(claw);
		} else {
			const double arrival = claw_move(claw, arr({ F(target_top[0]) + half_w, F(target_top[1]) + half_h }), false);
			state["mode"] = "back";
			state["due"] = std::min(arrival, now + F(policy.get("return_scan_interval_s", 0.15)));
		}
	}
	if (now < claw_scan_at) return;
	claw_scan_at = now + F(policy.get("scan_interval_s", 0.05));
	if (now - F(claw_started) < F(policy.get("initial_delay_s", 2.52))) return;
	const double reach = F(policy.get("max_reach_mp", 140000));
	const double lag = F(policy.get("target_history_s", 0.3));
	const double half_angle = F(policy.get("telegraph_half_angle_deg", 70.0));
	const Array claw_list = A(policy.get("claw_ids", Array()));
	for (int64_t i = 0; i < claw_list.size(); i++) {
		const int64_t claw = I(claw_list[i]);
		if (wall_pull_waiting_for(claw)) continue;
		if (claw_states.has(claw) || F(claw_ready.get(claw, 0.0)) > now || F(claw_busy.get(claw, 0.0)) > now) continue;
		const Dictionary props = pack.tpl(claw);
		const Dictionary home = D(props.get("move", Dictionary()));
		const Variant root = D(home.get("relativeto", Dictionary())).get("objid", Variant());
		if (nil(root)) continue;
		const Array r = mpos(I(root), now);
		const double rx = F(r[0]) + F(props.get("wmp", 0)) / 2.0, ry = F(r[1]) + F(props.get("hmp", 0)) / 2.0;
		const double rest = F(props.get("facing", 0));
		Array eligible;
		for (int64_t p = 0; p < players_now.size(); p++) {
			const Variant point = lagged_player_center(lag, players_now[p]);
			if (nil(point) || dist(point, boss_center()) > reach) continue;
			const Array pt = point;
			const double bearing = fposmod(rad_to_deg(std::atan2(F(pt[1]) - ry, F(pt[0]) - rx)), 360.0);
			const double error = fposmod(bearing - rest + 180.0, 360.0) - 180.0;
			if (I(root) == 143 || std::fabs(error) <= half_angle) eligible.push_back(players_now[p]);
		}
		const Variant chosen = nearest(eligible, arr({ rx, ry }));
		if (nil(chosen)) continue;
		const Array target = lagged_player_center(lag, chosen);
		const double angle = fposmod(rad_to_deg(std::atan2(F(target[1]) - ry, F(target[0]) - rx)), 360.0);
		const double delta = fposmod(angle - rest + 180.0, 360.0) - 180.0;
		if (I(root) != 143 && std::fabs(delta) > half_angle) continue;
		motion->cancel(claw);
		w_props(claw, kv({ { "FACING", posmod(roundi(angle), 360) } }));
		w_anim(claw, 1, 1122);
		claw_states[claw] = kv({ { "mode", "warning" }, { "target", arr({ F(target[0]), F(target[1]) }) }, { "due", now + F(policy.get("telegraph_s", 1.025)) } });
		claw_busy[claw] = INF;
	}
}

// ------------------------------------------------------------------ wall pulls

String LabHard::group_key_of(const Dictionary &event) const {
	return event.get("phase_index", Variant()).stringify() + "|" + event.get("wall_group", event.get("group_at", Variant())).stringify() + "|" +
			event.get("loop", 0).stringify();
}

void LabHard::queue_wall_pull(const Dictionary &event) {
	const String key = group_key_of(event);
	if (!pending_wall_groups.has(key)) pending_wall_groups[key] = Array();
	Array(pending_wall_groups[key]).push_back(event);
}

void LabHard::step_pending_wall_groups() {
	const Array keys = pending_wall_groups.keys();
	for (int64_t k = 0; k < keys.size(); k++) {
		const Array rows = pending_wall_groups[keys[k]];
		const Dictionary first = rows[0];
		const Array walls = first.get("group_walls", first.get("walls", arr({ first.get("wall", Variant()) })));
		const int64_t expected = walls.size();
		bool all_idle = true;
		for (int64_t i = 0; i < rows.size(); i++)
			if (!wall_claw_idle(I(Dictionary(rows[i])["claw"]))) all_idle = false;
		if (rows.size() != expected || !all_idle) continue;
		pending_wall_groups.erase(keys[k]);
		for (int64_t i = 0; i < rows.size(); i++) emit_wall_pull(rows[i]);
	}
}

void LabHard::emit_wall_pull(const Dictionary &event) {
	if (!event.has("moves")) return;
	const int64_t claw = I(event["claw"]);
	const int64_t wall = I(event["wall"]);
	const Dictionary claw_home = D(event.get("claw_home", Dictionary()));
	const int64_t root = I(D(claw_home.get("relativeto", Dictionary())).get("objid", 0));
	const Dictionary home = pack.tpl(wall);
	const Array wp = mpos(wall, room_time);
	const double wall_x = F(wp[0]), wall_y = F(wp[1]);
	const Array normal = wall_normal(home, pack.play_bounds());
	const int64_t nx = I(normal[0]), ny = I(normal[1]);
	const Array cp = mpos(claw, room_time);
	const int64_t cx0 = roundi(F(cp[0])), cy0 = roundi(F(cp[1]));
	int64_t attach_x, attach_y;
	if (nx != 0) {
		attach_x = int64_t(wall_x + (nx > 0 ? F(home["wmp"]) : 0.0));
		attach_y = cy0;
	} else {
		attach_x = cx0;
		attach_y = int64_t(wall_y + (ny > 0 ? F(home["hmp"]) : 0.0));
	}
	const Dictionary boss = pack.tpl(pack.boss_objid);
	const double edge_x = F(boss_pos[0]) + (nx < 0 ? F(boss["wmp"]) : 0.0);
	const double edge_y = F(boss_pos[1]) + (ny < 0 ? F(boss["hmp"]) : 0.0);
	const double face = nx != 0 ? (wall_x + (nx > 0 ? F(home["wmp"]) : 0.0)) : (wall_y + (ny > 0 ? F(home["hmp"]) : 0.0));
	const double edge = nx != 0 ? edge_x : edge_y;
	const int64_t sign = nx != 0 ? nx : ny;
	const double initial_gap = (edge - face) * double(sign);
	const double measured = F(event.get("measured_gap_mp", 280 * 256));
	const bool near = 0.0 < initial_gap && initial_gap <= WALL_NEAR_RANGE_PX * 256;
	const double minimum = near ? WALL_NEAR_GAP_PX : WALL_MIN_GAP_PX;
	const double gap = std::max(minimum * 256, std::min(measured, WALL_FAR_GAP_CAP_PX * 256));
	const double depth = (edge - face) * double(sign) - gap;
	int64_t pull_x, pull_y;
	if (nx != 0) {
		pull_x = attach_x + roundi(depth * double(nx));
		pull_y = attach_y;
	} else {
		pull_x = attach_x;
		pull_y = attach_y + roundi(depth * double(ny));
	}
	const double drag_distance = std::fabs(depth);
	const double reach_distance = dist(arr({ attach_x, attach_y }), cp);
	const Array b = root != 0 ? mpos(root, room_time) : cp;
	const Dictionary rest_to = D(claw_home.get("to", Dictionary()));
	const double rest_x = F(b[0]) + F(rest_to.get("xmp", 0)), rest_y = F(b[1]) + F(rest_to.get("ymp", 0));
	const double start = room_time + F(event.get("anim_lead_s", CLAW_TELEGRAPH_S));
	const double reach_duration = std::max(WALL_MIN_MOVE_S, reach_distance / CLAW_REACH_MP_S);
	const double drag_duration = std::max(WALL_MIN_MOVE_S, drag_distance / CLAW_DRAG_MP_S);
	const double link_at = start + reach_duration + WALL_LINK_DELAY_S;
	const double drag_done = link_at + drag_duration;
	const double retract_duration = std::max(WALL_MIN_MOVE_S, dist(arr({ rest_x, rest_y }), arr({ pull_x, pull_y })) / CLAW_SPED_MP_S);
	const double retract_done = drag_done + retract_duration;
	const String group_key = group_key_of(event);
	const bool interactive = B(event.get("interactive", false));
	Variant group_v = wall_groups.get(group_key, Variant());
	if (nil(group_v)) {
		group_v = kv({ { "start", room_time }, { "home_at", interactive ? 0.0 : room_time + F(event.get("group_duration_s", 22.0)) }, { "members", Array() } });
		wall_groups[group_key] = group_v;
	}
	Dictionary group = group_v;
	const double previous_home = F(group["home_at"]);
	const double wall_home_at = std::max(previous_home, retract_done + (interactive ? F(event.get("hold_after_hands_home_s", 0)) : 0.0));
	if (wall_home_at > previous_home) {
		group["home_at"] = wall_home_at;
		const Array members = group["members"];
		for (int64_t m = 0; m < members.size(); m++) {
			Dictionary member = members[m];
			const double shift = wall_home_at - F(member["home_at"]);
			motion->retime(I(member["wall"]), F(member["home_at"]), wall_home_at);
			const double old = F(member["home_at"]);
			for (int64_t s = 0; s < pending_shakes.size(); s++) {
				Array sh = pending_shakes[s];
				if (std::fabs(F(sh[0]) - old) < 1e-8 && I(sh[1]) == 6) sh[0] = F(sh[0]) + shift;
			}
			member["home_at"] = wall_home_at;
			member["home_done"] = F(member["home_done"]) + shift;
		}
	}
	const double wall_home_duration = std::max(WALL_MIN_MOVE_S,
			vlen(wall_x + depth * double(nx) - F(home["xmp"]), wall_y + depth * double(ny) - F(home["ymp"])) / WALL_RETURN_SPED_MP_S);
	const double wall_home_done = wall_home_at + wall_home_duration;
	Array keep_steps;
	for (int64_t i = 0; i < claw_steps.size(); i++)
		if (I(Dictionary(claw_steps[i])["claw"]) != claw) keep_steps.push_back(claw_steps[i]);
	claw_steps = keep_steps;
	Array keep_facings;
	for (int64_t i = 0; i < claw_facings.size(); i++)
		if (I(Array(claw_facings[i])[1]) != claw) keep_facings.push_back(claw_facings[i]);
	claw_facings = keep_facings;
	motion->cancel(claw);
	motion->cancel(wall);
	claw_busy[claw] = retract_done + 0.05;
	claw_reserve_wall(claw, retract_done);
	const int64_t phase_index = ctl->machine->index;
	const double body_release_at = phase_index == 1 ? drag_done : wall_home_at;
	wall_pull_busy_until = std::max(wall_pull_busy_until, body_release_at);
	wall_hold_until = std::max(wall_hold_until, wall_home_done);
	const int64_t facing = posmod(roundi(rad_to_deg(std::atan2(double(attach_y - cy0), double(attach_x - cx0)))), 360);
	w_anim(claw, 1, 1122);
	claw_facings.push_back(arr({ room_time, claw, facing }));
	claw_facings.push_back(arr({ retract_done, claw, posmod(I(pack.tpl(claw).get("facing", 0)), 360) }));
	motion->schedule(start, claw, kv({ { "to", kv({ { "xmp", attach_x }, { "ymp", attach_y }, { "dt", roundi(reach_duration * 1000.0) } }) } }), false);
	motion->schedule(link_at, wall,
			kv({ { "to", kv({ { "xmp", roundi(wall_x + depth * double(nx)) }, { "ymp", roundi(wall_y + depth * double(ny)) },
								 { "dt", roundi(drag_duration * 1000.0) } }) } }),
			false);
	motion->schedule(link_at, claw, kv({ { "to", kv({ { "xmp", pull_x }, { "ymp", pull_y }, { "dt", roundi(drag_duration * 1000.0) } }) } }), false);
	motion->schedule(drag_done, claw,
			kv({ { "relativeto", kv({ { "objid", root } }) },
					{ "to", kv({ { "xmp", I(rest_to.get("xmp", 0)) }, { "ymp", I(rest_to.get("ymp", 0)) }, { "dt", roundi(retract_duration * 1000.0) } }) } }),
			false);
	motion->schedule(retract_done, claw, Dictionary(pack.tpl(claw)["move"]).duplicate(true), false);
	motion->schedule(wall_home_at, wall,
			kv({ { "to", kv({ { "xmp", I(home["xmp"]) }, { "ymp", I(home["ymp"]) }, { "dt", roundi(wall_home_duration * 1000.0) } }) } }), false);
	queue_shake(link_at, 16, 500);
	queue_shake(link_at, 3, roundi(drag_duration * 1000.0));
	queue_shake(wall_home_at, 6, 1000);
	ctl->note_wall_hold(wall_home_done - fight_room_start, wall_home_at - fight_room_start);
	Dictionary live_plan = event.duplicate(true);
	live_plan["attach_at"] = link_at - fight_room_start;
	live_plan["drag_at"] = link_at - fight_room_start;
	live_plan["freeze_at"] = drag_done - fight_room_start;
	live_plan["home_at"] = wall_home_at - fight_room_start;
	ctl->gas->note_wall_pull(live_plan, phase_index);
	ctl->special_gas->note_wall_pull(live_plan, phase_index, Variant(rng));
	ctl->rings->note_wall_pull(live_plan, phase_index);
	const Array births = A(event.get("seekers", Array()));
	double first_birth = INF;
	for (int64_t i = 0; i < births.size(); i++) first_birth = std::min(first_birth, F(Dictionary(births[i]).get("delay_s", 0.0)));
	if (births.is_empty()) first_birth = 0.0;
	double batch_span = 0.0;
	for (int64_t i = 0; i < births.size(); i++) batch_span = std::max(batch_span, F(Dictionary(births[i]).get("delay_s", 0.0)) - first_birth);
	const double birth_scale = batch_span > 0.0 ? std::min(1.0, drag_duration / batch_span) : 1.0;
	for (int64_t i = 0; i < births.size(); i++) {
		const Dictionary seeker = births[i];
		const double when = link_at + (F(seeker.get("delay_s", 0.0)) - first_birth) * birth_scale;
		Dictionary row = seeker.duplicate(true);
		row["arm_base"] = root;
		row["arm_claw"] = claw;
		row["arm_segment"] = int64_t(0);
		pending_seekers.push_back(arr({ std::max(link_at, when), row }));
	}
	Array(group["members"]).push_back(kv({ { "wall", wall }, { "claw", claw }, { "home_at", wall_home_at }, { "home_done", wall_home_done } }));
}

void LabHard::step_motion(double) {
	const double now = room_time;
	Array due_steps, keep;
	for (int64_t i = 0; i < claw_steps.size(); i++) {
		const Dictionary row = claw_steps[i];
		if (F(row["at"]) <= now + EPS && now - F(row["at"]) <= 0.25) due_steps.push_back(row);
		else if (F(row["at"]) > now) keep.push_back(row);
	}
	claw_steps = keep;
	for (int64_t i = 0; i < due_steps.size(); i++) {
		const Dictionary row = due_steps[i];
		const Array rest = row.get("rest", arr({ 0.0, 0.0 }));
		const double tx = F(boss_pos[0]) + F(rest[0]) + F(row.get("dx", 0.0));
		const double ty = F(boss_pos[1]) + F(rest[1]) + F(row.get("dy", 0.0));
		const Array c = mpos(I(row["claw"]), now);
		motion->schedule(now, I(row["claw"]),
				kv({ { "to", kv({ { "xmp", int64_t(tx) }, { "ymp", int64_t(ty) },
									 { "dt", std::max<int64_t>(1, roundi(vlen(tx - F(c[0]), ty - F(c[1])) / CLAW_SPED_MP_S * 1000.0)) } }) } }),
				false);
		if (!nil(row.get("facing", Variant()))) w_props(I(row["claw"]), kv({ { "FACING", I(row["facing"]) } }));
	}
	Array keep_f;
	for (int64_t i = 0; i < claw_facings.size(); i++) {
		const Array f = claw_facings[i];
		if (F(f[0]) <= now + EPS && now - F(f[0]) <= 0.25) w_props(I(f[1]), kv({ { "FACING", I(f[2]) } }));
		else if (F(f[0]) > now) keep_f.push_back(f);
	}
	claw_facings = keep_f;
	const Array due = motion->due(room_time);
	for (int64_t i = 0; i < due.size(); i++) {
		const Array pr = due[i];
		const int64_t oid = I(pr[0]);
		const Variant mv = pr[1];
		if (nil(mv)) {
			const Array at = mpos(oid, room_time);
			w_props(oid, kv({ { "MOVE", kv({ { "to", kv({ { "xmp", roundi(F(at[0])) }, { "ymp", roundi(F(at[1])) }, { "dt", int64_t(0) } }) } }) } }));
		} else {
			w_props(oid, kv({ { "MOVE", Dictionary(mv).duplicate(true) } }));
		}
	}
	Array keep_s;
	for (int64_t i = 0; i < pending_seekers.size(); i++) {
		const Array pr = pending_seekers[i];
		if (F(pr[0]) <= now + EPS) spawn_seeker_wave(pr[1]);
		else keep_s.push_back(pr);
	}
	pending_seekers = keep_s;
}

// ------------------------------------------------------------------ seekers

void LabHard::spawn_seeker_wave(const Dictionary &event) {
	Dictionary props = flat_ints(D(event.get("props", Dictionary())).duplicate(true));
	Variant origin;
	const int64_t segment = I(event.get("arm_segment", 0));
	if (segment != 0 && !pack.tpl(segment).is_empty()) origin = mpos(segment, room_time);
	const Variant claw = event.get("arm_claw", event.get("claw", Variant()));
	if (nil(origin) && !nil(claw) && pack.claw_ids.has(I(claw))) {
		const Array tip = mpos(I(claw), room_time);
		const int64_t base = I(event.get("arm_base", 0));
		if (base != 0) {
			const Array s = mpos(base, room_time);
			const double f = F(event.get("arm_fraction", 0.5));
			origin = arr({ F(s[0]) + (F(tip[0]) - F(s[0])) * f, F(s[1]) + (F(tip[1]) - F(s[1])) * f });
		} else {
			origin = tip;
		}
	}
	if (!nil(origin)) {
		props["xmp"] = roundi(F(Array(origin)[0]));
		props["ymp"] = roundi(F(Array(origin)[1]));
	}
	const int64_t objid = alloc();
	Dictionary wire = pack.wire_props("lab.seeker");
	const Array keys = props.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		const String key = keys[i];
		if (key == "vid" || key == "ownertype" || key == "blocktype" || key == "removetype") continue;
		wire[keys[i]] = props[keys[i]];
	}
	wire["hitpoints"] = I(props.get("hitpoints", SEEKER_HITPOINTS));
	wire["damage"] = I(props.get("damage", SBULLET_DAMAGE));
	w_create(objid, wire);
	w_sound(objid, "lab.seekerc");
	w_anim(objid, 1, 792);
	const Dictionary seeker_rules = D(pack.add_mechanics.get("seeker", Dictionary()));
	seekers[objid] = kv({ { "hp", I(wire["hitpoints"]) }, { "max", I(wire["hitpoints"]) }, { "x", F(props.get("xmp", 0)) }, { "y", F(props.get("ymp", 0)) },
			{ "next_move", room_time },
			{ "next_shot", room_time + F(event.get("first_shot_delay_s", seeker_rules.get("first_shot_delay_s", SEEKER_FIRE_DELAY))) },
			{ "period", F(event.get("shot_period_s", seeker_rules.get("shot_period_s", SEEKER_FIRE_PERIOD))) }, { "mode", "approach" },
			{ "pause_until", 0.0 }, { "last_shot", -999.0 }, { "wmp", F(wire.get("wmp", 12288)) }, { "hmp", F(wire.get("hmp", 12288)) } });
}

void LabHard::step_seekers(double dt) {
	const Array bounds = pack.play_bounds();
	const double margin = 1024.0;
	const Dictionary policy = D(pack.seeker_policy.get("fit", Dictionary()));
	const Dictionary recoil = D(pack.seeker_policy.get("fire_recoil", Dictionary()));
	const bool recoil_enabled = B(recoil.get("enabled", false));
	const Array ids = seekers.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		const int64_t objid = I(ids[i]);
		Dictionary s = seekers[ids[i]];
		const double w = F(s["wmp"]), h = F(s["hmp"]);
		const Variant target_v = nearest(players_now, arr({ F(s["x"]) + w / 2.0, F(s["y"]) + h / 2.0 }));
		if (nil(target_v)) continue;
		const Dictionary target_player = target_v;
		const Array tc = target_player["center"];
		const double px = F(tc[0]), py = F(tc[1]);
		double dx = px - F(s["x"]) - w / 2.0, dy = py - F(s["y"]) - h / 2.0;
		double d = vlen(dx, dy);
		if (d < 1.0) {
			dx = 1.0;
			dy = 0.0;
			d = 1.0;
		}
		while (room_time + EPS >= F(s["next_shot"])) {
			s["next_shot"] = F(s["next_shot"]) + F(s["period"]);
			s["last_shot"] = room_time;
			w_anim(objid, 2, 1782);
			spawn_seeker_bullet(s, px, py);
			if (recoil_enabled) {
				Variant t = lagged_player_center(F(recoil.get("target_history_s", 0.5)), target_player);
				if (nil(t)) t = arr({ px, py });
				const double rx = F(Array(t)[0]) - F(s["x"]) - w / 2.0, ry = F(Array(t)[1]) - F(s["y"]) - h / 2.0;
				const double component = F(recoil.get("component_speed_mp_s", 20000));
				s["mode"] = "fire_recoil";
				s["recoil_velocity"] = arr({ rx >= 0 ? -component : component, ry >= 0 ? -component : component });
				s["recoil_until"] = room_time + F(recoil.get("duration_s", 0.56));
				s["pause_until"] = 0.0;
				s["next_move"] = std::min(F(s["next_move"]), room_time);
			}
		}
		double vx = 0.0, vy = 0.0;
		if (String(s["mode"]) == "fire_recoil" && room_time < F(s["recoil_until"])) {
			const double remaining = std::min(dt, F(s["recoil_until"]) - room_time);
			const Array rv = s["recoil_velocity"];
			vx = F(rv[0]) * remaining;
			vy = F(rv[1]) * remaining;
		} else if (room_time >= F(s.get("pause_until", 0.0))) {
			if (String(s["mode"]) == "retreat") {
				const double step_len = std::min(F(s["retreat_left"]), F(policy.get("retreat_speed_mp_s", 83200)) * dt);
				const Array dir = s["retreat_dir"];
				vx = F(dir[0]) * step_len;
				vy = F(dir[1]) * step_len;
				s["retreat_left"] = F(s["retreat_left"]) - step_len;
				if (F(s["retreat_left"]) <= 1 || room_time >= F(s["retreat_end"]) || d >= F(policy.get("retreat_clear_mp", 300 * 256))) {
					s["mode"] = "pause";
					s["pause_until"] = room_time + F(policy.get("pause_s", 0.16));
				}
			} else if (d <= F(policy.get("retreat_trigger_mp", 200 * 256)) + 1) {
				s["mode"] = "retreat";
				s["retreat_dir"] = arr({ -dx / d, -dy / d });
				s["retreat_left"] = F(policy.get("max_retreat_distance_mp", 150 * 256));
				s["retreat_end"] = room_time + F(policy.get("max_retreat_duration_s", 0.65));
			} else {
				s["mode"] = "approach";
				double speed = F(policy.get("approach_speed_mp_s", SEEKER_SPED));
				if (!recoil_enabled && ((F(s["next_shot"]) - 0.10 <= room_time && room_time <= F(s["next_shot"])) ||
											   room_time - F(s.get("last_shot", -999.0)) < F(policy.get("fire_slow_window_s", 0.55))))
					speed = F(policy.get("slow_speed_mp_s", 28000));
				const double step_len2 = std::min(speed * dt, std::max(0.0, d - F(policy.get("retreat_trigger_mp", 200 * 256))));
				vx = dx / d * step_len2;
				vy = dy / d * step_len2;
			}
		}
		s["x"] = std::min(std::max(F(s["x"]) + vx, F(bounds[0]) + margin), F(bounds[2]) - w - margin);
		s["y"] = std::min(std::max(F(s["y"]) + vy, F(bounds[1]) + margin), F(bounds[3]) - h - margin);
		push_seeker_out_of_walls(s);
		if (room_time + EPS >= F(s["next_move"])) {
			const Array target = arr({ int64_t(F(s["x"])), int64_t(F(s["y"])) });
			const Variant sent = s.get("sent_pose", Variant());
			if (nil(sent) || !(Array(sent) == target)) {
				w_move_to(objid, F(target[0]), F(target[1]), SEEKER_MOVE_MS);
				s["sent_pose"] = target;
			}
			s["next_move"] = room_time + SEEKER_MOVE_STEP;
		}
	}
}

void LabHard::push_seeker_out_of_walls(Dictionary s) {
	const double w = F(s["wmp"]), h = F(s["hmp"]);
	const Array walls = terrain_groups()[1];
	for (int64_t i = 0; i < walls.size(); i++) {
		const Array box = Array(walls[i])[1];
		const double left = F(s["x"]), top = F(s["y"]);
		if (left + w <= F(box[0]) || left >= F(box[2]) || top + h <= F(box[1]) || top >= F(box[3])) continue;
		const double options[4] = { left + w - F(box[0]), F(box[2]) - left, top + h - F(box[1]), F(box[3]) - top };
		int best = 0;
		for (int o = 0; o < 4; o++)
			if (options[o] < options[best]) best = o;
		switch (best) {
			case 0: s["x"] = F(box[0]) - w; break;
			case 1: s["x"] = box[2]; break;
			case 2: s["y"] = F(box[1]) - h; break;
			default: s["y"] = box[3]; break;
		}
	}
}

void LabHard::spawn_seeker_bullet(Dictionary s, double px, double py) {
	const double angle = rad_to_deg(std::atan2(py - F(s["y"]), px - F(s["x"])));
	const int64_t objid = alloc();
	Dictionary props = pack.wire_props("lab.sbullet");
	props["xmp"] = int64_t(F(s["x"]));
	props["ymp"] = int64_t(F(s["y"]));
	props["facing"] = posmod(int64_t(angle), 360);
	props["damage"] = SBULLET_DAMAGE;
	w_create(objid, props);
	w_sound(objid, "lab.bullet");
	const double r = deg_to_rad(angle);
	bullets[objid] = kv({ { "x", s["x"] }, { "y", s["y"] }, { "vx", std::cos(r) * SBULLET_SPED }, { "vy", std::sin(r) * SBULLET_SPED }, { "born", room_time },
			{ "next_move", room_time }, { "lifetime", SBULLET_LIFETIME }, { "spike", false } });
	seeker_shots += 1;
}

void LabHard::damage_seeker(int64_t objid, int64_t value) {
	const Variant v = seekers.get(objid, Variant());
	if (nil(v)) return;
	Dictionary s = v;
	s["hp"] = I(s["hp"]) - value;
	if (I(s["hp"]) <= 0) {
		w_destroy(objid, "HITPOINTS");
		seekers.erase(objid);
		supply_at(F(s["x"]) + F(s["wmp"]) / 2.0, F(s["y"]) + F(s["hmp"]) / 2.0);
	} else {
		w_props(objid, kv({ { "HITPOINTS", I(s["hp"]) } }));
	}
}

// ------------------------------------------------------------------ gas

void LabHard::begin_gas(const Dictionary &event) {
	anim(String(event.get("anim", "SHOOT3")));
	const Array c = boss_center();
	const Variant wall = !nil(gas_wall_choice) ? gas_wall_choice : event.get("wall", Variant());
	String axis = String(event.get("axis", "horizontal"));
	if (!nil(wall) && pack.wall_ids.has(I(wall))) axis = I(wall_normal(pack.tpl(I(wall)), pack.play_bounds())[0]) != 0 ? "vertical" : "horizontal";
	gas = kv({ { "active", true }, { "axis", axis }, { "origin", c }, { "cell_mp", F(event.get("cell_mp", 40960)) }, { "lifetime_s", F(event.get("lifetime_s", 1.0)) },
			{ "fronts", Array() } });
}

void LabHard::emit_gas_wave(const Dictionary &event) {
	if (nil(gas)) begin_gas(event);
	Dictionary g = gas;
	const Array origin = boss_center();
	g["origin"] = origin;
	const Dictionary wire = pack.line_gas;
	const Array trail = wire.get("trail", arr({ kv({ { "delay_s", 0.204 }, { "offset_mp", int64_t(56576) } }) }));
	for (int64_t direction : { int64_t(-1), int64_t(1) }) {
		const double core_offset = double(direction) * F(wire.get("first_core_offset_mp", 36096));
		const String axis = g["axis"];
		const double cx = F(origin[0]) + (axis == "horizontal" ? core_offset : 0.0);
		const double cy = F(origin[1]) + (axis == "vertical" ? core_offset : 0.0);
		const double delay = F(Dictionary(trail[0])["delay_s"]);
		const int64_t core = spawn_blaser(cx - 20480, cy - 20480, -1, delay);
		gas_cores[core] = room_time + delay;
		Array(g["fronts"]).push_back(kv({ { "origin", origin }, { "dir", direction }, { "born", room_time }, { "index", int64_t(0) }, { "trail", trail }, { "sound", true } }));
	}
}

void LabHard::stop_gas() {
	if (!nil(gas)) {
		Dictionary g = gas;
		g["active"] = false;
		g["fronts"] = Array();
	}
	gas_wall_choice = Variant();
}

// _spawn_blaser: a gas cell; damage < 0 is a harmless core
int64_t LabHard::spawn_blaser(double x, double y, int64_t damage, double lifetime) {
	const int64_t objid = alloc();
	Dictionary props = pack.wire_props("lab.blaser");
	props["xmp"] = roundi(x);
	props["ymp"] = roundi(y);
	props["wmp"] = int64_t(40960);
	props["hmp"] = int64_t(40960);
	props["ownertype"] = int64_t(2);
	if (damage < 0) {
		props.erase("damage");
		props.erase("lifetime");
		props.erase("ownertype");
	} else {
		props["damage"] = damage;
		props["lifetime"] = int64_t(std::max(1.0, lifetime * 1000.0));
	}
	w_create(objid, props);
	blasers[objid] = room_time + lifetime;
	return objid;
}

void LabHard::step_gas(double) {
	if (nil(gas) || !B(Dictionary(gas).get("active", false))) return;
	Dictionary g = gas;
	const Array bounds = pack.play_bounds();
	const double half = F(g["cell_mp"]) / 2.0;
	const String axis = g["axis"];
	Array keep;
	const Array fronts = g["fronts"];
	for (int64_t fi = 0; fi < fronts.size(); fi++) {
		Dictionary front = fronts[fi];
		const Array forigin = front["origin"];
		const double ox = F(forigin[0]), oy = F(forigin[1]);
		const Array trail = front["trail"];
		bool done = false;
		while (true) {
			const int64_t i = I(front["index"]);
			Dictionary entry;
			if (i < trail.size()) {
				entry = trail[i];
			} else {
				const int64_t extra = i - trail.size() + 1;
				const Dictionary tail = trail[trail.size() - 1];
				entry = kv({ { "delay_s", F(tail["delay_s"]) + double(extra) * 0.225 }, { "offset_mp", F(tail["offset_mp"]) + double(extra) * 20480 } });
			}
			if (F(front["born"]) + F(entry["delay_s"]) > room_time + EPS) break;
			const double offset = double(I(front["dir"])) * F(entry["offset_mp"]);
			double x, y;
			if (axis == "horizontal") {
				x = ox + offset - half;
				y = oy - half;
			} else {
				x = ox - half;
				y = oy + offset - half;
			}
			const int64_t objid = spawn_blaser(x, y, 30, F(g["lifetime_s"]));
			if (B(front["sound"])) {
				w_sound(objid, "lab.blaser");
				front["sound"] = false;
			}
			front["index"] = i + 1;
			bool outside;
			if (axis == "horizontal") outside = !(F(bounds[0]) - half <= x && x <= F(bounds[2]) + half);
			else outside = !(F(bounds[1]) - half <= y && y <= F(bounds[3]) + half);
			if (outside) {
				done = true;
				break;
			}
		}
		if (!done) keep.push_back(front);
	}
	g["fronts"] = keep;
}

void LabHard::spawn_special_gas_core(double life_s) {
	const Array c = boss_center();
	special_gas_origin = c;
	const int64_t objid = spawn_blaser(F(c[0]) - 20480, F(c[1]) - 20480, -1, life_s);
	gas_cores[objid] = room_time + life_s;
}

void LabHard::spawn_special_gas_ring(const Dictionary &event) {
	const Array origin = !nil(special_gas_origin) ? Array(special_gas_origin) : boss_center();
	const Array offsets = A(event.get("offsets", Array()));
	for (int64_t index = 0; index < offsets.size(); index++) {
		const Array off = offsets[index];
		const int64_t objid = spawn_blaser(F(origin[0]) + F(off[0]) - 20480, F(origin[1]) + F(off[1]) - 20480, 30, 1.0);
		if (index == 0 && !nil(event.get("sound", Variant()))) w_sound(objid, String(event["sound"]));
	}
}

void LabHard::step_blasers(double) {
	const Array ids = blasers.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		if (room_time >= F(blasers[ids[i]])) {
			w_destroy(I(ids[i]), gas_cores.has(ids[i]) ? "INTERNAL" : "LIFETIME");
			blasers.erase(ids[i]);
			gas_cores.erase(ids[i]);
		}
	}
}

// ------------------------------------------------------------------ the body

// _clamp_boss_to_walls: the body inside the fixed walls and the crush walls'
// faces, over the next 50 ms leg too
bool LabHard::clamp_boss_to_walls() {
	const Array play = pack.play_bounds();
	double bounds[4] = { F(play[0]), F(play[1]), F(play[2]), F(play[3]) };
	const Array fixed = pack.object_ids("lab.wall");
	for (int64_t i = 0; i < fixed.size(); i++) {
		const Dictionary props = pack.tpl(I(fixed[i]));
		const Array n = wall_normal(props, play);
		if (I(n[0]) > 0) bounds[0] = std::max(bounds[0], F(props["xmp"]) + F(props["wmp"]));
		else if (I(n[0]) < 0) bounds[2] = std::min(bounds[2], F(props["xmp"]));
		else if (I(n[1]) > 0) bounds[1] = std::max(bounds[1], F(props["ymp"]) + F(props["hmp"]));
		else bounds[3] = std::min(bounds[3], F(props["ymp"]));
	}
	const double until = room_time + double(BOSS_MOVE_MS) / 1000.0;
	for (int64_t i = 0; i < pack.wall_ids.size(); i++) {
		const int64_t wall = I(pack.wall_ids[i]);
		const Dictionary props2 = pack.tpl(wall);
		const Array n2 = wall_normal(props2, play);
		Dictionary times;
		times[room_time] = true;
		times[until] = true;
		const Array queue = motion->queue;
		for (int64_t q = 0; q < queue.size(); q++) {
			const Array row = queue[q];
			if (I(row[2]) != wall) continue;
			const double end = !nil(row[3]) ? F(row[0]) + F(D(Dictionary(row[3]).get("to", Dictionary())).get("dt", 0)) / 1000.0 : F(row[0]);
			for (double t : { F(row[0]), end })
				if (room_time <= t && t <= until) times[t] = true;
		}
		const Array whens = times.keys();
		for (int64_t k = 0; k < whens.size(); k++) {
			const Array at = motion->projected_position(wall, F(whens[k]));
			if (I(n2[0]) > 0) bounds[0] = std::max(bounds[0], F(at[0]) + F(props2["wmp"]));
			else if (I(n2[0]) < 0) bounds[2] = std::min(bounds[2], F(at[0]));
			else if (I(n2[1]) > 0) bounds[1] = std::max(bounds[1], F(at[1]) + F(props2["hmp"]));
			else bounds[3] = std::min(bounds[3], F(at[1]));
		}
	}
	const Dictionary body = pack.tpl(pack.boss_objid);
	bool changed = false;
	for (int axis = 0; axis < 2; axis++) {
		const double lower = std::ceil(bounds[axis]);
		const double upper = std::floor(bounds[axis + 2] - F(axis == 0 ? body["wmp"] : body["hmp"]));
		const double clipped = std::max(lower, std::min(upper, F(boss_pos[axis])));
		if (clipped != F(boss_pos[axis])) {
			boss_vel[axis] = 0.0;
			changed = true;
		}
		boss_pos[axis] = clipped;
	}
	return changed;
}

double LabHard::boss_speed_mp_s(int64_t index) {
	const Array specs = A(pack.phase_doc.get("phases", Array()));
	if (index >= 0 && index < specs.size()) {
		const Variant row = D(specs[index]).get("boss_speed", Variant());
		if (row.get_type() == Variant::DICTIONARY) return F(Dictionary(row).get("median_mp_s", 0.0));
		return 0.0;
	}
	return BOSS_SPEED[std::clamp<int64_t>(index, 0, 4)];
}

void LabHard::step_boss(double dt) {
	const int64_t index = ctl->machine->index;
	if (index <= 0) {
		boss_vel[0] = 0.0;
		boss_vel[1] = 0.0;
		return;
	}
	if (nil(player)) return;
	const Array rows = A(pack.boss_movement.get("phases", Array()));
	const Dictionary row = index < rows.size() && rows[index].get_type() == Variant::DICTIONARY ? Dictionary(rows[index]) : Dictionary();
	double speed = F(row.get("speed_mp_s", 0.0));
	if (speed <= 0.0) speed = boss_speed_mp_s(index);
	if (room_time < wall_pull_busy_until) {
		boss_vel[0] = 0.0;
		boss_vel[1] = 0.0;
		const bool corrected = clamp_boss_to_walls();
		if (corrected || !boss_pull_stopped) {
			w_move_to(pack.boss_objid, double(int64_t(F(boss_pos[0]))), double(int64_t(F(boss_pos[1]))), BOSS_MOVE_MS);
			boss_pull_stopped = true;
		}
		return;
	}
	const bool resuming = boss_pull_stopped;
	boss_pull_stopped = false;
	const double target_speed = speed * 1.10;
	const Dictionary pursuit = D(pack.attack_policy.get("pursuit", Dictionary()));
	const Array fits = A(pursuit.get("phases", Array()));
	const Variant fit = B(pursuit.get("enabled", false)) && index - 1 < fits.size() ? fits[index - 1] : Variant();
	const double lag = !nil(fit) ? F(Dictionary(fit)["target_history_s"]) : BOSS_PURSUIT_LAG_S;
	const Variant target = lagged_player_center(lag);
	if (nil(target)) return;
	const Dictionary t = pack.tpl(pack.boss_objid);
	const double cx = F(boss_pos[0]) + F(t.get("wmp", 0)) / 2.0, cy = F(boss_pos[1]) + F(t.get("hmp", 0)) / 2.0;
	const double dx = F(Array(target)[0]) - cx, dy = F(Array(target)[1]) - cy;
	double distance = vlen(dx, dy);
	if (distance == 0.0) distance = 1.0;
	double ux = dx / distance, uy = dy / distance;
	if (resuming) {
		const Array pc = Dictionary(player)["center"];
		const double lx = F(pc[0]) - cx, ly = F(pc[1]) - cy;
		const double length = vlen(lx, ly);
		if (length > 1.0) {
			ux = lx / length;
			uy = ly / length;
		}
		boss_vel[0] = ux * target_speed;
		boss_vel[1] = uy * target_speed;
		boss_move_due = room_time;
	}
	double speed_limit;
	if (!nil(fit)) {
		const Dictionary fd = fit;
		boss_vel[0] = F(boss_vel[0]) + (F(fd["spring_s2"]) * dx - F(fd["drag_s1"]) * F(boss_vel[0])) * dt;
		boss_vel[1] = F(boss_vel[1]) + (F(fd["spring_s2"]) * dy - F(fd["drag_s1"]) * F(boss_vel[1])) * dt;
		const double live_cap = F(fd.get("live_cap_mp_s", 0.0));
		speed_limit = live_cap > 0.0 ? live_cap : std::min(F(fd["speed_limit_mp_s"]), speed * 1.20);
	} else {
		const double alpha = 1.0 - std::exp(-dt / BOSS_INERTIA_TAU);
		boss_vel[0] = F(boss_vel[0]) + (ux * target_speed - F(boss_vel[0])) * alpha;
		boss_vel[1] = F(boss_vel[1]) + (uy * target_speed - F(boss_vel[1])) * alpha;
		speed_limit = std::max(target_speed, speed) * 1.20;
	}
	const double current = vlen(F(boss_vel[0]), F(boss_vel[1]));
	if (current > speed_limit && current > 0.0) {
		boss_vel[0] = F(boss_vel[0]) * (speed_limit / current);
		boss_vel[1] = F(boss_vel[1]) * (speed_limit / current);
	}
	double sx = F(boss_vel[0]) * dt, sy = F(boss_vel[1]) * dt;
	const double moved = vlen(sx, sy);
	const double budget = speed_limit * dt;
	if (moved > budget && moved > 0.0) {
		sx *= budget / moved;
		sy *= budget / moved;
	}
	boss_pos[0] = F(boss_pos[0]) + sx;
	boss_pos[1] = F(boss_pos[1]) + sy;
	clamp_boss_to_walls();
	if (room_time + EPS >= boss_move_due) {
		w_move_to(pack.boss_objid, double(int64_t(F(boss_pos[0]))), double(int64_t(F(boss_pos[1]))), BOSS_MOVE_MS);
		boss_move_due = room_time + BOSS_MOVE_STEP;
	}
}

// ------------------------------------------------------------------ death

void LabHard::begin_death() {
	if (phase == "death" || phase == "done") return;
	phase = "death";
	death_time = 0.0;
	death_bursts = 0;
	corpse_done = false;
	anim("INTERACT2");
	w_props(pack.boss_objid, kv({ { "DAMAGE", int64_t(0) } }));
	w_shake(12);
	motion->queue.clear();
	pending_seekers = Array();
	claw_steps = Array();
	claw_facings = Array();
	boss_vel = arr({ 0.0, 0.0 });
	pending_shakes = Array();
	for (int64_t i = 0; i < pack.wall_ids.size(); i++) {
		const int64_t objid = I(pack.wall_ids[i]);
		const Dictionary props = pack.tpl(objid);
		const Array at = mpos(objid, room_time);
		motion->schedule(room_time, objid,
				kv({ { "to", kv({ { "xmp", I(props["xmp"]) }, { "ymp", I(props["ymp"]) },
									 { "dt", std::max<int64_t>(1, roundi(vlen(F(props["xmp"]) - F(at[0]), F(props["ymp"]) - F(at[1])) / WALL_RETURN_SPED_MP_S * 1000.0)) } }) } }),
				false);
	}
	for (int64_t i = 0; i < pack.claw_ids.size(); i++) {
		const int64_t objid = I(pack.claw_ids[i]);
		const Array at2 = mpos(objid, room_time);
		const Dictionary home = pack.tpl(objid)["move"];
		const Array r = mpos(I(Dictionary(home["relativeto"])["objid"]), room_time);
		const Dictionary to = D(home.get("to", Dictionary()));
		const int64_t duration = std::max<int64_t>(1,
				roundi(vlen(F(r[0]) + F(to.get("xmp", 0)) - F(at2[0]), F(r[1]) + F(to.get("ymp", 0)) - F(at2[1])) / CLAW_SPED_MP_S * 1000.0));
		Dictionary leg = home.duplicate(true);
		Dictionary leg_to = to.duplicate();
		leg_to["dt"] = duration;
		leg["to"] = leg_to;
		motion->schedule(room_time, objid, leg, false);
		motion->schedule(room_time + double(duration) / 1000.0, objid, home.duplicate(true), false);
	}
	Dictionary *groups[] = { &bullets, &adds, &seekers, &arms, &blasers };
	for (Dictionary *group : groups) {
		const Array ids = group->keys();
		for (int64_t i = 0; i < ids.size(); i++) w_destroy(I(ids[i]), "CANCEL");
		group->clear();
	}
	gas_cores.clear();
	special_gas_origin = Variant();
	gas = Variant();
}

void LabHard::spawn_burst() {
	const int64_t objid = alloc();
	Dictionary props = pack.wire_props("lab.bossx");
	const double angle = double(rng->randf()) * TAU;
	const double distance = (15.0 + std::sqrt(double(rng->randf())) * 155.0) * 256.0;
	props["xmp"] = int64_t(F(boss_pos[0]) + 128 * 256 + std::cos(angle) * distance);
	props["ymp"] = int64_t(F(boss_pos[1]) + 128 * 256 + std::sin(angle) * distance);
	w_create(objid, props);
	w_sound(objid, "lab.bossx");
	death_fx[objid] = room_time + F(props.get("lifetime", 540)) / 1000.0;
}

void LabHard::step_death_fx() {
	const Array ids = death_fx.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		if (room_time + EPS >= F(death_fx[ids[i]])) {
			w_destroy(I(ids[i]), "LIFETIME");
			death_fx.erase(ids[i]);
		}
	}
}

void LabHard::step_death(double dt) {
	death_time += dt;
	const Dictionary doc = pack.death_sequence;
	if (B(doc.get("explosions_enabled", true))) {
		const Array schedule = A(doc.get("burst_offsets_s", Array()));
		if (!schedule.is_empty()) {
			while (death_bursts < schedule.size() && death_time >= F(schedule[death_bursts])) {
				spawn_burst();
				death_bursts += 1;
			}
		} else {
			const double cadence = DEATH_BURST_SECONDS / double(DEATH_BURSTS);
			while (death_bursts < DEATH_BURSTS && death_time >= double(death_bursts) * cadence) {
				spawn_burst();
				death_bursts += 1;
			}
		}
	}
	const bool corpse = B(doc.get("corpse_enabled", true));
	const double corpse_delay = F(doc.get("corpse_delay_s", DEATH_CORPSE_DELAY));
	if (!boss_destroyed && death_time >= corpse_delay) {
		corpse_done = true;
		destroy_boss_parts();
		w_destroy(pack.boss_objid, corpse ? "INTERNAL" : "HITPOINTS");
		if (corpse) {
			const int64_t objid = alloc();
			Dictionary props = pack.wire_props("lab.bosscorpse");
			props["xmp"] = int64_t(F(boss_pos[0])) + 22570;
			props["ymp"] = int64_t(F(boss_pos[1])) + 25023;
			w_create(objid, props);
		}
		boss_destroyed = true;
	}
	const Variant end_delay = doc.get("end_delay_s", Variant());
	const double end_at = !nil(end_delay) && !corpse ? F(end_delay) : DEATH_END;
	if (boss_destroyed && death_time >= end_at) {
		phase = "done";
		host->victory();
	}
}

void LabHard::destroy_boss_parts() {
	if (boss_parts_removed) return;
	boss_parts_removed = true;
	Array parts = pack.claw_ids.duplicate();
	parts.append_array(pack.segment_ids);
	for (int64_t i = 0; i < parts.size(); i++) w_destroy(I(parts[i]), "INTERNAL");
}

} // namespace mbmission
