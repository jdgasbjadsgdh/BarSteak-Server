#include "ma_hulk_room.h"
#include "ma_fields.h"

#include "gds_rules.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <limits>

using namespace godot;

// Each function below is the GDScript function of the same name in
// hulk_mid.gd (HulkMidMission), statement for statement; the WorldHost calls
// it makes are effects, in the same order.

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double HZ = 60.0;
constexpr int64_t REASON_INTERNAL = 1;
constexpr int64_t REASON_HITPOINTS = 2;
constexpr int64_t REASON_LIFETIME = 6;

// sin and cos kept apart (see ma_city_controller.cpp: no fused sincos)
double (*volatile libm_sin)(double) = ::sin;
double (*volatile libm_cos)(double) = ::cos;
inline double gsin(double x) { return libm_sin(x); }
inline double gcos(double x) { return libm_cos(x); }

inline double maxf(double a, double b) { return a > b ? a : b; }
inline double minf(double a, double b) { return a < b ? a : b; }
inline int64_t maxi(int64_t a, int64_t b) { return a > b ? a : b; }
inline int64_t roundi(double x) { return (int64_t)std::round(x); }
inline bool is_nil(const Variant &v) { return v.get_type() == Variant::NIL; }
inline double el(const Variant &array, int64_t i) { return (double)Array(array)[i]; }
inline Array AR(const Variant &v) { return v; }
inline Array arr2(const Variant &a, const Variant &b) {
	Array r;
	r.push_back(a);
	r.push_back(b);
	return r;
}
// posmod for ints (Godot's)
inline int64_t posmod(int64_t x, int64_t y) {
	int64_t value = x % y;
	if ((value < 0 && y > 0) || (value > 0 && y < 0)) value += y;
	return value;
}
inline Array fx(int64_t code) {
	Array e;
	e.push_back(code);
	return e;
}

} // namespace

void HulkRoom::_bind_methods() {
	ClassDB::bind_static_method("HulkRoom", D_METHOD("rect_mp", "p"), &HulkRoom::rect_mp);
	ClassDB::bind_static_method("HulkRoom", D_METHOD("sweep", "start", "end", "size", "rect"), &HulkRoom::sweep);
	ClassDB::bind_static_method("HulkRoom", D_METHOD("motion", "pos", "vel", "size", "dt", "blockers"), &HulkRoom::motion);
	ClassDB::bind_static_method("HulkRoom", D_METHOD("ints", "value"), &HulkRoom::ints);
	ClassDB::bind_method(D_METHOD("setup", "mission"), &HulkRoom::setup);
	ClassDB::bind_method(D_METHOD("bootstrap", "mission", "controller"), &HulkRoom::bootstrap);
	ClassDB::bind_method(D_METHOD("room_step", "mission", "controller", "plist", "dt"), &HulkRoom::room_step);
	ClassDB::bind_method(D_METHOD("step_actors_effects", "mission", "players", "dt"), &HulkRoom::step_actors_effects);
	ClassDB::bind_method(D_METHOD("damage", "mission", "controller", "oid", "dealt"), &HulkRoom::damage);
	ClassDB::bind_method(D_METHOD("native_destroy", "mission", "controller", "oid", "reason"), &HulkRoom::native_destroy);
	BIND_ENUM_CONSTANT(CREATE);
	BIND_ENUM_CONSTANT(DESTROY);
	BIND_ENUM_CONSTANT(DROP_SUPPLY);
	BIND_ENUM_CONSTANT(MOVE_TO_MP);
	BIND_ENUM_CONSTANT(SET_PROPS);
	BIND_ENUM_CONSTANT(ANIM);
	BIND_ENUM_CONSTANT(SOUND);
	BIND_ENUM_CONSTANT(VICTORY);
}

// ---------------------------------------------------------------- statics

Array HulkRoom::rect_mp(const Dictionary &p) {
	Array r;
	r.push_back((double)(int64_t)p.get("xmp", 0));
	r.push_back((double)(int64_t)p.get("ymp", 0));
	r.push_back((double)(int64_t)p.get("wmp", 0));
	r.push_back((double)(int64_t)p.get("hmp", 0));
	return r;
}

double HulkRoom::sweep(const Array &start, const Array &end, const Array &size, const Array &rect) {
	bool inside = true;
	for (int j = 0; j < 2; j++) {
		const Variant &rj = rect[j];
		double r = rj, sz = size[j], st = start[j], w = rect[j + 2];
		if (!(r - sz < st && st < r + w)) inside = false;
	}
	if (inside) return -1.0;
	double lo = 0.0;
	double hi = 1.0;
	for (int j = 0; j < 2; j++) {
		double a = start[j];
		double delta = (double)end[j] - a;
		double c = rect[j];
		double w = rect[j + 2];
		double s = size[j];
		if (std::abs(delta) < 1e-10) {
			if (a <= c - s || a >= c + w) return -1.0;
			continue;
		}
		double x = (c - s - a) / delta;
		double y = (c + w - a) / delta;
		lo = maxf(lo, minf(x, y));
		hi = minf(hi, maxf(x, y));
		if (lo > hi) return -1.0;
	}
	return lo >= 0.0 && lo <= 1.0 ? lo : -1.0;
}

Array HulkRoom::motion(const Array &pos, const Array &vel, const Array &size, double dt, const Array &blockers) {
	double p0 = pos[0], p1 = pos[1];
	Array end = arr2(p0 + (double)vel[0] * dt, p1 + (double)vel[1] * dt);
	double hit = -1.0;
	for (int64_t i = 0; i < blockers.size(); i++) {
		double v = sweep(pos, end, size, blockers[i]);
		if (v >= 0.0 && (hit < 0.0 || v < hit)) hit = v;
	}
	if (hit >= 0.0) {
		double f = maxf(0.0, hit - 1e-5);
		double e0 = end[0], e1 = end[1];
		end = arr2(p0 + (e0 - p0) * f, p1 + (e1 - p1) * f);
	}
	return arr2(end, hit);
}

Variant HulkRoom::ints(const Variant &value) {
	switch (value.get_type()) {
		case Variant::DICTIONARY: {
			Dictionary src = value;
			Dictionary d;
			Array keys = src.keys();
			for (int64_t i = 0; i < keys.size(); i++) d[keys[i]] = ints(src[keys[i]]);
			return d;
		}
		case Variant::ARRAY: {
			Array src = value;
			Array a;
			for (int64_t i = 0; i < src.size(); i++) a.push_back(ints(src[i]));
			return a;
		}
		case Variant::FLOAT: {
			double f = value;
			if (std::isfinite(f) && f == std::floor(f) && std::abs(f) < 9.0e15) return (int64_t)f;
			return value;
		}
		default:
			return value;
	}
}

// ---------------------------------------------------------------- the room

void HulkRoom::load(Room &r, const Variant &mission) const {
	r.mission = mission;
	r.actors = ma::field(mission, "actors");
	r.traps = ma::field(mission, "traps");
	r.fans = ma::field(mission, "fans");
	r.retired = ma::field(mission, "retired");
	r.counts = ma::field(mission, "counts");
	r.objects_mp = ma::field(mission, "objects_mp");
	r.dynamic_templates = ma::field(mission, "dynamic_templates");
	Variant pack = ma::field(mission, "pack");
	if (ma::holder_ok(pack)) {
		r.entities = ma::field(pack, "entities");
		r.scene = ma::field(pack, "scene");
	}
	r.fixed_solids = ma::field(mission, "fixed_solids");
	r.tick_solids = ma::field(mission, "tick_solids");
	r.room_time = ma::field(mission, "room_time");
	r.next_id = ma::field(mission, "next_id");
	r.phase = ma::field(mission, "phase");
	r.bounds_mp = ma::field(mission, "_bounds_mp");
	r.has_host = ma::present(ma::field(mission, "_host"));
}

void HulkRoom::save(Room &r) const {
	ma::set_field(r.mission, "room_time", r.room_time);
	ma::set_field(r.mission, "next_id", r.next_id);
	ma::set_field(r.mission, "phase", r.phase);
	ma::set_field(r.mission, "tick_solids", r.tick_solids);
}

// MissionAdapter.template: WorldData.with_defaults(WorldData.ints(copy))
Dictionary HulkRoom::templ(Room &r, const String &vid) const {
	Dictionary props = ints(Dictionary(r.dynamic_templates.get(vid, Dictionary())).duplicate(true));
	static const char *const keys[] = { "draw", "decorate", "boundsworld", "knockback", "removetype", "pose", "isinternal" };
	const Variant values[] = { true, true, true, true, (int64_t)1, (int64_t)1, false };
	for (int i = 0; i < 7; i++) {
		if (!props.has(keys[i])) props[keys[i]] = values[i];
	}
	return props;
}

int64_t HulkRoom::create(Room &r, const String &vid, const Array &pos, const Dictionary &changes) const {
	r.next_id += 1;
	int64_t oid = r.next_id;
	Dictionary props = templ(r, vid);
	props["xmp"] = (int64_t)std::round((double)pos[0]);
	props["ymp"] = (int64_t)std::round((double)pos[1]);
	props.merge(ints(changes), true);
	Array e = fx(CREATE);
	e.push_back(oid);
	e.push_back(props);
	r.effects.push_back(e);
	Variant expire;
	if (props.has("lifetime") && (int64_t)props["lifetime"] > 0) {
		expire = r.room_time + (double)(int64_t)props["lifetime"] / 1000.0;
	}
	Dictionary row;
	row["id"] = oid;
	row["vid"] = vid;
	row["pos"] = arr2(pos[0], pos[1]);
	row["props"] = props;
	row["vel"] = arr2(0.0, 0.0);
	row["born"] = r.room_time;
	row["expire"] = expire;
	row["next_sync"] = 0.0;
	row["pose"] = (int64_t)-1;
	row["hp"] = props.get("hitpoints", Variant());
	r.actors[oid] = row;
	return oid;
}

void HulkRoom::retire(Room &r, int64_t oid, int64_t reason, bool native) const {
	if (r.retired.has(oid)) return;
	Variant found = r.actors.get(oid, Variant());
	if (!is_nil(found)) {
		Dictionary row = found;
		if (row.get("kind", Variant()) == Variant("mini") && reason == REASON_HITPOINTS) {
			Dictionary props = row["props"];
			Array pos = row["pos"];
			Array e = fx(DROP_SUPPLY);
			e.push_back(Vector2((real_t)(((double)pos[0] + (double)(int64_t)props.get("wmp", 0) / 2.0) / 256.0),
					(real_t)(((double)pos[1] + (double)(int64_t)props.get("hmp", 0) / 2.0) / 256.0)));
			r.effects.push_back(e);
		}
	}
	r.retired[oid] = true;
	r.actors.erase(oid);
	if (!native) {
		Array e = fx(DESTROY);
		e.push_back(oid);
		e.push_back(reason);
		r.effects.push_back(e);
	}
}

void HulkRoom::sync(Room &r, Dictionary row) const {
	if (r.room_time + 1e-9 < (double)row["next_sync"]) return;
	row["next_sync"] = r.room_time + 0.05;
	Array pos = row["pos"];
	Array e = fx(MOVE_TO_MP);
	e.push_back((int64_t)row["id"]);
	e.push_back((double)pos[0]);
	e.push_back((double)pos[1]);
	e.push_back((int64_t)50);
	r.effects.push_back(e);
	Array v = row["vel"];
	int64_t pose = Vector2((real_t)(double)v[0], (real_t)(double)v[1]).length() < 1.0 ? 1 : ((double)v[0] >= 0 ? 2 : 3);
	if (pose != (int64_t)row["pose"]) {
		row["pose"] = pose;
		Array s = fx(SET_PROPS);
		s.push_back((int64_t)row["id"]);
		Dictionary values;
		values["POSE"] = pose;
		s.push_back(values);
		r.effects.push_back(s);
	}
}

int64_t HulkRoom::laser(Room &r, const Array &pos, double angle, int64_t damage) const {
	double rad = Math::deg_to_rad(angle);
	double speed = (double)Dictionary(r.entities["laser"])["speed_px_s"] * 256.0;
	double v0 = gcos(rad) * speed, v1 = gsin(rad) * speed;
	int64_t w0 = roundi(v0 * 256.0 / 1000.0), w1 = roundi(v1 * 256.0 / 1000.0);
	Array vel = arr2((double)w0 * 1000.0 / 256.0, (double)w1 * 1000.0 / 256.0);
	Dictionary changes;
	changes["damage"] = damage;
	changes["facing"] = posmod(roundi(angle), 360);
	changes["blocktype"] = (int64_t)0;
	changes["lifetime"] = (int64_t)-1;
	changes["boundsworld"] = false;
	Dictionary wire;
	wire["xvel"] = w0;
	wire["yvel"] = w1;
	Dictionary move;
	move["vel"] = wire;
	changes["move"] = move;
	int64_t oid = create(r, "hulk.plasmahazard", pos, changes);
	Dictionary row = r.actors[oid];
	row["expire"] = Variant();
	row["vel"] = vel;
	r.counts["lasers"] = (int64_t)r.counts["lasers"] + 1;
	return oid;
}

void HulkRoom::boss_death(Room &r, int64_t oid) const {
	Variant found = r.actors.get(oid, Variant());
	if (is_nil(found) || Dictionary(found).get("kind", Variant()) == Variant("boss_death")) return;
	Dictionary row = found;
	Dictionary rule = r.entities["boss"];
	int64_t duration_ms = rule["death_duration_ms"];
	row["kind"] = "boss_death";
	row["vel"] = arr2(0.0, 0.0);
	row["next_sync"] = INF;
	row["expire"] = r.room_time + (double)duration_ms / 1000.0;
	Array pos = row["pos"];
	Array m = fx(MOVE_TO_MP);
	m.push_back(oid);
	m.push_back((double)pos[0]);
	m.push_back((double)pos[1]);
	m.push_back((int64_t)0);
	r.effects.push_back(m);
	Dictionary values;
	values["DAMAGE"] = (int64_t)0;
	values["HITBOXDAMAGE"] = (int64_t)0;
	values["BLOCKTYPE"] = (int64_t)0;
	values["INVULNERABLE"] = true;
	values["POSE"] = (int64_t)1;
	Array s = fx(SET_PROPS);
	s.push_back(oid);
	s.push_back(values);
	r.effects.push_back(s);
	Array a = fx(ANIM);
	a.push_back(oid);
	a.push_back((int64_t)rule["death_animid"]);
	a.push_back(duration_ms);
	r.effects.push_back(a);
}

void HulkRoom::publish_seeker_hp(Room &r, int64_t oid) const {
	if (r.controller == nullptr) return;
	Variant found = r.controller->get_bosses().get(oid, Variant());
	if (is_nil(found)) return;
	Dictionary b = found;
	if ((bool)b["dead"] || r.retired.has(oid) || !r.has_host) return;
	Dictionary rule = r.controller->get_rule();
	double left = (int64_t)b["phase"] == 1 ? (double)rule["first_damage"] - (double)b["damage"]
										   : (double)rule["remaining_damage"] - (double)b["late_damage"];
	Dictionary values;
	values["HITPOINTS"] = maxi(1, (int64_t)std::ceil(left));
	Array s = fx(SET_PROPS);
	s.push_back(oid);
	s.push_back(values);
	r.effects.push_back(s);
}

void HulkRoom::action(Room &r, const Dictionary &e) const {
	String kind = e["kind"];
	int64_t oid = e.get("id", 0);
	if (kind == "move") {
		Dictionary b = r.controller->get_bosses()[oid];
		Array res = motion(b["pos"], e["velocity"], arr2(32768.0, 32768.0), (double)e["dt"], r.tick_solids);
		b["pos"] = res[0];
		if ((double)res[1] >= 0.0) b["vel"] = arr2(0.0, 0.0);
		if (r.actors.has(oid)) {
			Dictionary row = r.actors[oid];
			row["pos"] = arr2(AR(b["pos"])[0], AR(b["pos"])[1]);
			row["vel"] = arr2(AR(b["vel"])[0], AR(b["vel"])[1]);
			sync(r, row);
		}
	} else if (kind == "trail") {
		create(r, "hulk.bossspawn", e["pos"], Dictionary());
		r.counts["trails"] = (int64_t)r.counts["trails"] + 1;
	} else if (kind == "summon") {
		Array a = fx(ANIM);
		a.push_back(oid);
		a.push_back((int64_t)1);
		a.push_back((int64_t)1848);
		r.effects.push_back(a);
		publish_seeker_hp(r, oid);
		Array helpers = r.fans.get(oid, Array());
		for (int64_t i = 0; i < helpers.size(); i++) retire(r, helpers[i], REASON_INTERNAL, false);
		r.fans.erase(oid);
	} else if (kind == "mini") {
		int64_t mid = create(r, "hulk.miniseeker", e["pos"], Dictionary());
		Dictionary row = r.actors[mid];
		double angle = Math::deg_to_rad((double)e["angle"]);
		Dictionary mr = r.entities["mini"];
		row["kind"] = "mini";
		row["launch_until"] = r.room_time + (double)mr["launch_s"];
		double launch = mr["launch_px_s"];
		row["vel"] = arr2(gcos(angle) * launch * 256.0, gsin(angle) * launch * 256.0);
		row["activated"] = false;
		row["target"] = Variant();
		row["cycle_origin"] = r.room_time;
		row["next_trail"] = r.room_time + (double)mr["trail_period_s"];
		r.counts["minis"] = (int64_t)r.counts["minis"] + 1;
	} else if (kind == "fan_prepare") {
		Array pos = e["pos"];
		double c0 = (double)pos[0] + 16384.0, c1 = (double)pos[1] + 16384.0;
		Array helpers;
		double angle = e["angle"];
		const double angles[3] = { angle - 45.0, angle, angle + 45.0 };
		for (double a : angles) {
			double rad = Math::deg_to_rad(a);
			Array p = arr2(c0 + 25600.0 * gcos(rad) - 4096.0, c1 + 25600.0 * gsin(rad) - 4096.0);
			Dictionary changes;
			changes["facing"] = posmod(roundi(a), 360);
			int64_t helper = create(r, "hulk.bossemitpoint", p, changes);
			Dictionary(r.actors[helper])["angle"] = a;
			helpers.push_back(helper);
		}
		r.fans[oid] = helpers;
		Array s = fx(SOUND);
		s.push_back(oid);
		s.push_back(String("hulk.seekertelegraph"));
		r.effects.push_back(s);
	} else if (kind == "fan_release") {
		Array helpers = r.fans.get(oid, Array());
		for (int64_t i = 0; i < helpers.size(); i++) {
			Variant found = r.actors.get(helpers[i], Variant());
			if (!is_nil(found)) {
				Dictionary row2 = found;
				laser(r, row2["pos"], (double)row2["angle"], 50);
				retire(r, helpers[i], REASON_INTERNAL, false);
			}
		}
		r.fans.erase(oid);
	} else if (kind == "boss_dead") {
		Array helpers = r.fans.get(oid, Array());
		for (int64_t i = 0; i < helpers.size(); i++) retire(r, helpers[i], REASON_INTERNAL, false);
		r.fans.erase(oid);
		boss_death(r, oid);
	}
}

void HulkRoom::step_traps(Room &r) const {
	Dictionary tr_rule = r.entities["traps"];
	int64_t trap_damage = Dictionary(r.entities.get("laser", Dictionary())).get("trap_damage", 40);
	Array keys = r.traps.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary tr = r.traps[keys[i]];
		if (r.room_time < (double)tr["next_shot"]) continue;
		String side = tr["side"];
		tr["next_shot"] = r.room_time + (side == "top" || side == "bottom" ? (double)tr_rule["period_s"] : (double)tr_rule["side_period_s"]);
		Array bb = tr["body_bounds_mp"];
		double x = bb[0], y = bb[1], w = bb[2], h = bb[3];
		Array directions = tr["directions"];
		for (int64_t j = 0; j < directions.size(); j++) {
			int64_t angle = directions[j];
			Array pos;
			switch (angle) {
				case 0:
					pos = arr2(x + w, y + (h - 8192.0) / 2.0);
					break;
				case 180:
					pos = arr2(x - 8192.0, y + (h - 8192.0) / 2.0);
					break;
				case 90:
					pos = arr2(x + (w - 8192.0) / 2.0, y + h);
					break;
				default:
					pos = arr2(x + (w - 8192.0) / 2.0, y - 8192.0);
					break;
			}
			laser(r, pos, (double)directions[j], trap_damage);
		}
	}
}

void HulkRoom::step_actors(Room &r, const Dictionary &players, double dt) const {
	Dictionary mr = r.entities["mini"];
	Rect2 far = r.bounds_mp.grow((real_t)(800.0 * 256.0));
	Array keys = r.actors.keys();
	Array pkeys = players.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Variant oid = keys[i];
		Variant found = r.actors.get(oid, Variant());
		if (is_nil(found)) continue;
		Dictionary row = found;
		if (row.get("kind", Variant()) == Variant("boss_death")) {
			if (r.room_time + 1e-9 >= (double)row["expire"]) retire(r, oid, REASON_INTERNAL, false);
			continue;
		}
		if (!is_nil(row["expire"]) && r.room_time >= (double)row["expire"]) {
			retire(r, oid, REASON_LIFETIME, false);
			continue;
		}
		if (row.get("kind", Variant()) == Variant("mini")) {
			double c0 = el(row["pos"], 0) + 8192.0, c1 = el(row["pos"], 1) + 8192.0;
			Variant target;
			double best = INF;
			for (int64_t j = 0; j < pkeys.size(); j++) {
				Array pc = Dictionary(players[pkeys[j]])["center"];
				double d = Vector2((real_t)(double)pc[0], (real_t)(double)pc[1]).distance_to(Vector2((real_t)c0, (real_t)c1));
				if (d < best) {
					best = d;
					target = pkeys[j];
				}
			}
			if (r.room_time >= (double)row["launch_until"]) {
				if (!is_nil(target) && !(bool)row["activated"] && best <= (double)mr["activation_px"] * 256.0) {
					row["activated"] = true;
					row["cycle_origin"] = r.room_time;
				}
				row["target"] = target;
				row["vel"] = arr2(0.0, 0.0);
				if ((bool)row["activated"] && !is_nil(target)) {
					double cycle = std::fmod(r.room_time - (double)row["cycle_origin"], (double)mr["motion_period_s"]);
					double speed = 0.0;
					if (cycle >= (double)mr["pause_s"]) {
						speed = cycle < (double)mr["pause_s"] + (double)mr["dash_s"] ? (double)mr["fast_px_s"] : (double)mr["slow_px_s"];
					}
					Array tc = Dictionary(players[target])["center"];
					double dx = (double)tc[0] - c0;
					double dy = (double)tc[1] - c1;
					double length = std::sqrt(dx * dx + dy * dy);
					if (length > 0.0) row["vel"] = arr2(speed * 256.0 * dx / length, speed * 256.0 * dy / length);
				}
			}
			Array res = motion(row["pos"], row["vel"], arr2(16384.0, 16384.0), dt, r.tick_solids);
			row["pos"] = res[0];
			if ((double)res[1] >= 0.0) row["vel"] = arr2(0.0, 0.0);
			if ((bool)row["activated"] && r.room_time >= (double)row["next_trail"]) {
				row["next_trail"] = r.room_time + (double)mr["trail_period_s"];
				create(r, "hulk.minispawn", row["pos"], Dictionary());
			}
			sync(r, row);
		} else if (row["vid"] == Variant("hulk.plasmahazard")) {
			Array pos = row["pos"];
			Array vel = row["vel"];
			row["pos"] = arr2((double)pos[0] + (double)vel[0] * dt, (double)pos[1] + (double)vel[1] * dt);
			Array np = row["pos"];
			if (!far.has_point(Vector2((real_t)(double)np[0], (real_t)(double)np[1]))) retire(r, oid, REASON_INTERNAL, false);
		}
	}
}

void HulkRoom::victory(Room &r) const {
	r.phase = "done";
	int64_t ex = r.scene["exit_id"];
	int64_t en = r.scene["entry_id"];
	Dictionary a;
	a["DRAW"] = true;
	a["INTERACT"] = (int64_t)1;
	Array s1 = fx(SET_PROPS);
	s1.push_back(en);
	s1.push_back(a);
	r.effects.push_back(s1);
	Dictionary b;
	b["VID"] = "hulk.switch3";
	b["INTERACT"] = (int64_t)1;
	Array s2 = fx(SET_PROPS);
	s2.push_back(ex);
	s2.push_back(b);
	r.effects.push_back(s2);
	r.effects.push_back(fx(VICTORY));
}

Variant HulkRoom::setup(const Variant &mission) const {
	if (!ma::holder_ok(mission)) return Variant();
	Variant tv = ma::field(mission, "traps");
	Variant ov = ma::field(mission, "objects_mp");
	Variant fv = ma::field(mission, "fixed_solids");
	Variant pack = ma::field(mission, "pack");
	if (tv.get_type() != Variant::DICTIONARY || ov.get_type() != Variant::DICTIONARY ||
			fv.get_type() != Variant::ARRAY || !ma::holder_ok(pack)) {
		return Variant();
	}
	Dictionary traps = tv;
	Dictionary objects = ov;
	Array fixed = fv;
	// every read checked first, by GDScript's rules (gds_rules.h)
	Array tkeys = traps.keys();
	for (int64_t i = 0; i < tkeys.size(); i++) {
		if (Variant(traps[tkeys[i]]).get_type() != Variant::DICTIONARY) return Variant();
	}
	Array ovalues = objects.values();
	for (int64_t i = 0; i < ovalues.size(); i++) {
		if (ovalues[i].get_type() != Variant::DICTIONARY) return Variant();
		Dictionary p = ovalues[i];
		Variant vid = p.get("vid", "");
		if (!gds::str_ok(vid)) return Variant();
		if (String(vid) == "hulk.wall") {
			for (const char *k : { "xmp", "ymp", "wmp", "hmp" }) {
				if (!gds::num_ok(p.get(k, 0))) return Variant();
			}
		}
	}
	Variant sv = ma::field(pack, "scene");
	if (sv.get_type() != Variant::DICTIONARY) return Variant();
	Variant bv = Dictionary(sv).get("bounds_mp", Variant());
	if (!Dictionary(sv).has("bounds_mp") || !gds::array_ok(bv)) return Variant();
	double b[4];
	for (int i = 0; i < 4; i++) {
		bool valid = false, oob = false;
		Variant x = ma::index(bv, i, valid, oob);
		if (!valid || oob || !gds::num_ok(x)) return Variant();
		b[i] = gds::as_float(x);
	}
	for (int64_t i = 0; i < tkeys.size(); i++) {
		Dictionary tr = traps[tkeys[i]];
		tr["hp"] = (int64_t)800;
		tr["next_shot"] = 0.0;
	}
	for (int64_t i = 0; i < ovalues.size(); i++) {
		Dictionary p = ovalues[i];
		if (String(p.get("vid", "")) == "hulk.wall") {
			fixed.push_back(rect_mp(p));
		}
	}
	ma::set_field(mission, "tick_solids", fixed);
	ma::set_field(mission, "_bounds_mp", Rect2((real_t)b[0], (real_t)b[1], (real_t)(b[2] - b[0]), (real_t)(b[3] - b[1])));
	Array out;
	Array ids = objects.keys();
	ids.sort();
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary o;
		o["id"] = gds::as_int(ids[i]);
		o["props"] = objects[ids[i]];
		out.push_back(o);
	}
	return out;
}

Variant HulkRoom::bootstrap(const Variant &mission, Object *controller) const {
	HulkController *c = Object::cast_to<HulkController>(controller);
	if (!ma::holder_ok(mission) || c == nullptr) return Variant();
	Room r;
	load(r, mission);
	double first = c->get_rule()["first_damage"];
	Array bosses = c->get_bosses().values();
	for (int64_t i = 0; i < bosses.size(); i++) {
		Dictionary b = bosses[i];
		Array pos = b["pos"];
		Dictionary p = templ(r, "hulk.seeker");
		p["xmp"] = (int64_t)std::round((double)pos[0]);
		p["ymp"] = (int64_t)std::round((double)pos[1]);
		// the first stage's damage to go, not the template's placeholder 1
		// (_publish_seeker_hp)
		p["hitpoints"] = (int64_t)std::ceil(first);
		Array e = fx(CREATE);
		e.push_back((int64_t)b["id"]);
		e.push_back(p);
		r.effects.push_back(e);
		Dictionary row;
		row["id"] = b["id"];
		row["vid"] = "hulk.seeker";
		row["pos"] = arr2(pos[0], pos[1]);
		row["vel"] = arr2(0.0, 0.0);
		row["props"] = p;
		row["expire"] = Variant();
		row["next_sync"] = 0.0;
		row["pose"] = (int64_t)-1;
		r.actors[b["id"]] = row;
	}
	return r.effects;
}

Variant HulkRoom::room_step(const Variant &mission, Object *controller, const Dictionary &plist, double dt) const {
	HulkController *c = Object::cast_to<HulkController>(controller);
	if (!ma::holder_ok(mission) || c == nullptr) return Variant();
	Room r;
	load(r, mission);
	r.controller = c;
	c->set_players(plist);
	if (r.room_time == 0.0) step_traps(r);
	double end = r.room_time + dt;
	while (r.room_time < end - 1e-9) {
		double st = minf(1.0 / HZ, end - r.room_time);
		r.room_time += st;
		r.tick_solids = r.fixed_solids.duplicate();
		Array tkeys = r.traps.keys();
		for (int64_t i = 0; i < tkeys.size(); i++) {
			Dictionary p = r.objects_mp[tkeys[i]];
			if ((int64_t)p.get("terraintype", 0) == 1) r.tick_solids.push_back(rect_mp(p));
		}
		Array events = c->step(st);
		for (int64_t i = 0; i < events.size(); i++) action(r, events[i]);
		if (r.phase != "done") step_traps(r);
		step_actors(r, c->get_players(), st);
		if (c->get_state() == "done" && r.phase != "done") victory(r);
	}
	save(r);
	return r.effects;
}

Array HulkRoom::step_actors_effects(const Variant &mission, const Dictionary &players, double dt) const {
	if (!ma::holder_ok(mission)) return Array();
	Room r;
	load(r, mission);
	step_actors(r, players, dt);
	ma::set_field(mission, "next_id", r.next_id);
	return r.effects;
}

Variant HulkRoom::damage(const Variant &mission, Object *controller, int64_t oid, int64_t dealt) const {
	HulkController *c = Object::cast_to<HulkController>(controller);
	if (!ma::holder_ok(mission) || (controller != nullptr && c == nullptr)) return Variant();
	Room r;
	load(r, mission);
	r.controller = c;
	if (r.retired.has(oid) || dealt <= 0) return r.effects;
	if (c != nullptr && c->get_bosses().has(oid)) {
		Array events = c->add_damage((double)dealt, oid, (int64_t)0);
		for (int64_t i = 0; i < events.size(); i++) action(r, events[i]);
		publish_seeker_hp(r, oid);
		save(r);
		return r.effects;
	}
	Variant row = r.traps.get(oid, Variant());
	if (is_nil(row)) row = r.actors.get(oid, Variant());
	if (!is_nil(row) && !is_nil(Dictionary(row).get("hp", Variant()))) {
		Dictionary d = row;
		d["hp"] = (int64_t)d["hp"] - dealt;
		if ((int64_t)d["hp"] <= 0) {
			r.traps.erase(oid);
			retire(r, oid, REASON_HITPOINTS, false);
		} else {
			Dictionary values;
			values["HITPOINTS"] = d["hp"];
			Array s = fx(SET_PROPS);
			s.push_back(oid);
			s.push_back(values);
			r.effects.push_back(s);
		}
	}
	save(r);
	return r.effects;
}

Variant HulkRoom::native_destroy(const Variant &mission, Object *controller, int64_t oid, int64_t reason) const {
	HulkController *c = Object::cast_to<HulkController>(controller);
	if (!ma::holder_ok(mission) || (controller != nullptr && c == nullptr)) return Variant();
	Room r;
	load(r, mission);
	r.controller = c;
	if (r.retired.has(oid)) return r.effects;
	if (c != nullptr && c->get_bosses().has(oid)) return r.effects;
	Variant found = r.actors.get(oid, Variant());
	if (!is_nil(found)) {
		Dictionary row = found;
		if (row["vid"] == Variant("hulk.plasmahazard") && (reason == 2 || reason == 5 || reason == 6)) {
			Array vel = row["vel"];
			double heading = Math::rad_to_deg(std::atan2((double)vel[1], (double)vel[0]));
			laser(r, row["pos"], heading, (int64_t)Dictionary(row["props"]).get("damage", 40));
			retire(r, oid, reason, true);
			save(r);
			return r.effects;
		}
	}
	r.traps.erase(oid);
	if (r.actors.has(oid) || r.objects_mp.has(oid)) retire(r, oid, reason, true);
	save(r);
	return r.effects;
}
