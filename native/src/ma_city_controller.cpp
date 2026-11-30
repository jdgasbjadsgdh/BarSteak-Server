#include "ma_city_controller.h"
#include "ma_fields.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/templates/sort_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <initializer_list>
#include <limits>
#include <unordered_map>
#include <vector>

using namespace godot;

// Every function below is the GDScript function of the same name in
// game/scripts/missions/city.gd (Controller, MidController, BossController),
// statement for statement: the same reads, writes, RandomNumberGenerator calls
// and events in the same order, GDScript's own maxf/minf (Godot's MAX/MIN),
// and CityMission.dist's real_t Vector2s.

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double PI = 3.1415926535897932384626433833;
constexpr double TAU = 6.2831853071795864769252867666;

// GDScript's sin() and cos() are separate libm calls; a compiler that sees
// both of one angle may fuse them into one sincos (__sincos_stret on Apple),
// whose last bit can differ. Called through these, they stay separate.
double (*volatile libm_sin)(double) = ::sin;
double (*volatile libm_cos)(double) = ::cos;
inline double gsin(double x) { return libm_sin(x); }
inline double gcos(double x) { return libm_cos(x); }

inline double maxf(double a, double b) { return a > b ? a : b; }
inline double minf(double a, double b) { return a < b ? a : b; }
inline int64_t maxi(int64_t a, int64_t b) { return a > b ? a : b; }
inline int64_t mini(int64_t a, int64_t b) { return a < b ? a : b; }
inline int64_t roundi(double x) { return (int64_t)std::round(x); }
inline int64_t ceili(double x) { return (int64_t)std::ceil(x); }
inline int64_t floori(double x) { return (int64_t)std::floor(x); }
inline bool is_nil(const Variant &v) { return v.get_type() == Variant::NIL; }
inline double el(const Variant &array, int64_t i) { return (double)Array(array)[i]; }
// (a statement can not begin with `Array(x)[i] = ...`: C++ reads a declaration)
inline Array AR(const Variant &v) { return v; }
inline Dictionary DI(const Variant &v) { return v; }

inline Array arr2(double a, double b) {
	Array r;
	r.push_back(a);
	r.push_back(b);
	return r;
}

inline bool one_of(const String &k, std::initializer_list<const char *> names) {
	for (const char *n : names) {
		if (k == n) return true;
	}
	return false;
}

// CityMission.dist: Vector2s (real_t)
inline double dist(double ax, double ay, double bx, double by) {
	return Vector2((real_t)ax, (real_t)ay).distance_to(Vector2((real_t)bx, (real_t)by));
}

// CityMission.approach
inline double approach(double a, double b, double amount) { return a + maxf(-amount, minf(amount, b - a)); }

// CityMission.overlap
inline bool overlap(double a0, double a1, double a2, double a3, const Array &b) {
	double b0 = b[0], b1 = b[1], b2 = b[2], b3 = b[3];
	return a0 < b0 + b2 && a0 + a2 > b0 && a1 < b1 + b3 && a1 + a3 > b1;
}

// CityMission.sweep
double sweep(const Array &start, const Array &end, const Array &size, const Array &box) {
	double lo = 0.0;
	double hi = 1.0;
	for (int j = 0; j < 2; j++) {
		double p = start[j];
		double q = end[j];
		double w = size[j];
		double r = box[j];
		double s = box[j + 2];
		double d = q - p;
		if (std::abs(d) < 1e-9) {
			if (p <= r - w || p >= r + s) return -1.0;
		} else {
			double a = (r - w - p) / d;
			double b = (r + s - p) / d;
			lo = maxf(lo, minf(a, b));
			hi = minf(hi, maxf(a, b));
			if (hi < lo) return -1.0;
		}
	}
	return hi >= 0.0 && lo <= 1.0 ? lo : -1.0;
}

// CityMission.motion_bounds
Array motion_bounds(const Array &pos, const Array &now, const Array &size) {
	Array r;
	double p0 = pos[0], p1 = pos[1], n0 = now[0], n1 = now[1];
	r.push_back(minf(p0, n0) - 1.0);
	r.push_back(minf(p1, n1) - 1.0);
	r.push_back(std::abs(n0 - p0) + (double)size[0] + 2.0);
	r.push_back(std::abs(n1 - p1) + (double)size[1] + 2.0);
	return r;
}

struct Due {
	Dictionary e;
	double at;
};
struct DueBefore {
	bool operator()(const Due &a, const Due &b) const { return a.at < b.at; }
};
struct Crate {
	Dictionary row;
	double y;
};
struct HigherY {
	bool operator()(const Crate &a, const Crate &b) const { return a.y > b.y; }
};

} // namespace

CityController::Keys::Keys() {
#define MA_CITY_INIT(name) name = String(#name);
	MA_CITY_KEYS(MA_CITY_INIT)
#undef MA_CITY_INIT
}

CityController::CityController() {
	next_cart = { INF, INF, INF, INF };
	next_clone = INF;
	next_copter = INF;
	next_formation = INF;
	next_tank_fly = INF;
}

void CityController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "mission", "seed_value"), &CityController::setup);
	ClassDB::bind_method(D_METHOD("start"), &CityController::start);
	ClassDB::bind_method(D_METHOD("set_players", "all"), &CityController::set_players);
	ClassDB::bind_method(D_METHOD("step", "dt"), &CityController::step);
	ClassDB::bind_method(D_METHOD("add_damage", "value", "objid", "player_id", "event_id"), &CityController::add_damage,
			DEFVAL(Variant()), DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("native_destroy", "objid", "reason"), &CityController::native_destroy);
	ClassDB::bind_method(D_METHOD("current_targets"), &CityController::current_targets);
	ClassDB::bind_method(D_METHOD("status"), &CityController::status);
	ClassDB::bind_method(D_METHOD("internals"), &CityController::internals);
	ClassDB::bind_method(D_METHOD("get_actors"), &CityController::get_actors);
	ClassDB::bind_method(D_METHOD("get_state"), &CityController::get_state);
	ClassDB::bind_method(D_METHOD("get_phase"), &CityController::get_phase);
	ClassDB::bind_method(D_METHOD("get_time"), &CityController::get_time);
	ClassDB::bind_method(D_METHOD("get_boss"), &CityController::get_boss);
	ClassDB::bind_method(D_METHOD("get_kills"), &CityController::get_kills);
	ClassDB::bind_method(D_METHOD("get_players"), &CityController::get_players);
	ClassDB::bind_method(D_METHOD("get_pending"), &CityController::get_pending);
	ClassDB::bind_method(D_METHOD("get_events"), &CityController::get_events);
	ClassDB::bind_method(D_METHOD("get_retired"), &CityController::get_retired);
	ClassDB::bind_method(D_METHOD("get_kind"), &CityController::get_kind);
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "actors", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "",
			"get_actors");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "state", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_state");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "phase", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_phase");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_time");
	ADD_PROPERTY(PropertyInfo(Variant::NIL, "boss", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT), "",
			"get_boss");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "kills", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_kills");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "kind", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_kind");
}

// ---------------------------------------------------------------- helpers

// CityMission.props
Dictionary CityController::props_of(const Variant &vid) const {
	return Dictionary(dynamic_templates.get(vid, Dictionary())).duplicate(true);
}

// Grid.new(entries, under)
Ref<MissionGrid> CityController::grid(const Array &entries, const Ref<MissionGrid> &under) const {
	Ref<MissionGrid> g;
	g.instantiate();
	g->setup(entries, under.is_valid() ? Variant(under.ptr()) : Variant());
	return g;
}

namespace {

// CityMission.rect
inline void rect(const CityController::Keys &K, const Dictionary &p, double r[4]) {
	r[0] = (double)(int64_t)p.get(K.xmp, 0) / 256.0;
	r[1] = (double)(int64_t)p.get(K.ymp, 0) / 256.0;
	r[2] = (double)(int64_t)p.get(K.wmp, 0) / 256.0;
	r[3] = (double)(int64_t)p.get(K.hmp, 0) / 256.0;
}

// CityMission.center
inline void center(const CityController::Keys &K, const Dictionary &a, double &cx, double &cy) {
	Array pos = a[K.pos];
	Array size = a[K.size];
	cx = (double)pos[0] + (double)size[0] / 2.0;
	cy = (double)pos[1] + (double)size[1] / 2.0;
}

inline Dictionary d1(const Variant &k, const Variant &v) {
	Dictionary d;
	d[k] = v;
	return d;
}
inline Dictionary d2(const Variant &k1, const Variant &v1, const Variant &k2, const Variant &v2) {
	Dictionary d;
	d[k1] = v1;
	d[k2] = v2;
	return d;
}

} // namespace

void CityController::setup(const Variant &mission, int64_t seed_value) {
	if (!ma::holder_ok(mission)) return;
	kind = String(ma::field(mission, "kind"));
	boss_kind = kind == "boss";
	entities = ma::field(mission, "entities");
	templates = ma::field(mission, "templates");
	dynamic_templates = ma::field(mission, "dynamic_templates");
	emitters = ma::field(mission, "emitters");
	scene = ma::field(mission, "scene");
	solids = ma::field(mission, "solids");
	ledges = ma::field(mission, "ledges");
	rng.instantiate();
	rng->set_seed(seed_value);
	// prepare()
	next_worm = (double)Dictionary(entities[K.worm])[K.first_s];
	Array solid_entries;
	for (int64_t i = 0; i < solids.size(); i++) {
		Array e;
		e.push_back(solids[i]);
		e.push_back(0);
		solid_entries.push_back(e);
	}
	solid_grid = grid(solid_entries, Ref<MissionGrid>());
	Array ledge_entries;
	for (int64_t i = 0; i < ledges.size(); i++) {
		Array e;
		e.push_back(ledges[i]);
		e.push_back(0);
		ledge_entries.push_back(e);
	}
	platform_grid = grid(ledge_entries, Ref<MissionGrid>());
	Array both = solid_entries.duplicate();
	both.append_array(ledge_entries);
	fixed_grid = grid(both, Ref<MissionGrid>());
	static_solid_grid = solid_grid;
	static_platform_grid = platform_grid;
	Array ids;
	Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		ids.push_back(String(keys[i]).to_int());
	}
	ids.sort();
	Array cargo_ids = scene[K.cargo_ids];
	Array sentry_ids = scene[K.sentry_ids];
	for (int64_t i = 0; i < ids.size(); i++) {
		Variant id = ids[i];
		bool cargo = cargo_ids.has(id);
		if (cargo || sentry_ids.has(id)) {
			Dictionary a = make(cargo ? K.cargo : K.sentry, templates[String::num_int64((int64_t)id)], id);
			a[K.next_attack] = rng->randf_range(0.1, 0.8);
			actors[a[K.id]] = a;
		}
	}
}

void CityController::emit(const Variant &k, const Dictionary &data) {
	Dictionary e;
	e[K.kind] = k;
	e[K.at] = time;
	e.merge(data, true);
	events.push_back(e);
}

Array CityController::drain() {
	Array out = events;
	events = Array();
	return out;
}

void CityController::start() {
	if (state == "waiting") {
		state = "opening";
		on_start();
	}
}

void CityController::on_start() {
	if (boss_kind) {
		emit("opening_wave", d1(K.quota, (int64_t)Dictionary(entities[K.encounter])["opening_count"]));
	} else {
		state = "devices";
		emit("devices_started");
	}
}

Variant CityController::set_players(const Dictionary &all) {
	players = Dictionary();
	Array keys = all.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Variant value = all[keys[i]];
		// all[k].get("alive", true): a Dictionary only
		if (value.get_type() != Variant::DICTIONARY) return Variant();
		Dictionary row = value;
		Variant alive = row.get(K.alive, true);
		// bool(): bool, int, float only
		Variant::Type t = alive.get_type();
		if (t != Variant::BOOL && t != Variant::INT && t != Variant::FLOAT) return Variant();
		if (!(bool)alive) continue;
		if (!row.has(K.center)) return Variant();
		Variant c = row[K.center];
		bool valid = false, oob = false;
		Variant c0 = ma::index(c, 0, valid, oob);
		if (!valid || oob) return Variant();
		Variant c1 = ma::index(c, 1, valid, oob);
		if (!valid || oob) return Variant();
		double xy[2];
		const Variant *parts[2] = { &c0, &c1 };
		for (int j = 0; j < 2; j++) {
			Variant::Type pt = parts[j]->get_type();
			if (pt == Variant::STRING || pt == Variant::STRING_NAME) {
				xy[j] = String(*parts[j]).to_float();
			} else if (pt == Variant::INT || pt == Variant::FLOAT || pt == Variant::BOOL) {
				xy[j] = (double)*parts[j];
			} else {
				return Variant();
			}
		}
		players[keys[i]] = arr2(xy[0] / 256.0, xy[1] / 256.0);
	}
	return true;
}

Variant CityController::target(const Dictionary &a, double distance) const {
	double cx, cy;
	center(K, a, cx, cy);
	Variant best;
	double bd = INF;
	String bk;
	Array keys = players.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Array p = players[keys[i]];
		double d = dist(cx, cy, p[0], p[1]);
		String sk = UtilityFunctions::str(keys[i]);
		if (d < bd || (d == bd && sk < bk)) {
			bd = d;
			bk = sk;
			best = p;
		}
	}
	return !is_nil(best) && bd <= distance ? best : Variant();
}

void CityController::face(Dictionary a, double dx) {
	int64_t facing = dx >= 0.0 ? 0 : 180;
	if ((int64_t)a[K.facing] != facing) {
		a[K.facing] = facing;
		emit("props", d2(K.id, (int64_t)a[K.id], K.values, d1(K.FACING, facing)));
	}
}

void CityController::pose(Dictionary a, int64_t value) {
	if ((int64_t)a[K.pose] != value) {
		a[K.pose] = value;
		emit("props", d2(K.id, (int64_t)a[K.id], K.values, d1(K.POSE, value)));
	}
}

void CityController::anim(const Dictionary &a, int64_t slot, double duration) {
	Dictionary d;
	d[K.id] = (int64_t)a[K.id];
	d[K.anim] = slot;
	d[K.duration] = duration;
	emit("anim", d);
}

void CityController::sound(const Dictionary &a, const String &sound_name) {
	emit("sound", d2(K.id, (int64_t)a[K.id], K.name, sound_name.find(".") >= 0 ? sound_name : "city." + sound_name));
}

void CityController::world_sound(const String &sound_name) {
	emit("sound", d2(K.id, (int64_t)0, K.name, sound_name.find(".") >= 0 ? sound_name : "city." + sound_name));
}

void CityController::props(const Dictionary &a, const Dictionary &values) {
	emit("props", d2(K.id, (int64_t)a[K.id], K.values, values));
}

Dictionary CityController::make(const Variant &k, const Dictionary &p, int64_t oid) const {
	double r[4];
	rect(K, p, r);
	Dictionary a;
	a[K.id] = oid;
	a[K.kind] = k;
	a[K.vid] = String(p.get(K.vid, ""));
	a[K.pos] = arr2(r[0], r[1]);
	a[K.size] = arr2(r[2], r[3]);
	a[K.vel] = arr2(0.0, 0.0);
	a[K.hp] = p.get(K.hitpoints, Variant());
	a[K.born] = time;
	a[K.expiry] = INF;
	a[K.owner] = (int64_t)0;
	a[K.facing] = (int64_t)p.get(K.facing, 0);
	a[K.pose] = (int64_t)p.get(K.pose, 1);
	a[K.children] = Array();
	a[K.next_attack] = time + 1.0;
	a[K.next_jump] = 0.0;
	a[K.grounded] = false;
	a[K.properties] = Dictionary();
	a[K.wire_y] = (double)(int64_t)p.get(K.ymp, 0) / 256.0;
	return a;
}

Dictionary CityController::new_actor(const Variant &k, const String &vid, const Array &pos, const Array &vel,
		double life, const Dictionary &extra) {
	Dictionary p = props_of(vid);
	Dictionary a = make(k, p, next_id);
	next_id += 1;
	a[K.pos] = arr2((double)pos[0], (double)pos[1]);
	a[K.vel] = arr2((double)vel[0], (double)vel[1]);
	a[K.expiry] = time + life;
	a.merge(extra, true);
	a[K.wire_y] = Array(a[K.pos])[1];
	actors[a[K.id]] = a;
	emit("create", d1(K.actor, a.duplicate(true)));
	return a;
}

void CityController::remove(Dictionary a, const Variant &reason) {
	Variant aid = a[K.id];
	if (retired.has(aid)) return;
	retired[aid] = true;
	actors.erase(aid);
	String k = a[K.kind];
	Dictionary d;
	d[K.actor] = a.duplicate(true);
	d[K.reason] = reason;
	d[K.quiet] = one_of(k, { "arm", "anchor", "claw", "worm", "wormpart" });
	emit("remove", d);
	Array kids = Array(a[K.children]).duplicate();
	for (int64_t i = 0; i < kids.size(); i++) {
		if (actors.has(kids[i])) remove(actors[kids[i]], K.INTERNAL);
	}
	bool by_hp = reason == K.HITPOINTS;
	if (one_of(k, { "flyer", "infantry", "skiff", "hawk", "copter" }) && by_hp) kills += 1;
	if (k == "copter" && by_hp) {
		new_actor(K.wreck, "city.ccopter", a[K.pos], arr2(el(a[K.vel], 0), 80.0), 5.0, d1(K.facing, a[K.facing]));
	}
	if (k == "skiff") {
		Array riders = actors.values();
		for (int64_t i = 0; i < riders.size(); i++) {
			Dictionary rider = riders[i];
			if (rider.get(K.carrier, Variant()) == aid) {
				rider[K.carrier] = Variant();
				rider[K.vel] = arr2(el(a[K.vel], 0) * 0.4, 0.0);
				props(rider, d1(K.MOVE, Dictionary()));
				pose(rider, 1);
			}
		}
	}
	if (k == "infantry" && actors.has(a.get(K.hawk, Variant()))) remove(actors[a[K.hawk]], K.INTERNAL);
}

Array CityController::add_damage(double value, int64_t objid, const Variant &player_id, const Variant &event_id) {
	if (!std::isfinite(value) || value < 0.0 || state == "waiting" || state == "done") return Array();
	if (!is_nil(event_id)) {
		Array pair;
		pair.push_back(player_id);
		pair.push_back(event_id);
		String key = UtilityFunctions::str(pair);
		if (seen_damage.has(key)) return Array();
		seen_damage[key] = true;
	}
	Variant found = actors.get(objid, Variant());
	if (is_nil(found)) return Array();
	Dictionary a = found;
	String k = a[K.kind];
	if (k == "clone" || k == "ghostshot") {
		world_sound(k == "clone" ? "hologramdeath" : "hologramzap");
		emit("hologram_dissipate", d2(K.id, (int64_t)a[K.id], K.value, value));
		remove(a, K.INTERNAL);
	} else if (value > 0.0 && one_of(k, { "midboss", "body", "claw", "tank" })) {
		if (k == "midboss") {
			Variant source = players.get(player_id, Variant());
			if (is_nil(source)) source = target(a, INF);
			a[K.hit_source] = !is_nil(source) ? Variant(Array(source).duplicate()) : Variant();
		}
		gated_damage(a, value);
	} else if (value > 0.0 && !is_nil(a[K.hp]) && (double)a[K.hp] > 0.0 && !one_of(k, { "arm", "hammer", "chain" })) {
		a[K.hp] = maxf(0.0, (double)a[K.hp] - value);
		if ((double)a[K.hp] == 0.0) {
			remove(a, K.HITPOINTS);
		} else {
			props(a, d1(K.HITPOINTS, roundi((double)a[K.hp])));
		}
	}
	return drain();
}

void CityController::gated_damage(Dictionary a, double value) {
	if (boss_kind) {
		boss_gated_damage(a, value);
	} else {
		mid_gated_damage(a, value);
	}
}

Array CityController::native_destroy(int64_t objid, int64_t reason) {
	Variant found = actors.get(objid, Variant());
	if (is_nil(found)) return Array();
	Dictionary a = found;
	String k = a[K.kind];
	if (one_of(k, { "shot", "missile", "bomb", "ghostshot" }) && reason >= 3 && reason <= 6) {
		if ((reason == 5 || reason == 6) && (k == "missile" || k == "bomb")) {
			impact(a);
		} else {
			const Variant *names[] = { &K.SHIELD, &K.DAMAGES, &K.BLOCKED, &K.LIFETIME };
			remove(a, *names[reason - 3]);
		}
	} else if (k == "clone" && reason >= 2 && reason <= 4) {
		world_sound("hologramdeath");
		remove(a, K.INTERNAL);
	} else if (one_of(k, { "cargo", "flyer", "infantry", "skiff", "hawk", "copter", "sentry" }) && reason == 2) {
		remove(a, K.HITPOINTS);
	}
	return drain();
}

void CityController::schedule(double delay, const char *callback, const Dictionary &data) {
	Dictionary e;
	e[K.at] = time + delay;
	e[K.callback] = String(callback);
	e.merge(data, true);
	pending.push_back(e);
}

Dictionary CityController::fire(const Dictionary &owner, const String &vid, Variant target_pos, Variant direction,
		const Variant &pos, const Variant &k, Dictionary extra) {
	Dictionary p = props_of(vid);
	double r[4];
	rect(K, p, r);
	double size0 = r[2], size1 = r[3];
	double ox, oy;
	if (!is_nil(pos)) {
		ox = el(pos, 0);
		oy = el(pos, 1);
	} else {
		center(K, owner, ox, oy);
	}
	double dir0, dir1;
	if (is_nil(direction)) {
		if (is_nil(target_pos)) target_pos = target(owner, INF);
		if (is_nil(target_pos)) target_pos = arr2(ox, oy + 300.0);
		double dx = el(target_pos, 0) - ox;
		double dy = el(target_pos, 1) - oy;
		double length = maxf(0.001, std::sqrt(dx * dx + dy * dy));
		dir0 = dx / length;
		dir1 = dy / length;
	} else {
		dir0 = el(direction, 0);
		dir1 = el(direction, 1);
	}
	String short_name = vid.get_slice(".", vid.get_slice_count(".") - 1);
	Dictionary projectile = entities[K.projectile];
	double speed = (double)extra.get(K.speed, projectile.get(short_name + "_speed", 183.11));
	extra.erase(K.speed);
	double life = (double)extra.get(K.life, (double)p.get(K.lifetime, 5000) / 1000.0);
	extra.erase(K.life);
	if (!extra.has(K.properties)) extra[K.properties] = Dictionary();
	Dictionary properties = extra[K.properties];
	if (k == K.shot || k == K.ghostshot) {
		Dictionary vel;
		vel[K.xvel] = roundi(dir0 * speed * 65536.0 / 1000.0);
		vel[K.yvel] = roundi(dir1 * speed * 65536.0 / 1000.0);
		properties[K.move] = d1(K.vel, vel);
		extra[K.wire_linear] = true;
	}
	if (k == K.bomb) {
		properties[K.blocktype] = (int64_t)0;
		properties[K.removetype] = (int64_t)0;
	}
	extra[K.owner] = (int64_t)owner[K.id];
	extra[K.facing] = (bool)p.get(K.rotate, false) ? roundi(Math::rad_to_deg(std::atan2(dir1, dir0))) : (int64_t)0;
	Dictionary shot = new_actor(k, vid, arr2(ox - size0 / 2.0, oy - size1 / 2.0), arr2(dir0 * speed, dir1 * speed),
			life, extra);
	static const char *const sounds[][2] = { { "jtshot", "shoot" }, { "jsshot", "snipe" }, { "csbullet", "sentryshootc" },
		{ "bshot", "mbshoot" }, { "gshot", "shoot" }, { "oshot", "sentryshootc" }, { "overseerb", "bomb" },
		{ "tmissile", "transpmissile" }, { "cmissile", "coptermissile" } };
	for (const auto &pair : sounds) {
		if (short_name == pair[0]) {
			sound(shot, pair[1]);
			break;
		}
	}
	return shot;
}

void CityController::pending_fire(const Dictionary &e) {
	Variant found = actors.get(e[K.owner], Variant());
	if (is_nil(found) || state == "done") return;
	fire(found, String(e[K.vid]), e.get(K.target, Variant()), e.get(K.direction, Variant()), Variant(),
			String(e.get(K.shotkind, "shot")), Dictionary());
}

void CityController::impact(Dictionary a) {
	if (retired.has(a[K.id])) return;
	if (a[K.kind] == K.missile) {
		Dictionary p = entities[K.projectile];
		Variant tgt = target(a, INF);
		double cx, cy;
		center(K, a, cx, cy);
		double angle = !is_nil(tgt) ? std::atan2(el(tgt, 1) - cy, el(tgt, 0) - cx) : (double)a.get(K.heading, PI / 2.0);
		bool large = (bool)a.get(K.large, false);
		int64_t count = (int64_t)p[large ? "flak_large_count" : "flak_count"];
		Array vectors;
		for (int64_t i = 0; i < count; i++) {
			double v0, v1;
			if (large) {
				double xs = p["flak_large_x_speed"];
				v0 = rng->randf_range(-xs, xs);
				v1 = rng->randf_range((double)p["flak_large_y_min"], (double)p["flak_large_y_max"]);
			} else {
				double half = p["flak_small_half_angle"];
				// (a double, as GDScript has it: the binding returns a float, whose
				// deg_to_rad overload would work in float32)
				double t = angle + Math::deg_to_rad((double)rng->randf_range(-half, half));
				double spd = (double)p["flak_speed"] * rng->randf_range(0.6, 1.5);
				v0 = gcos(t) * spd;
				v1 = gsin(t) * spd;
			}
			Array velocity = arr2(v0, v1);
			double speed = std::sqrt(v0 * v0 + v1 * v1);
			Dictionary flak = d1(K.speed, speed);
			// the normal Vanquished's own hit for each kind of flak (projectile
			// flak_large_damage / flak_damage, MEASURED); r4 (Elite) the template's
			Variant hit = p.get(large ? "flak_large_damage" : "flak_damage", Variant());
			if (!is_nil(hit)) flak[K.properties] = d1(K.damage, (int64_t)hit);
			fire(a, "city.cflak", Variant(), arr2(v0 / speed, v1 / speed), Variant(), K.shot, flak);
			vectors.push_back(velocity);
		}
		world_sound(large ? "transpmissilex" : "coptermissilex");
		Dictionary d;
		d[K.id] = (int64_t)a[K.id];
		d[K.count] = count;
		d[K.vid] = a[K.vid];
		d[K.velocities] = vectors;
		emit("cluster_split", d);
	} else if (a[K.kind] == K.bomb) {
		Array pos = a[K.pos];
		new_actor(K.blast, "city.overseerbx", arr2((double)pos[0] - 24.0, (double)pos[1] - 24.0), arr2(0.0, 0.0), 0.5,
				Dictionary());
		world_sound("bombx");
		emit("bomb_explode", d1(K.id, (int64_t)a[K.id]));
	}
	remove(a, K.BLOCKED);
}

Dictionary CityController::spawn_flyer(Variant pos) {
	String vid = rng->randi_range(0, 1) == 0 ? "city.jtroop" : "city.jsnipe";
	if (is_nil(pos)) pos = arr2(rng->randf_range(-1800.0, 2800.0), -1248.0);
	Dictionary extra;
	extra[K.next_attack] = time + rng->randf_range(0.05, 0.5);
	extra[K.mode] = "approach";
	extra[K.mode_until] = time + 0.05;
	return new_actor(K.flyer, vid, pos, arr2(0.0, 0.0), INF, extra);
}

Dictionary CityController::spawn_infantry(const Array &pos, const Variant &carrier, String vid, int64_t facing) {
	if (vid.is_empty()) {
		static const char *const kinds[] = { "city.baller", "city.gunner", "city.petter" };
		vid = kinds[rng->randi_range(0, 2)];
	}
	Dictionary a = new_actor(K.infantry, vid, pos, arr2(0.0, 0.0), INF, d2(K.carrier, carrier, K.facing, facing));
	anim(a, vid == "city.baller" ? 7 : 8, 0.66);
	double p0 = pos[0], p1 = pos[1];
	if (vid == "city.baller") {
		Dictionary hammer =
				new_actor(K.hammer, "city.bball", arr2(p0 - 32.0, p1 + 20.0), arr2(0.0, 0.0), INF, d1(K.owner, a[K.id]));
		a[K.hammer] = hammer[K.id];
		AR(a[K.children]).push_back(hammer[K.id]);
		for (int i = 0; i < 3; i++) {
			Dictionary link = new_actor(K.chain, "city.bchain", pos, arr2(0.0, 0.0), INF, d1(K.owner, a[K.id]));
			AR(a[K.children]).push_back(link[K.id]);
		}
	}
	if (vid == "city.petter") {
		Dictionary hawk = new_actor(K.hawk, "city.hawk", arr2(p0 - 24.0, p1), arr2(0.0, 0.0), INF, d1(K.owner, a[K.id]));
		a[K.hawk] = hawk[K.id];
		anim(hawk, 1, 0.264);
	}
	return a;
}

Variant CityController::spawn_formation(int64_t side, bool initial) {
	int64_t skiffs = 0;
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		if (Dictionary(rows[i])[K.kind] == K.skiff) skiffs += 1;
	}
	if (skiffs >= (int64_t)Dictionary(entities[K.npc])["formation_cap"]) return Variant();
	double x = side == 0 ? -2176.0 : 3232.0;
	double y = rng->randf_range(25.0, 352.0);
	Array stop = skiff_stop(side, y);
	Dictionary extra;
	extra[K.facing] = (int64_t)(side == 0 ? 0 : 180);
	extra[K.stop_x] = stop[0];
	extra[K.platform_edge] = stop[1];
	extra[K.entering] = true;
	extra[K.max_speed] = rng->randf_range(390.625, 453.125);
	extra[K.arrived] = false;
	extra[K.next_attack] = time;
	extra[K.depart] = time + (initial ? rng->randf_range(0.0, 9.0) : 0.66);
	Dictionary carrier = new_actor(K.skiff, "city.skiff", arr2(x, y), arr2(0.0, 0.0), INF, extra);
	spawn_infantry(arr2(x + 36.0, y - 20.0), carrier[K.id], "", (int64_t)carrier[K.facing]);
	return carrier;
}

Array CityController::ground_physics(Dictionary a, double dt) {
	return move_actor(a, dt, (double)Dictionary(entities[K.npc])["gravity_px_s2"], true);
}

void CityController::hammer_step(const Dictionary &a) {
	Variant found = actors.get(a.get(K.hammer, Variant()), Variant());
	if (is_nil(found)) return;
	Dictionary h = found;
	bool active = (double)a.get(K.hammer_start, INF) <= time && time <= (double)a.get(K.hammer_until, -1.0);
	double sign = (int64_t)a[K.facing] == 0 ? 1.0 : -1.0;
	double distance = active ? 180.0 : 35.0;
	double cx, cy;
	center(K, a, cx, cy);
	h[K.pos] = arr2(cx + sign * distance - 16.0, cy - 16.0);
	if (h.get(K.active, Variant()) != Variant(active)) {
		h[K.active] = active;
		// (the ball's template hit: r4's 15; the normal Vanquished's 10)
		props(h, d2(K.TERRAINTYPE, (int64_t)(active ? 1 : 0), K.DAMAGE,
				active ? (int64_t)props_of("city.bball").get(K.damage, 15) : (int64_t)0));
		if (active) emit("hammer_extended", d1(K.id, (int64_t)h[K.id]));
	}
	int64_t n = 0;
	Array children = a[K.children];
	for (int64_t i = 0; i < children.size(); i++) {
		Variant cid = children[i];
		if (actors.has(cid) && Dictionary(actors[cid])[K.kind] == K.chain) {
			n += 1;
			DI(actors[cid])[K.pos] = arr2(cx + sign * distance * (double)n / 4.0 - 6.0, cy - 6.0);
		}
	}
}

Dictionary CityController::launch_missile(const Dictionary &a, bool large) {
	double cx, cy;
	center(K, a, cx, cy);
	Array origin = arr2(cx, cy);
	if (large) {
		origin = emit_point(a, 2, 0);
	} else if (!Array(Dictionary(emitters.get(a[K.vid], Dictionary())).get("1", Array())).is_empty()) {
		origin = emit_point(a, 1, 0);
	}
	Dictionary extra;
	extra[K.large] = large;
	extra[K.armed] = !large;
	extra[K.heading] = large ? -PI / 2.0 : PI / 2.0;
	extra[K.properties] = large ? d2(K.damage, (int64_t)0, K.blocktype, (int64_t)0) : Dictionary();
	Dictionary mis =
			fire(a, large ? "city.tmissile" : "city.cmissile", Variant(), arr2(0.0, large ? -1.0 : 1.0), origin, K.missile, extra);
	mis[K.vel] = arr2(0.0, large ? -10.0 : 10.0);
	if (large) props(mis, d2(K.DAMAGE, (int64_t)0, K.BLOCKTYPE, (int64_t)0));
	return mis;
}

void CityController::projectiles_step(double dt) {
	Dictionary r = entities[K.projectile];
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary a = rows[i];
		if (retired.has(a[K.id])) continue;
		String k = a[K.kind];
		if (k == "wreck") {
			Array vel = a[K.vel];
			vel[1] = (double)vel[1] + 350.0 * dt;
			Array pos = a[K.pos];
			a[K.pos] = arr2((double)pos[0] + (double)vel[0] * dt, (double)pos[1] + (double)vel[1] * dt);
		}
		if (time >= (double)a[K.expiry]) {
			if (k == "missile" || k == "bomb") {
				impact(a);
			} else {
				remove(a, K.LIFETIME);
			}
			continue;
		}
		if (!one_of(k, { "shot", "ghostshot", "missile", "bomb" })) continue;
		if (k == "missile") {
			Variant tgt = target(a, INF);
			if (!is_nil(tgt)) {
				double cx, cy;
				center(K, a, cx, cy);
				double tx = el(tgt, 0), ty = el(tgt, 1);
				double angle = std::atan2(ty - cy, tx - cx);
				double diff = Math::fposmod(angle - (double)a[K.heading] + PI, TAU) - PI;
				double turn = Math::deg_to_rad((double)r["missile_turn_deg_s"]) * dt;
				a[K.heading] = (double)a[K.heading] + maxf(-turn, minf(turn, diff));
				double previous_dy = a.get(K.target_dy, ty - cy);
				a[K.target_dy] = ty - cy;
				bool close = dist(cx, cy, tx, ty) < 110.0;
				bool crossed = previous_dy * (double)a[K.target_dy] <= 0.0 && std::abs(tx - cx) < 600.0;
				bool aligned = std::abs((double)a[K.target_dy]) < 36.0 && std::abs(tx - cx) < 420.0;
				if (time - (double)a[K.born] > 0.10 && (close || crossed || aligned)) {
					impact(a);
					continue;
				}
			}
			double speed = minf((double)r["missile_max_speed"], 10.0 + (time - (double)a[K.born]) * (double)r["missile_accel"]);
			double heading = a[K.heading];
			a[K.vel] = arr2(gcos(heading) * speed, gsin(heading) * speed);
			if (!(bool)a[K.armed] && time - (double)a[K.born] >= (double)r["large_arm_s"]) {
				a[K.armed] = true;
				props(a, d2(K.DAMAGE, (int64_t)15, K.BLOCKTYPE, (int64_t)4));
				emit("missile_armed", d1(K.id, (int64_t)a[K.id]));
			}
			if (!(bool)a[K.large] && time >= (double)a.get(K.next_trail, 0.0)) {
				new_actor(K.blast, "city.cmissilet", a[K.pos], arr2(0.0, 0.0), 1.8, Dictionary());
				a[K.next_trail] = time + 0.18;
			}
		}
		if (k == "bomb") {
			Array vel = a[K.vel];
			vel[1] = (double)vel[1] + (double)r["bomb_gravity"] * dt;
		}
		Array old = Array(a[K.pos]).duplicate();
		Array vel = a[K.vel];
		Array now = arr2((double)old[0] + (double)vel[0] * dt, (double)old[1] + (double)vel[1] * dt);
		bool collide = k == "bomb" || (k == "missile" && (bool)a[K.armed]) || (k == "shot" && a[K.vid] != Variant("city.bshot"));
		bool found = false;
		double best_t = 0.0;
		int64_t best_id = 0;
		Array best_box;
		if (collide) {
			Array size = a[K.size];
			Array entries = solid_grid->query(motion_bounds(old, now, size));
			for (int64_t j = 0; j < entries.size(); j++) {
				Array entry = entries[j];
				int64_t oid = entry[1];
				if (oid != 0 && !actors.has(oid)) continue;
				double t = sweep(old, now, size, entry[0]);
				if (t >= 0.0 && (!found || t < best_t)) {
					found = true;
					best_t = t;
					best_id = oid;
					best_box = entry[0];
				}
			}
		}
		if (found) {
			double t2 = best_t;
			Array box = best_box;
			a[K.pos] = arr2((double)old[0] + ((double)now[0] - (double)old[0]) * t2,
					(double)old[1] + ((double)now[1] - (double)old[1]) * t2);
			Variant cargo = actors.get(best_id, Variant());
			if (!is_nil(cargo) && Dictionary(cargo)[K.kind] == K.cargo) {
				cargo_damage(best_id, (double)Dictionary(dynamic_templates[a[K.vid]]).get(K.damage, 15), a);
			}
			if (k == "bomb") {
				Array size = a[K.size];
				int axis = (double)old[1] + (double)size[1] <= (double)box[1] + 2.0 ||
								(double)old[1] >= (double)box[1] + (double)box[3] - 2.0
						? 1
						: 0;
				Array bvel = a[K.vel];
				double sign = (double)bvel[axis] > 0.0 ? 1.0 : -1.0;
				Array pos = a[K.pos];
				pos[axis] = (double)pos[axis] - sign * 0.2;
				bvel[axis] = (double)bvel[axis] * -0.55;
				emit("bomb_bounce", d1(K.id, (int64_t)a[K.id]));
			} else if (k == "missile") {
				impact(a);
			} else {
				remove(a, K.BLOCKED);
			}
		} else {
			a[K.pos] = now;
		}
	}
}

void CityController::worm_step(double dt) {
	Dictionary r = entities[K.worm];
	// the normal Vanquished has no sand worm (entities worm.enabled false)
	if (!(bool)r.get("enabled", true)) return;
	if (is_nil(worm) && time >= next_worm) {
		Array targets = players.values();
		Array tgt;
		if (!targets.is_empty()) {
			tgt = targets[rng->randi_range(0, targets.size() - 1)];
		} else {
			tgt = arr2(800.0, 900.0);
		}
		double x = maxf(-650.0, minf(kind == "mid" ? 2500.0 : 1600.0, (double)tgt[0] + rng->randf_range(-180.0, 180.0)));
		Array trail;
		for (int64_t i = 60; i > -1; i--) {
			trail.push_back(arr2(x, 1088.0 + (double)i * 8.0));
		}
		Dictionary extra;
		extra[K.hp] = Variant();
		extra[K.facing] = (int64_t)270;
		extra[K.pose] = (int64_t)3;
		extra[K.trail] = trail;
		Dictionary head = new_actor(K.worm, "city.whead", arr2(x, 1088.0), arr2(0.0, -(double)r[K.launch_speed]), INF, extra);
		worm = head[K.id];
		int64_t segments = (int64_t)r[K.segments];
		for (int64_t n = 0; n < segments; n++) {
			Dictionary pe;
			pe[K.hp] = Variant();
			pe[K.facing] = (int64_t)270;
			pe[K.pose] = (int64_t)3;
			pe[K.owner] = head[K.id];
			Dictionary part = new_actor(K.wormpart, "city.wbody", arr2(x, 1088.0 + (double)(n + 1) * (double)r[K.spacing]),
					arr2(0.0, 0.0), INF, pe);
			AR(head[K.children]).push_back(part[K.id]);
		}
		emit("worm_eruption", d2(K.id, (int64_t)head[K.id], K.x, x));
	}
	Variant found = !is_nil(worm) ? actors.get(worm, Variant()) : Variant();
	if (is_nil(found)) return;
	Dictionary head2 = found;
	Array vel = head2[K.vel];
	vel[1] = (double)vel[1] + (double)r[K.gravity] * dt;
	Array hp = head2[K.pos];
	head2[K.pos] = arr2((double)hp[0] + (double)vel[0] * dt, (double)hp[1] + (double)vel[1] * dt);
	Variant tgt2 = target(head2, INF);
	if (!is_nil(tgt2) && el(head2[K.pos], 1) < 750.0) {
		double cx, cy;
		center(K, head2, cx, cy);
		Array v = head2[K.vel];
		v[0] = approach(v[0], maxf(-180.0, minf(180.0, (el(tgt2, 0) - cx) * 0.25)), 75.0 * dt);
	}
	Array trail2 = head2[K.trail];
	trail2.push_back(Array(head2[K.pos]).duplicate());
	if (trail2.size() > 500) {
		head2[K.trail] = trail2.slice(100);
		trail2 = head2[K.trail];
	}
	Array hv = head2[K.vel];
	head2[K.facing] = roundi(Math::rad_to_deg(std::atan2((double)hv[1], (double)hv[0])));
	int64_t n2 = 0;
	Array children = head2[K.children];
	double spacing = r[K.spacing];
	for (int64_t c = 0; c < children.size(); c++) {
		n2 += 1;
		Variant pf = actors.get(children[c], Variant());
		if (is_nil(pf)) continue;
		Dictionary a = pf;
		double remaining = (double)n2 * spacing;
		Array last = trail2[trail2.size() - 1];
		for (int64_t j = trail2.size() - 2; j > -1; j--) {
			Array point = trail2[j];
			double l0 = last[0], l1 = last[1], q0 = point[0], q1 = point[1];
			double distance = dist(l0, l1, q0, q1);
			if (distance >= remaining) {
				double ratio = remaining / maxf(0.001, distance);
				a[K.pos] = arr2(l0 + (q0 - l0) * ratio, l1 + (q1 - l1) * ratio);
				a[K.facing] = roundi(Math::rad_to_deg(std::atan2(l1 - q1, l0 - q0)));
				break;
			}
			remaining -= distance;
			last = point;
		}
	}
	if ((double)Array(head2[K.vel])[1] > 0.0 && el(head2[K.pos], 1) > 1650.0) {
		remove(head2, K.INTERNAL);
		worm = Variant();
		next_worm = time + rng->randf_range((double)r[K.wait_min_s], (double)r[K.wait_max_s]);
	}
}

void CityController::victory() {
	if (state == "done") return;
	state = "done";
	pending = Array();
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary a = rows[i];
		String k = a[K.kind];
		if (!one_of(k, { "cargo", "corpse", "cart" })) remove(a, K.INTERNAL);
	}
	emit("victory");
}

void CityController::encounter_step(double dt) {
	if (boss_kind) {
		boss_encounter_step(dt);
	} else {
		mid_encounter_step(dt);
	}
}

void CityController::call_back(const Dictionary &e) {
	String name = e[K.callback];
	if (name == "npc_emit") {
		npc_emit(e);
	} else if (name == "skiff_lob") {
		skiff_lob(e);
	} else if (name == "mid_emit") {
		mid_emit(e);
	} else if (name == "tank_slam") {
		tank_slam(e);
	} else if (name == "tank_missile") {
		tank_missile(e);
	} else if (name == "body_emit") {
		body_emit(e);
	} else if (name == "body_round") {
		body_round(e);
	} else if (name == "pending_fire") {
		pending_fire(e);
	} else {
		ERR_PRINT("CityController: unknown callback " + name);
	}
}

void CityController::wire_pass() {
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary a = rows[i];
		String k = a[K.kind];
		if (k == "cargo") {
			Array pos = a[K.pos];
			if ((double)a.get(K.wire_y, pos[1]) != (double)pos[1]) {
				emit("move", d2(K.id, (int64_t)a[K.id], K.pos, pos.duplicate()));
			}
			a[K.wire_y] = pos[1];
		}
		if (!one_of(k, { "sentry", "cargo", "blast", "fx", "cart", "arm", "anchor", "tank_wreck" }) &&
				!(bool)a.get(K.wire_linear, false)) {
			emit("move", d2(K.id, (int64_t)a[K.id], K.pos, Array(a[K.pos]).duplicate()));
		}
		if (k == "missile") {
			props(a, d1(K.FACING, roundi(Math::rad_to_deg((double)a[K.heading]))));
		}
		if ((k == "worm" || k == "wormpart") && a.get(K.wire_facing, Variant()) != a[K.facing]) {
			a[K.wire_facing] = a[K.facing];
			props(a, d1(K.FACING, a[K.facing]));
		}
	}
}

Array CityController::step(double dt) {
	if (!std::isfinite(dt) || dt < 0.0) return drain();
	if (state == "waiting") return drain();
	double end = time + dt;
	while (time < end - 1e-9) {
		double sub = minf(1.0 / 60.0, end - time);
		time += sub;
		if (boss_kind) cargo_step(sub);
		Array entries, carts, plat;
		tick_boxes = solids.duplicate();
		Array rows = actors.values();
		for (int64_t i = 0; i < rows.size(); i++) {
			Dictionary a = rows[i];
			String k = a[K.kind];
			bool is_cargo = k == "cargo";
			if (!is_cargo && k != "cart") continue;
			Array pos = a[K.pos];
			Array size = a[K.size];
			Array box;
			box.push_back(pos[0]);
			box.push_back(pos[1]);
			box.push_back(size[0]);
			box.push_back(size[1]);
			Array entry;
			entry.push_back(box);
			if (is_cargo) {
				entry.push_back((int64_t)a[K.id]);
				entries.push_back(entry);
				tick_boxes.push_back(box);
			} else {
				entry.push_back((int64_t)0);
				carts.push_back(box);
				plat.push_back(entry);
			}
		}
		solid_grid = grid(entries, static_solid_grid);
		tick_surfaces = tick_boxes.duplicate();
		tick_surfaces.append_array(ledges);
		tick_surfaces.append_array(carts);
		platform_grid = grid(plat, static_platform_grid);
		std::vector<Due> due;
		Array keep;
		for (int64_t i = 0; i < pending.size(); i++) {
			Dictionary e = pending[i];
			double at = e[K.at];
			if (at <= time + 1e-9) {
				due.push_back({ e, at });
			} else {
				keep.push_back(e);
			}
		}
		if (!due.empty()) {
			SortArray<Due, DueBefore> sorter;
			sorter.sort(due.data(), (int64_t)due.size());
		}
		pending = keep;
		for (const Due &d : due) {
			call_back(d.e);
		}
		if (state != "done") {
			encounter_step(sub);
			npcs_step(sub);
			worm_step(sub);
		}
		projectiles_step(sub);
		if (state != "done" && time >= next_contacts) {
			next_contacts = time + 0.10;
			cargo_contacts();
		}
		if (time >= next_wire) {
			next_wire = time + 0.05;
			wire_pass();
		}
	}
	return drain();
}

Dictionary CityController::status() const {
	Dictionary counts;
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Variant k = Dictionary(rows[i])[K.kind];
		counts[k] = (int64_t)counts.get(k, 0) + 1;
	}
	Dictionary out;
	out[K.time] = time;
	out[K.state] = state;
	out[K.phase] = phase;
	out[K.kills] = kills;
	out[K.boss_hp] = !is_nil(boss) ? Dictionary(boss)[K.hp] : Variant();
	out[K.counts] = counts;
	if (boss_kind) {
		Dictionary claw_hp;
		for (int64_t i = 0; i < claws.size(); i++) {
			if (actors.has(claws[i])) claw_hp[claws[i]] = Dictionary(actors[claws[i]])[K.hp];
		}
		Dictionary more;
		more[K.round] = round_number;
		more[K.target] = UtilityFunctions::str(locked_target);
		more[K.opening_spawned] = opening_spawned;
		more[K.claws] = claw_hp;
		more[K.special_final] = special_final;
		out.merge(more, true);
	}
	return out;
}

Dictionary CityController::internals() const {
	Dictionary out;
	out["time"] = time;
	out["state"] = state;
	out["phase"] = phase;
	out["actors"] = actors;
	out["pending"] = pending;
	out["players"] = players;
	out["retired"] = retired;
	out["seen_damage"] = seen_damage;
	out["next_id"] = next_id;
	out["next_wire"] = next_wire;
	out["kills"] = kills;
	out["boss"] = boss;
	out["next_worm"] = next_worm;
	out["worm"] = worm;
	out["contact_cooldowns"] = contact_cooldowns;
	out["next_contacts"] = next_contacts;
	if (boss_kind) {
		out["opening_spawned"] = opening_spawned;
		out["next_opening"] = next_opening;
		out["stage_at"] = stage_at;
		out["tanks"] = tanks;
		out["next_copter"] = next_copter;
		out["next_formation"] = next_formation;
		out["next_tank_fly"] = next_tank_fly;
		out["locked_target"] = locked_target;
		out["ramp_at"] = ramp_at;
		out["final_at"] = final_at;
		out["claws"] = claws;
		out["motion"] = motion;
		out["round_number"] = round_number;
		out["last_burst"] = last_burst;
		out["special_final"] = special_final;
	} else {
		Array carts, lanes;
		for (int i = 0; i < 4; i++) {
			carts.push_back(next_cart[i]);
			lanes.push_back(lane_unlocked[i]);
		}
		out["next_cart"] = carts;
		out["lane_unlocked"] = lanes;
		out["next_flyer"] = next_flyer;
		out["boss_started"] = boss_started;
		out["motion"] = motion;
		out["next_clone"] = next_clone;
		out["reposition"] = reposition;
		out["death_at"] = death_at;
	}
	return out;
}

// ---------------------------------------------------------------- collision

void CityController::cargo_step(double dt) {
	std::vector<Crate> cargo;
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary a = rows[i];
		if (a[K.kind] == K.cargo) cargo.push_back({ a, el(a[K.pos], 1) });
	}
	if (!cargo.empty()) {
		SortArray<Crate, HigherY> sorter;
		sorter.sort(cargo.data(), (int64_t)cargo.size());
	}
	std::unordered_map<int64_t, std::vector<size_t>> columns;
	for (size_t i = 0; i < cargo.size(); i++) {
		double bx = el(cargo[i].row[K.pos], 0);
		double bw = el(cargo[i].row[K.size], 0);
		for (int64_t k = floori(bx / 64.0); k < floori((bx + bw) / 64.0) + 1; k++) {
			columns[k].push_back(i);
		}
	}
	for (size_t i = 0; i < cargo.size(); i++) {
		Dictionary a = cargo[i].row;
		Array pos = a[K.pos];
		Array size = a[K.size];
		double x = pos[0];
		double y = pos[1];
		double w = size[0];
		double h = size[1];
		double bottom = y + h;
		Array vel = a[K.vel];
		vel[1] = (double)vel[1] + 781.25 * dt;
		double end = y + (double)vel[1] * dt;
		double top = INF;
		double low = minf(bottom - 0.05, end + h);
		Array band;
		band.push_back(x);
		band.push_back(low);
		band.push_back(w);
		band.push_back(maxf(bottom - 0.05, end + h) - low);
		Array entries = fixed_grid->query_all(band);
		for (int64_t j = 0; j < entries.size(); j++) {
			Array box = Array(entries[j])[0];
			double b0 = box[0], b1 = box[1], b2 = box[2];
			if (minf(x + w, b0 + b2) - maxf(x, b0) > 1.0 && bottom <= b1 + 0.05 && end + h >= b1) top = minf(top, b1);
		}
		Variant id = a[K.id];
		for (int64_t k = floori(x / 64.0); k < floori((x + w) / 64.0) + 1; k++) {
			auto col = columns.find(k);
			if (col == columns.end()) continue;
			for (size_t j : col->second) {
				Dictionary b = cargo[j].row;
				Variant bid = b[K.id];
				if (bid == id || !actors.has(bid)) continue;
				double bx = el(b[K.pos], 0);
				double by = el(b[K.pos], 1);
				if (minf(x + w, bx + el(b[K.size], 0)) - maxf(x, bx) > 1.0 && bottom <= by + 0.05 && end + h >= by) {
					top = minf(top, by);
				}
			}
		}
		if (top < INF) {
			end = top - h;
			vel[1] = 0.0;
		}
		pose(a, top < INF ? 4 : 1);
		if (std::abs(end - y) > 0.001) {
			if (!(bool)a.get(K.falling, false)) emit("cargo_fall", d2(K.id, (int64_t)a[K.id], K.from_y, y));
			a[K.falling] = true;
			AR(a[K.pos])[1] = end;
		} else if ((bool)a.get(K.falling, false)) {
			a[K.falling] = false;
			emit("cargo_landed", d2(K.id, (int64_t)a[K.id], K.y, end));
		}
	}
}

void CityController::claw_crush(int64_t oid, const Dictionary &claw) {
	Variant found = actors.get(oid, Variant());
	if (!is_nil(found) && Dictionary(found)[K.kind] == K.cargo) {
		remove(found, K.HITPOINTS);
		emit("claw_crush", d2(K.id, oid, K.claw, (int64_t)claw[K.id]));
	}
}

void CityController::cargo_damage(int64_t oid, double value, const Variant &attacker) {
	Variant found = actors.get(oid, Variant());
	if (is_nil(found) || Dictionary(found)[K.kind] != K.cargo) return;
	Dictionary cargo = found;
	if (!is_nil(attacker)) {
		String key = String::num_int64((int64_t)Dictionary(attacker)[K.id]) + "|" + String::num_int64(oid);
		if (time < (double)contact_cooldowns.get(key, 0.0)) return;
		contact_cooldowns[key] = time + 0.5;
	}
	cargo[K.hp] = maxf(0.0, (double)cargo[K.hp] - value);
	emit("damage_visual", d2(K.id, oid, K.value, roundi(value)));
	if ((double)cargo[K.hp] <= 0.0) {
		remove(cargo, K.HITPOINTS);
	} else {
		props(cargo, d1(K.HITPOINTS, ceili((double)cargo[K.hp])));
	}
}

Array CityController::move_actor(Dictionary a, double dt, double gravity, bool platforms) {
	Array old = Array(a[K.pos]).duplicate();
	Array size = a[K.size];
	double w = size[0];
	double h = size[1];
	Array vel = a[K.vel];
	vel[1] = (double)vel[1] + gravity * dt;
	Array proposed = arr2((double)old[0] + (double)vel[0] * dt, (double)old[1] + (double)vel[1] * dt);
	String k = a[K.kind];
	bool wormy = k == "worm" || k == "wormpart";
	Array boxes;
	Array found = solid_grid->query(motion_bounds(old, proposed, size));
	for (int64_t i = 0; i < found.size(); i++) {
		Array entry = found[i];
		if (!wormy || (int64_t)entry[1] != 0) boxes.push_back(entry);
	}
	if ((bool)a.get(K.entering, false)) {
		double left = scene[K.left];
		double right = scene[K.right];
		Array kept;
		for (int64_t i = 0; i < boxes.size(); i++) {
			Array entry = boxes[i];
			Array b = entry[0];
			if ((int64_t)entry[1] != 0 || ((double)b[0] + (double)b[2] > left + 64.0 && (double)b[0] < right - 64.0)) {
				kept.push_back(entry);
			}
		}
		boxes = kept;
	}
	Array contacts;
	Array blocked;
	blocked.push_back(false);
	blocked.push_back(false);
	double pos[2] = { old[0], old[1] };
	for (int64_t i = 0; i < boxes.size(); i++) {
		Array entry = boxes[i];
		Array box = entry[0];
		if (!overlap(pos[0], pos[1], w, h, box)) continue;
		double b0 = box[0], b1 = box[1], b2 = box[2], b3 = box[3];
		double choices[4][3] = { { std::abs(pos[0] + w - b0), 0, -1 }, { std::abs(b0 + b2 - pos[0]), 0, 1 },
			{ std::abs(pos[1] + h - b1), 1, -1 }, { std::abs(b1 + b3 - pos[1]), 1, 1 } };
		const double *pick = choices[0];
		for (const auto &c : choices) {
			if (c[0] < pick[0] || (c[0] == pick[0] && (c[1] < pick[1] || (c[1] == pick[1] && c[2] < pick[2])))) pick = c;
		}
		int axis = (int)pick[1];
		pos[axis] += pick[2] * minf(8.0, pick[0] + 0.01);
		blocked[axis] = true;
		contacts.push_back(entry[1]);
	}
	for (int axis = 0; axis < 2; axis++) {
		double delta = (double)vel[axis] * dt;
		int other = 1 - axis;
		double extent = size[axis];
		double tgt = pos[axis] + delta;
		for (int64_t i = 0; i < boxes.size(); i++) {
			Array entry = boxes[i];
			Array box = entry[0];
			int64_t oid = entry[1];
			if (oid != 0 && !actors.has(oid)) continue;
			double bo = box[other], bos = box[other + 2], ba = box[axis], bas = box[axis + 2];
			if (pos[other] + (double)size[other] <= bo + 0.01 || pos[other] >= bo + bos - 0.01) continue;
			if (delta > 0.0 && pos[axis] + extent <= ba + 0.1 && tgt + extent >= ba) {
				tgt = minf(tgt, ba - extent);
				blocked[axis] = true;
				contacts.push_back(oid);
			} else if (delta < 0.0 && pos[axis] >= ba + bas - 0.1 && tgt <= ba + bas) {
				tgt = maxf(tgt, ba + bas);
				blocked[axis] = true;
				contacts.push_back(oid);
			}
		}
		pos[axis] = tgt;
	}
	a[K.grounded] = (bool)blocked[1] && (double)vel[1] >= 0.0;
	if (platforms && (double)vel[1] >= 0.0) {
		Array plats = platform_grid->query(motion_bounds(old, arr2(pos[0], pos[1]), size));
		for (int64_t i = 0; i < plats.size(); i++) {
			Array b = Array(plats[i])[0];
			double b0 = b[0], b1 = b[1], b2 = b[2];
			if ((double)old[1] + h <= b1 + 1.0 && pos[1] + h >= b1 && pos[0] + w > b0 && pos[0] < b0 + b2) {
				pos[1] = minf(pos[1], b1 - h);
				a[K.grounded] = true;
				blocked[1] = true;
			}
		}
	}
	a[K.pos] = arr2(pos[0], pos[1]);
	for (int axis = 0; axis < 2; axis++) {
		if ((bool)blocked[axis]) vel[axis] = 0.0;
	}
	Dictionary tp = dynamic_templates.get(a[K.vid], Dictionary());
	double damage = (double)a.get(K.contact_damage, tp.get(K.damage, tp.get(K.hitboxdamage, 15)));
	Dictionary unique;
	for (int64_t i = 0; i < contacts.size(); i++) {
		unique[contacts[i]] = true;
	}
	Array ukeys = unique.keys();
	for (int64_t i = 0; i < ukeys.size(); i++) {
		int64_t oid = ukeys[i];
		if (oid != 0) {
			if (a[K.kind] == K.claw) {
				claw_crush(oid, a);
			} else {
				cargo_damage(oid, damage, a);
			}
		}
	}
	a[K.blocked] = blocked;
	a[K.contact_ids] = ukeys;
	return blocked;
}

void CityController::cargo_contacts() {
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary a = rows[i];
		String k = a[K.kind];
		if (!one_of(k, { "flyer", "infantry", "skiff", "hawk", "copter", "claw", "arm", "hammer", "blast", "worm",
					"wormpart" })) {
			continue;
		}
		if (k == "hammer" && !(bool)a.get(K.active, false)) continue;
		Dictionary p = dynamic_templates.get(a[K.vid], Dictionary());
		double value = p.get(K.damage, 0);
		if (value == 0.0) value = p.get(K.hitboxdamage, 0);
		if (value <= 0.0) continue;
		Array pos = a[K.pos];
		Array size = a[K.size];
		Array r;
		r.push_back((double)pos[0] - 1.0);
		r.push_back((double)pos[1] - 1.0);
		r.push_back((double)size[0] + 2.0);
		r.push_back((double)size[1] + 2.0);
		Array entries = solid_grid->query(r);
		for (int64_t j = 0; j < entries.size(); j++) {
			Array entry = entries[j];
			int64_t oid = entry[1];
			if (oid != 0 && overlap(r[0], r[1], r[2], r[3], entry[0])) {
				if (k == "claw") {
					claw_crush(oid, a);
				} else {
					cargo_damage(oid, value, a);
				}
			}
		}
	}
}

// ---------------------------------------------------------------- npcs

Array CityController::emit_point(const Dictionary &a, int64_t slot, int64_t index) const {
	Array points = Dictionary(emitters.get(a[K.vid], Dictionary())).get(String::num_int64(slot), Array());
	Dictionary point;
	if (!points.is_empty()) {
		point = points[mini(index, points.size() - 1)];
	} else {
		point[K.x] = 0.0;
		point[K.y] = -el(a[K.size], 1) / 2.0;
		point[K.time] = (int64_t)0;
	}
	double sign = (int64_t)a[K.facing] == 0 ? 1.0 : -1.0;
	Array pos = a[K.pos];
	Array size = a[K.size];
	return arr2((double)pos[0] + (double)size[0] / 2.0 + sign * (double)point[K.x], (double)pos[1] + (double)size[1] + (double)point[K.y]);
}

void CityController::start_volley(Dictionary a, const Array &tgt) {
	double cx, cy;
	center(K, a, cx, cy);
	double dx = (double)tgt[0] - cx;
	double dy = (double)tgt[1] - cy;
	face(a, dx);
	double angle = Math::rad_to_deg(std::atan2(dy, maxf(1.0, std::abs(dx))));
	bool sniper = a[K.vid] == Variant("city.jsnipe");
	int64_t slot;
	if (sniper) {
		slot = angle < -20.0 ? 3 : (angle > 20.0 ? 4 : 2);
	} else {
		slot = angle < -20.0 ? 2 : (angle > 20.0 ? 4 : 3);
	}
	anim(a, slot, 1.32);
	pose(a, 1);
	a[K.mode] = "shoot";
	a[K.mode_until] = time + 1.32;
	a[K.attack_facing] = a[K.facing];
	Array points = Dictionary(emitters[a[K.vid]])[String::num_int64(slot)];
	double spread = rng->randf_range(2.0, 6.0);
	for (int64_t n = 0; n < points.size(); n++) {
		Dictionary data;
		data[K.owner] = a[K.id];
		data[K.slot] = slot;
		data[K.index] = n;
		data[K.vid] = sniper ? "city.jsshot" : "city.jtshot";
		double spreads[3] = { -spread, 0.0, spread };
		data[K.spread] = sniper ? 0.0 : spreads[mini(n, 2)];
		schedule((double)Dictionary(points[n])[K.time] / 1000.0, "npc_emit", data);
	}
	a[K.next_attack] = time + (sniper ? 3.6 : rng->randf_range(1.9, 2.25));
	Dictionary d;
	d[K.id] = (int64_t)a[K.id];
	d[K.slot] = slot;
	d[K.facing] = a[K.facing];
	emit("flyer_volley", d);
}

void CityController::npc_emit(const Dictionary &e) {
	Variant found = actors.get(e[K.owner], Variant());
	if (is_nil(found)) return;
	Dictionary a = found;
	Variant tgt = target(a, INF);
	if (is_nil(tgt)) return;
	Array origin = emit_point(a, (int64_t)e[K.slot], (int64_t)e.get(K.index, 0));
	double sign = (int64_t)a[K.facing] == 0 ? 1.0 : -1.0;
	double cx, cy;
	center(K, a, cx, cy);
	double tx = el(tgt, 0), ty = el(tgt, 1);
	if ((tx - cx) * sign < 0.0) {
		emit("volley_backshot_cancelled", d1(K.id, (int64_t)a[K.id]));
		return;
	}
	double o0 = origin[0], o1 = origin[1];
	double angle = std::atan2(ty - o1, maxf(0.01, std::abs(tx - o0))) + Math::deg_to_rad((double)e.get(K.spread, 0.0));
	angle = maxf(-PI / 2.0 + 0.02, minf(PI / 2.0 - 0.02, angle));
	Array dir = e[K.vid] == Variant("city.gshot") ? arr2(sign, 0.0) : arr2(sign * gcos(angle), gsin(angle));
	fire(a, String(e[K.vid]), Variant(), dir, origin, K.shot, Dictionary());
}

void CityController::flyer_step(Dictionary a, double dt, const Variant &tgt) {
	Array vel = a[K.vel];
	if (is_nil(tgt)) {
		a[K.vel] = arr2(approach(vel[0], 0.0, 160.0 * dt), approach(vel[1], 0.0, 160.0 * dt));
		move_actor(a, dt, 0.0, false);
		return;
	}
	double cx, cy;
	center(K, a, cx, cy);
	double dx = el(tgt, 0) - cx;
	double dy = el(tgt, 1) - cy;
	double distance = std::sqrt(dx * dx + dy * dy);
	String mode = String(a.get(K.mode, "approach"));
	if (time >= (double)a.get(K.mode_until, 0.0)) {
		if (mode == "shoot") {
			mode = distance < 360.0 ? "retreat" : "approach";
			a[K.mode_until] = time + rng->randf_range(0.55, 0.95);
		} else if (mode == "charge") {
			mode = "retreat";
			a[K.mode_until] = time + 0.6;
		} else if (time >= (double)a[K.next_attack]) {
			start_volley(a, tgt);
			mode = "shoot";
		} else if (std::abs(dy) < 60.0 && 60.0 < std::abs(dx) && std::abs(dx) < 600.0 &&
				time >= (double)a.get(K.next_charge, 0.0)) {
			mode = "charge";
			a[K.charge_sign] = dx >= 0.0 ? 1.0 : -1.0;
			a[K.mode_until] = time + 0.75;
			a[K.next_charge] = time + 4.0;
		} else {
			mode = distance < 180.0 ? "retreat" : "approach";
			a[K.mode_until] = time + 0.35;
		}
		a[K.mode] = mode;
	}
	if (mode == "shoot") {
		Array v = a[K.vel];
		a[K.vel] = arr2(approach(v[0], 0.0, 390.625 * dt), approach(v[1], 0.0, 390.625 * dt));
	} else {
		face(a, dx);
		double desired0, desired1, accel;
		if (mode == "charge") {
			desired0 = (double)a[K.charge_sign] * 625.0;
			desired1 = 0.0;
			accel = 937.5;
			pose(a, 2);
		} else {
			if (mode == "retreat") {
				desired0 = -(dx >= 0.0 ? 1.0 : -1.0) * 300.0;
				desired1 = dy > 0.0 ? -120.0 : 90.0;
			} else {
				double goal0 = dx;
				double goal1 = dy - rng->randf_range(100.0, 160.0);
				double length = maxf(1.0, std::sqrt(goal0 * goal0 + goal1 * goal1));
				double speed = minf(460.0, length * 0.9);
				desired0 = goal0 / length * speed;
				desired1 = goal1 / length * speed;
			}
			accel = 468.75;
			pose(a, std::abs(desired1) > std::abs(desired0) ? 3 : 2);
		}
		Array v = a[K.vel];
		a[K.vel] = arr2(approach(v[0], desired0, accel * dt), approach(v[1], desired1, accel * dt));
	}
	move_actor(a, dt, 0.0, false);
}

Array CityController::skiff_stop(int64_t side, double y) const {
	double r[4];
	rect(K, props_of("city.skiff"), r);
	double w = r[2];
	double h = r[3];
	Array shelves;
	for (int64_t i = 0; i < ledges.size(); i++) {
		Array b = ledges[i];
		if (side == 0 ? (double)b[0] < 0.0 : ((double)b[0] >= 192.0 && (double)b[2] >= 300.0)) shelves.push_back(b);
	}
	Array shelf = shelves[0];
	for (int64_t i = 0; i < shelves.size(); i++) {
		Array b = shelves[i];
		if (std::abs((double)b[1] - (y + h / 2.0)) < std::abs((double)shelf[1] - (y + h / 2.0))) shelf = b;
	}
	double edge = side == 0 ? (double)shelf[0] : (double)shelf[0] + (double)shelf[2];
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary cargo = rows[i];
		if (cargo[K.kind] != K.cargo) continue;
		double x = el(cargo[K.pos], 0);
		double cy = el(cargo[K.pos], 1);
		double cw = el(cargo[K.size], 0);
		double ch = el(cargo[K.size], 1);
		if ((side == 0 && x >= 0.0) || (side == 1 && x < 192.0)) continue;
		if (cy >= y + h || cy + ch <= y - 20.0) continue;
		bool has_support = false;
		Array support;
		for (int64_t j = 0; j < shelves.size(); j++) {
			Array b = shelves[j];
			if ((double)b[1] >= cy + ch - 0.1 && x + cw > (double)b[0] && x < (double)b[0] + (double)b[2]) {
				if (!has_support || (double)b[1] < (double)support[1]) {
					support = b;
					has_support = true;
				}
			}
		}
		if (!has_support) continue;
		double candidate = side == 0 ? (double)support[0] : (double)support[0] + (double)support[2];
		edge = side == 0 ? minf(edge, candidate) : maxf(edge, candidate);
	}
	double gap = (double)Dictionary(entities[K.npc])["skiff_edge_gap_px"];
	return arr2(side == 0 ? (edge - w - gap) : (edge + gap), edge);
}

void CityController::skiff_step(Dictionary a, double dt) {
	if (time < (double)a[K.depart]) return;
	if ((bool)a.get(K.entering, false) && (double)scene[K.left] + 64.0 <= el(a[K.pos], 0) &&
			el(a[K.pos], 0) + el(a[K.size], 0) <= (double)scene[K.right] - 64.0) {
		a[K.entering] = false;
	}
	double goal = a[K.stop_x];
	double dx = goal - el(a[K.pos], 0);
	double speed = (bool)a.get(K.arrived, false) ? 0.0
												 : minf((double)a[K.max_speed], std::sqrt(maxf(0.0, 2.0 * 390.625 * std::abs(dx))));
	Array vel = a[K.vel];
	vel[0] = approach(vel[0], std::abs(dx) > 1.0 ? (dx >= 0.0 ? speed : -speed) : 0.0, 390.625 * dt);
	Array pos = a[K.pos];
	pos[1] = (double)pos[1] - 20.0;
	Array size = a[K.size];
	size[1] = (double)size[1] + 20.0;
	move_actor(a, dt, 0.0, false);
	pos = a[K.pos];
	pos[1] = (double)pos[1] + 20.0;
	size[1] = (double)size[1] - 20.0;
	Array blocked = a[K.blocked];
	if (std::abs(dx) < 4.0 || (bool)blocked[0] || dx * (goal - (double)pos[0]) <= 0.0) {
		if (!(bool)a.get(K.arrived, false)) {
			if (!(bool)blocked[0]) pos[0] = goal;
			Dictionary d;
			d[K.id] = (int64_t)a[K.id];
			d[K.position] = pos.duplicate();
			d[K.edge] = a.get(K.platform_edge, Variant());
			emit("skiff_arrived", d);
		}
		a[K.arrived] = true;
		AR(a[K.vel])[0] = 0.0;
	}
	pose(a, (bool)a.get(K.arrived, false) ? 1 : 2);
	if ((bool)a.get(K.arrived, false) && time >= (double)a[K.next_attack] && !is_nil(target(a, INF))) {
		anim(a, 1, 0.528);
		schedule(0.330, "skiff_lob", d1(K.owner, a[K.id]));
		a[K.next_attack] = time + rng->randf_range(3.3, 4.5);
	}
}

void CityController::skiff_lob(const Dictionary &e) {
	Variant found = actors.get(e[K.owner], Variant());
	if (is_nil(found) || !(bool)Dictionary(found).get(K.arrived, false)) return;
	Dictionary a = found;
	double sign = (int64_t)a[K.facing] == 0 ? 1.0 : -1.0;
	Array point = emit_point(a, 1, 0);
	Dictionary shot = fire(a, "city.overseerb", Variant(), arr2(sign, 0.0), point, K.bomb, Dictionary());
	double vx = sign * rng->randf_range(175.78, 292.97);
	double vy = -rng->randf_range(100.0, 260.0);
	shot[K.vel] = arr2(vx, vy);
	emit("skiff_bomb", d2(K.id, (int64_t)a[K.id], K.position, Array(a[K.pos]).duplicate()));
}

void CityController::infantry_step(Dictionary a, double dt, const Variant &tgt) {
	Variant carrier = !is_nil(a.get(K.carrier, Variant())) ? actors.get(a.get(K.carrier, Variant()), Variant()) : Variant();
	if (!is_nil(carrier)) {
		Array cp = Dictionary(carrier)[K.pos];
		a[K.pos] = arr2((double)cp[0] + 36.0, (double)cp[1] - 20.0);
	} else {
		if (!is_nil(tgt)) {
			double cx, cy;
			center(K, a, cx, cy);
			double dx = el(tgt, 0) - cx;
			double dy = el(tgt, 1) - cy;
			face(a, dx);
			double speed = time < (double)a.get(K.attack_until, 0.0) || std::abs(dx) < 180.0 ? 0.0 : (dx >= 0.0 ? 183.59 : -183.59);
			Array vel = a[K.vel];
			vel[0] = approach(vel[0], speed, 700.0 * dt);
			Array choices;
			double bottom = el(a[K.pos], 1) + el(a[K.size], 1);
			for (int64_t i = 0; i < tick_surfaces.size(); i++) {
				Array b = tick_surfaces[i];
				double rise = bottom - (double)b[1];
				if (80.0 < rise && rise < 175.0 && std::abs((double)b[0] + (double)b[2] / 2.0 - cx) < 280.0) choices.push_back(b);
			}
			if ((bool)a[K.grounded] && dy < -100.0 && std::abs(dx) < 650.0 && !choices.is_empty() &&
					time >= (double)a[K.next_jump]) {
				Array best = choices[0];
				double tx = el(tgt, 0);
				for (int64_t i = 0; i < choices.size(); i++) {
					Array b = choices[i];
					if (std::abs((double)b[0] + (double)b[2] / 2.0 - tx) < std::abs((double)best[0] + (double)best[2] / 2.0 - tx)) {
						best = b;
					}
				}
				a[K.vel] = arr2(maxf(-380.0, minf(380.0, ((double)best[0] + (double)best[2] / 2.0 - cx) * 1.6)), -560.0);
				a[K.next_jump] = time + 2.5;
				pose(a, 1);
			}
		}
		ground_physics(a, dt);
	}
	if (!is_nil(tgt) && time >= (double)a[K.next_attack]) {
		double cx, cy;
		center(K, a, cx, cy);
		double dx2 = el(tgt, 0) - cx;
		double dy2 = el(tgt, 1) - cy;
		String vid = a[K.vid];
		if (vid == "city.petter") {
			Variant hf = actors.get(a.get(K.hawk, Variant()), Variant());
			if (!is_nil(hf) && std::abs(dy2) < 90.0 && std::abs(dx2) < 700.0) {
				Dictionary hawk = hf;
				anim(a, 6, 1.386);
				hawk[K.mode] = "charge";
				hawk[K.until] = time + 1.1;
				hawk[K.sign] = dx2 >= 0.0 ? 1.0 : -1.0;
				a[K.next_attack] = time + 3.4;
			}
		} else if (std::abs(dy2) < 90.0 && std::abs(dx2) < (vid == "city.gunner" ? 900.0 : 250.0)) {
			bool gunner = vid == "city.gunner";
			face(a, dx2);
			pose(a, 4);
			anim(a, gunner ? 5 : 4, gunner ? 1.386 : 1.254);
			if (gunner) {
				Array points = Dictionary(emitters[a[K.vid]])["5"];
				for (int64_t index = 0; index < points.size(); index++) {
					Dictionary data;
					data[K.owner] = a[K.id];
					data[K.slot] = (int64_t)5;
					data[K.index] = index;
					data[K.vid] = "city.gshot";
					data[K.spread] = 0.0;
					schedule((double)Dictionary(points[index])[K.time] / 1000.0, "npc_emit", data);
				}
			} else {
				a[K.hammer_until] = time + 1.1;
				a[K.hammer_start] = time + 0.33;
				sound(a, "baller");
			}
			a[K.attack_until] = time + 1.386;
			a[K.next_attack] = time + 2.6;
		}
	}
	if (is_nil(carrier) && (bool)a[K.grounded] && time >= (double)a.get(K.attack_until, 0.0)) {
		pose(a, std::abs(el(a[K.vel], 0)) > 1.0 ? 5 : 4);
	}
	hammer_step(a);
	if (el(a[K.pos], 1) > 1150.0) remove(a, K.INTERNAL);
}

void CityController::npcs_step(double dt) {
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary a = rows[i];
		if (!actors.has(a[K.id])) continue;
		String k = a[K.kind];
		// (target() has no side effects: asked only where it is read)
		if (k == "flyer") {
			flyer_step(a, dt, target(a, INF));
		} else if (k == "skiff") {
			skiff_step(a, dt);
		} else if (k == "infantry") {
			infantry_step(a, dt, target(a, INF));
		} else if (k == "hawk") {
			Variant of = actors.get(a[K.owner], Variant());
			if (is_nil(of)) continue;
			Dictionary owner = of;
			Array vel = a[K.vel];
			if (a.get(K.mode, Variant()) == Variant("charge") && time < (double)a.get(K.until, 0.0)) {
				a[K.vel] = arr2(approach(vel[0], (double)a[K.sign] * 625.0, 937.5 * dt), approach(vel[1], 0.0, 400.0 * dt));
			} else {
				double dx = el(owner[K.pos], 0) - 24.0 - el(a[K.pos], 0);
				double dy = el(owner[K.pos], 1) - el(a[K.pos], 1);
				a[K.vel] = arr2(maxf(-400.0, minf(400.0, dx * 3.0)), maxf(-400.0, minf(400.0, dy * 3.0)));
			}
			move_actor(a, dt, 0.0, false);
			face(a, el(a[K.vel], 0));
		} else if (k == "copter") {
			Variant tgt = target(a, INF);
			if (is_nil(tgt)) continue;
			double cx, cy;
			center(K, a, cx, cy);
			double dx2 = el(tgt, 0) - cx;
			double dy2 = el(tgt, 1) - 300.0 - cy;
			double length = maxf(1.0, std::sqrt(dx2 * dx2 + dy2 * dy2));
			double w0 = dx2 / length * minf(200.0, length);
			double w1 = dy2 / length * minf(200.0, length);
			Array vel = a[K.vel];
			a[K.vel] = arr2(approach(vel[0], w0, 300.0 * dt), approach(vel[1], w1, 300.0 * dt));
			move_actor(a, dt, 0.0, false);
			if (time >= (double)a[K.next_attack]) {
				anim(a, 1, 0.594);
				launch_missile(a, false);
				a[K.next_attack] = time + 5.5;
			}
		}
	}
}

// ================================================================ mid

void CityController::mid_gated_damage(Dictionary a, double value) {
	if (a[K.kind] != K.midboss || state == "dying" || state == "done") return;
	Dictionary r = entities[K.mid];
	double age = time - (double)boss_started;
	double floor_hp = maxf(0.0, (double)r["hp"] * (1.0 - age / (double)r["total_min_s"]));
	a[K.hp] = maxf(floor_hp, (double)a[K.hp] - value);
	props(a, d1(K.HITPOINTS, maxi(1, ceili((double)a[K.hp]))));
	if (phase == 1 && !reposition && (bool)a.get(K.landed_once, false) && time >= (double)a[K.next_jump] &&
			(double)a[K.hp] > (double)r["split_hp"]) {
		jump_away(Variant());
	}
	if (phase == 2 && age >= (double)r["total_min_s"] - 1e-8 && (double)a[K.hp] <= 0.0) {
		state = "dying";
		death_at = time + 3.102;
		world_sound("mbdeath");
		remove(a, K.INTERNAL);
		emit("mid_death");
	}
}

void CityController::jump(const Array &destination, double duration) {
	Dictionary b = boss;
	Dictionary mo;
	mo[K.start] = Array(b[K.pos]).duplicate();
	mo[K.end] = destination.duplicate();
	mo[K.at] = time;
	mo[K.duration] = duration;
	motion = mo;
	pose(b, 1);
	sound(b, "mbjump");
	b[K.grounded] = false;
}

double CityController::leap_area(double t, double duration) const {
	Dictionary r = entities[K.mid];
	double brake = minf((double)r["jump_brake_s"], duration / 2.0);
	double start = duration - brake;
	if (t <= start) return maxf(0.0, t);
	double drag = r["jump_drag_s_inv"];
	return start + (1.0 - std::exp(-drag * (minf(t, duration) - start))) / drag;
}

double CityController::leap_vertical_speed(double dy, double duration) const {
	double gravity = 781.25;
	double terminal = Dictionary(entities[K.mid])["fall_terminal_speed"];
	double vy = dy / duration - gravity * duration / 2.0;
	if (vy + gravity * duration > terminal) {
		vy = terminal - std::sqrt(maxf(0.0, 2.0 * gravity * (terminal * duration - dy)));
	}
	return vy;
}

void CityController::jump_away(Variant av) {
	if (is_nil(av)) av = boss;
	Dictionary a = av;
	double gravity = 781.25;
	Dictionary r = entities[K.mid];
	double cx, cy;
	center(K, a, cx, cy);
	Variant source = a.get(K.hit_source, Variant());
	if (is_nil(source)) source = target(a, INF);
	double sign;
	if (!is_nil(source)) {
		sign = cx >= el(source, 0) ? 1.0 : -1.0;
	} else {
		sign = rng->randi_range(0, 1) == 1 ? 1.0 : -1.0;
	}
	double jump_speed = r["jump_speed_px_s"];
	double spacing = (double)r["cart_period_s"] * (double)r["cart_speed_px_s"];
	double minimum = spacing * 0.75;
	double ax = el(a[K.pos], 0), ay = el(a[K.pos], 1), aw = el(a[K.size], 0), ah = el(a[K.size], 1);
	double available = sign > 0.0 ? (2289.0 - aw - ax) : ax - 48.0;
	bool edge_limited = available < minimum;
	double required = edge_limited ? maxf(0.0, available - 40.0) : minimum;
	int64_t vertical = rng->randi_range(0, 1) == 1 ? 1 : -1;
	struct Candidate {
		Dictionary cart;
		double duration, vx, vy;
		int64_t vertical;
	};
	std::vector<Candidate> candidates;
	Variant attached = a.get(K.attached, Variant());
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary cart = rows[i];
		if (cart[K.kind] != K.cart || cart[K.id] == attached) continue;
		double cpx = el(cart[K.pos], 0), cpy = el(cart[K.pos], 1), cvx = el(cart[K.vel], 0);
		double dy = cpy - ah - ay;
		if (std::abs(dy) < 64.0) continue;
		double vy = dy < 0.0 ? -std::sqrt(2.0 * gravity * (maxf(0.0, -dy) + 55.0)) : 0.0;
		double duration = maxf(0.5, (-vy + std::sqrt(maxf(0.0, vy * vy + 2.0 * gravity * dy))) / gravity);
		for (int n = 0; n < 12; n++) {
			double x0 = cpx + 40.0 + cvx * duration - aw / 2.0;
			double area = leap_area(duration, duration);
			duration += maxf(0.0, (std::abs(x0 - ax) - jump_speed * area) / maxf(1.0, jump_speed - sign * cvx));
		}
		double x = cpx + 40.0 + cvx * duration - aw / 2.0;
		double vx = (x - ax) / leap_area(duration, duration);
		if (sign * (x - ax) < required || std::abs(vx) > jump_speed + 1.0) continue;
		if ((double)cart[K.expiry] <= time + duration || duration > 3.5) continue;
		if (!(103.0 <= x + aw / 2.0 && x + aw / 2.0 <= 2289.0)) continue;
		vy = leap_vertical_speed(dy, duration);
		candidates.push_back({ cart, duration, vx, vy, dy >= 0.0 ? 1 : -1 });
	}
	double x2, y2, duration2;
	if (candidates.empty()) {
		x2 = maxf(48.0, minf(2289.0 - aw, ax + sign * spacing));
		x2 = sign > 0.0 ? maxf(x2, ax) : minf(x2, ax);
		std::vector<double> ys;
		Array tracks = scene[K.tracks];
		for (int64_t i = 0; i < tracks.size(); i++) {
			ys.push_back(el(Dictionary(tracks[i])[K.start], 1) - ah);
		}
		std::vector<double> choices;
		for (double y : ys) {
			if ((y - ay) * (double)vertical > 30.0) choices.push_back(y);
		}
		const std::vector<double> &pool = !choices.empty() ? choices : ys;
		y2 = pool[rng->randi_range(0, (int64_t)pool.size() - 1)];
		duration2 = maxf(1.0, std::abs(x2 - ax) / jump_speed + (double)r["jump_brake_s"]);
		a[K.vel] = arr2((x2 - ax) / leap_area(duration2, duration2), leap_vertical_speed(y2 - ay, duration2));
		a[K.jump_target] = Variant();
	} else {
		auto closeness = [&](const Candidate &row) {
			return std::abs(std::abs(row.vx * leap_area(row.duration, row.duration)) - spacing);
		};
		double best = INF;
		for (const Candidate &row : candidates) best = minf(best, closeness(row));
		std::vector<const Candidate *> adjacent;
		for (const Candidate &row : candidates) {
			if (closeness(row) <= best + 40.0) adjacent.push_back(&row);
		}
		std::vector<const Candidate *> preferred;
		for (const Candidate *row : adjacent) {
			if (row->vertical == vertical) preferred.push_back(row);
		}
		const std::vector<const Candidate *> &pool2 = !preferred.empty() ? preferred : adjacent;
		const Candidate *pick = pool2[rng->randi_range(0, (int64_t)pool2.size() - 1)];
		Dictionary cart2 = pick->cart;
		duration2 = pick->duration;
		vertical = pick->vertical;
		a[K.vel] = arr2(pick->vx, pick->vy);
		a[K.jump_target] = cart2[K.id];
		x2 = ax + pick->vx * leap_area(duration2, duration2);
		y2 = el(cart2[K.pos], 1) - ah;
	}
	a[K.hurt_leap] = true;
	a[K.jump_end] = time + duration2;
	a[K.leap_start] = time;
	a[K.leap_origin] = Array(a[K.pos]).duplicate();
	a[K.leap_landing] = arr2(x2, y2);
	a[K.leap_duration] = duration2;
	a[K.attached] = Variant();
	a[K.grounded] = false;
	a[K.next_jump] = time + duration2 + 0.2;
	Array pos = a[K.pos];
	pos[1] = (double)pos[1] - 0.2;
	pose(a, 1);
	sound(a, "mbjump");
	Dictionary d;
	d[K.target] = a[K.jump_target];
	d[K.direction] = sign;
	d[K.vertical] = vertical;
	d[K.duration] = duration2;
	d[K.edge_limited] = edge_limited;
	emit("hurt_jump", d);
}

void CityController::walk_platforms(Dictionary a, double dt) {
	Variant attached = !is_nil(a.get(K.attached, Variant())) ? actors.get(a.get(K.attached, Variant()), Variant()) : Variant();
	if (!is_nil(attached)) {
		Array pos = a[K.pos];
		pos[0] = (double)pos[0] + el(Dictionary(attached)[K.vel], 0) * dt;
		pos[1] = el(Dictionary(attached)[K.pos], 1) - el(a[K.size], 1);
		a[K.vel] = arr2(0.0, 0.0);
		a[K.grounded] = true;
		return;
	}
	Variant tgt = !is_nil(a.get(K.jump_target, Variant())) ? actors.get(a.get(K.jump_target, Variant()), Variant()) : Variant();
	if (!is_nil(tgt) && !(bool)a.get(K.hurt_leap, false)) {
		Dictionary t = tgt;
		double remaining = maxf(0.12, (double)a.get(K.jump_end, time) - time);
		double x = el(t[K.pos], 0) + 40.0 + el(t[K.vel], 0) * remaining - el(a[K.size], 0) / 2.0;
		double limit = Dictionary(entities[K.mid])["jump_speed_px_s"];
		double desired = maxf(-limit, minf(limit, (x - el(a[K.pos], 0)) / remaining));
		Array vel = a[K.vel];
		vel[0] = approach(vel[0], desired, 900.0 * dt);
	}
	bool was_grounded = a[K.grounded];
	double old_bottom = el(a[K.pos], 1) + el(a[K.size], 1);
	bool leap = a.get(K.hurt_leap, false);
	if (leap) {
		double duration = a[K.leap_duration];
		double elapsed = minf(duration, time - (double)a[K.leap_start]);
		double progress = leap_area(elapsed, duration) / leap_area(duration, duration);
		double landing_x;
		if (!is_nil(tgt)) {
			Dictionary t = tgt;
			landing_x = el(t[K.pos], 0) + 40.0 + el(t[K.vel], 0) * maxf(0.0, (double)a[K.jump_end] - time) - el(a[K.size], 0) / 2.0;
		} else {
			landing_x = el(a[K.leap_landing], 0);
		}
		double origin_x = el(a[K.leap_origin], 0);
		double ideal = origin_x + (landing_x - origin_x) * progress;
		Array vel = a[K.vel];
		vel[0] = (ideal - el(a[K.pos], 0)) / maxf(0.0001, dt);
	}
	Array vel = a[K.vel];
	vel[1] = minf(vel[1], (double)Dictionary(entities[K.mid])["fall_terminal_speed"] - 781.25 * dt);
	move_actor(a, dt, 781.25, !leap);
	if (leap && !is_nil(tgt) && el(a[K.vel], 1) >= 0.0) {
		Dictionary t = tgt;
		double ty = el(t[K.pos], 1);
		if (old_bottom <= ty + 1.0 && el(a[K.pos], 1) + el(a[K.size], 1) >= ty) {
			double tx = el(t[K.pos], 0);
			if (el(a[K.pos], 0) + el(a[K.size], 0) > tx && el(a[K.pos], 0) < tx + el(t[K.size], 0)) {
				AR(a[K.pos])[1] = ty - el(a[K.size], 1);
				a[K.grounded] = true;
				AR(a[K.vel])[1] = 0.0;
			}
		}
	}
	if (leap && time > (double)a[K.jump_end] + 0.2) a[K.hurt_leap] = false;
	if ((bool)a[K.grounded]) {
		Variant support;
		Array rows = actors.values();
		for (int64_t i = 0; i < rows.size(); i++) {
			Dictionary v = rows[i];
			if (v[K.kind] == K.cart && std::abs(el(a[K.pos], 1) + el(a[K.size], 1) - el(v[K.pos], 1)) < 2.0 &&
					el(a[K.pos], 0) + el(a[K.size], 0) > el(v[K.pos], 0) && el(a[K.pos], 0) < el(v[K.pos], 0) + 80.0) {
				support = v;
				break;
			}
		}
		a[K.attached] = !is_nil(support) ? Dictionary(support)[K.id] : Variant();
		a[K.jump_target] = Variant();
		a[K.hurt_leap] = false;
		a[K.landed_once] = true;
		AR(a[K.vel])[0] = 0.0;
		pose(a, 4);
		if (!was_grounded && a[K.kind] == K.midboss) sound(a, "mbland");
	} else if (time >= (double)a.get(K.jump_end, 0.0)) {
		Array v = a[K.vel];
		v[0] = approach(v[0], 0.0, 500.0 * dt);
	}
	if (el(a[K.pos], 1) > 1056.0) {
		if (a[K.kind] == K.clone) {
			remove(a, K.INTERNAL);
		} else {
			jump_away(a);
		}
	}
}

void CityController::start_mid_volley(Dictionary a) {
	Variant tgt = target(a, INF);
	if (is_nil(tgt)) return;
	double cx, cy;
	center(K, a, cx, cy);
	face(a, el(tgt, 0) - cx);
	int64_t slot = a[K.kind] == K.clone ? 7 : 5;
	anim(a, slot, 0.924);
	Array points = Dictionary(emitters[a[K.vid]])[String::num_int64(slot)];
	for (int64_t index = 0; index < points.size(); index++) {
		Dictionary data;
		data[K.owner] = a[K.id];
		data[K.slot] = slot;
		data[K.index] = index;
		schedule((double)Dictionary(points[index])[K.time] / 1000.0, "mid_emit", data);
	}
	a[K.next_attack] = time + 0.94;
}

void CityController::mid_emit(const Dictionary &e) {
	Variant found = actors.get(e[K.owner], Variant());
	if (is_nil(found)) return;
	Dictionary a = found;
	bool ghost = a[K.kind] == K.clone;
	Array origin = emit_point(a, (int64_t)e[K.slot], (int64_t)e[K.index]);
	Variant tgt = target(a, INF);
	if (is_nil(tgt)) tgt = arr2(origin[0], (double)origin[1] + 200.0);
	double angle = std::atan2(el(tgt, 1) - (double)origin[1], el(tgt, 0) - (double)origin[0]) +
			Math::deg_to_rad((double)rng->randi_range(-5, 5));
	Dictionary extra;
	if (ghost) {
		Dictionary pr;
		pr[K.damage] = (int64_t)0;
		pr[K.hitboxdamage] = (int64_t)0;
		pr[K.hitpoints] = (int64_t)1;
		pr[K.invulnerable] = true;
		pr[K.trigger] = (int64_t)1;
		pr[K.removetype] = (int64_t)0;
		extra[K.hp] = (int64_t)1;
		extra[K.properties] = pr;
	}
	fire(a, ghost ? "city.hbshot" : "city.bshot", Variant(), arr2(gcos(angle), gsin(angle)), origin,
			ghost ? K.ghostshot : K.shot, extra);
}

void CityController::spawn_cart(int64_t lane) {
	Dictionary r = entities[K.mid];
	Dictionary path = Array(scene[K.tracks])[lane];
	Array start = path[K.start];
	Array end = path[K.end];
	double distance = std::abs((double)end[0] - (double)start[0]);
	bool evil = rng->randf() < (double)r["evil_chance"];
	double speed = r["cart_speed_px_s"];
	Dictionary a = new_actor(K.cart, evil ? "city.evilcart" : "city.cart", start,
			arr2(speed * ((double)end[0] > (double)start[0] ? 1.0 : -1.0), 0.0), distance / speed, d1(K.lane, lane));
	Dictionary native_path;
	native_path[K.start] = start.duplicate();
	native_path[K.end] = end.duplicate();
	native_path[K.duration] = distance / speed;
	a[K.native_path] = native_path;
	emit("cart_path", d2(K.id, (int64_t)a[K.id], K.path, a[K.native_path]));
}

void CityController::clone() {
	Dictionary b = boss;
	double cx, cy;
	center(K, b, cx, cy);
	Dictionary r = entities[K.mid];
	double angle = rng->randf_range(-PI, PI);
	double radius = rng->randf_range((double)r["clone_min_radius"], (double)r["clone_max_radius"]);
	double p[4];
	rect(K, props_of("city.hologram"), p);
	Array pos = arr2(cx + gcos(angle) * radius - p[2] / 2.0, cy + gsin(angle) * radius - p[3] / 2.0);
	Dictionary extra;
	extra[K.hp] = (int64_t)1;
	extra[K.facing] = b[K.facing];
	extra[K.next_attack] = time + rng->randf_range(0.8, 2.0);
	extra[K.wander_until] = 0.0;
	Dictionary pr;
	pr[K.hitpoints] = (int64_t)1;
	pr[K.damage] = (int64_t)0;
	pr[K.hitboxdamage] = (int64_t)0;
	pr[K.invulnerable] = true;
	pr[K.trigger] = (int64_t)1;
	pr[K.removetype] = (int64_t)0;
	pr[K.blocktype] = (int64_t)0;
	extra[K.properties] = pr;
	Dictionary a = new_actor(K.clone, "city.hologram", pos, arr2(0.0, 0.0), INF, extra);
	anim(a, 5, 0.528);
	sound(b, "hologram");
	emit("hologram_spawn", d2(K.id, (int64_t)a[K.id], K.hp, b[K.hp]));
}

void CityController::clone_step(Dictionary a, double dt) {
	Dictionary r = entities[K.mid];
	double bcx, bcy;
	center(K, boss, bcx, bcy);
	double min_r = r["clone_min_radius"];
	if (time >= (double)a[K.wander_until]) {
		double angle = rng->randf_range(-PI, PI);
		double radius = rng->randf_range(min_r, (double)r["clone_max_radius"]);
		a[K.wander_offset] = arr2(gcos(angle) * radius, gsin(angle) * radius);
		a[K.wander_until] = time + rng->randf_range(0.55, 1.35);
	}
	double cx, cy;
	center(K, a, cx, cy);
	Array offset = a[K.wander_offset];
	double goal0 = bcx + (double)offset[0], goal1 = bcy + (double)offset[1];
	double delta[2] = { goal0 - cx, goal1 - cy };
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary other = rows[i];
		if (other[K.kind] != K.clone || other[K.id] == a[K.id]) continue;
		double ocx, ocy;
		center(K, other, ocx, ocy);
		double d[2] = { cx - ocx, cy - ocy };
		double length = std::sqrt(d[0] * d[0] + d[1] * d[1]);
		if (1.0 < length && length < 160.0) {
			for (int j = 0; j < 2; j++) delta[j] += d[j] / length * (160.0 - length) * 2.0;
		}
	}
	double length2 = maxf(1.0, std::sqrt(delta[0] * delta[0] + delta[1] * delta[1]));
	double speed = minf((double)r["clone_fly_speed"], length2 * 2.0);
	Array vel = a[K.vel];
	Array pos = a[K.pos];
	for (int j = 0; j < 2; j++) {
		vel[j] = approach(vel[j], delta[j] / length2 * speed, 600.0 * dt);
		pos[j] = (double)pos[j] + (double)vel[j] * dt;
	}
	center(K, a, cx, cy);
	double dx = cx - bcx;
	double dy = cy - bcy;
	double distance = std::sqrt(dx * dx + dy * dy);
	if (distance < min_r) {
		if (distance < 0.01) {
			dx = offset[0];
			dy = offset[1];
			distance = std::sqrt(dx * dx + dy * dy);
		}
		a[K.pos] = arr2(bcx + dx / distance * min_r - el(a[K.size], 0) / 2.0, bcy + dy / distance * min_r - el(a[K.size], 1) / 2.0);
	}
	a[K.grounded] = false;
	pose(a, 1);
}

void CityController::mid_encounter_step(double dt) {
	Dictionary r = entities[K.mid];
	if (state == "dying") {
		if (time >= death_at) victory();
		return;
	}
	Array sentry_ids = scene[K.sentry_ids];
	for (int64_t lane = 0; lane < sentry_ids.size() && lane < 4; lane++) {
		int64_t oid = sentry_ids[lane];
		if (!actors.has(oid) && !lane_unlocked[lane]) {
			lane_unlocked[lane] = true;
			next_cart[lane] = time + rng->randf_range(0.6, 1.5);
			emit("lane_unlocked", d1(K.lane, lane));
		}
		if (time >= next_cart[lane]) {
			spawn_cart(lane);
			next_cart[lane] = time + (double)r["cart_period_s"] * rng->randf_range(0.9, 1.1);
		}
	}
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary a = rows[i];
		if (a[K.kind] == K.cart) {
			Array pos = a[K.pos];
			pos[0] = (double)pos[0] + el(a[K.vel], 0) * dt;
		}
	}
	if (time >= next_flyer) {
		int64_t flyers = 0;
		rows = actors.values();
		for (int64_t i = 0; i < rows.size(); i++) {
			if (Dictionary(rows[i])[K.kind] == K.flyer) flyers += 1;
		}
		if (flyers < (int64_t)r["npc_cap"]) {
			Array at = rng->randi_range(0, 1) == 0 ? arr2(-1304.0, -1229.0) : arr2(3624.0, -1197.0);
			spawn_flyer(at);
		}
		next_flyer = time + (double)(state == "devices" ? r["npc_period_before_s"] : r["npc_period_after_s"]);
	}
	Array sentries;
	rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		if (Dictionary(rows[i])[K.kind] == K.sentry) sentries.push_back(rows[i]);
	}
	for (int64_t i = 0; i < sentries.size(); i++) {
		Dictionary a4 = sentries[i];
		Variant tgt = target(a4, (double)r["sentry_range_px"]);
		if (!is_nil(tgt) && time >= (double)a4[K.next_attack]) {
			double cx, cy;
			center(K, a4, cx, cy);
			face(a4, el(tgt, 0) - cx);
			anim(a4, 3, 0.99);
			sound(a4, "sentryshoott");
			Dictionary data;
			data[K.owner] = a4[K.id];
			data[K.slot] = (int64_t)3;
			data[K.index] = (int64_t)0;
			data[K.vid] = "city.csbullet";
			data[K.spread] = 0.0;
			schedule(0.594, "npc_emit", data);
			a4[K.next_attack] = time + (double)r["sentry_period_s"];
		}
	}
	if (state == "devices" && sentries.is_empty()) {
		Dictionary extra;
		extra[K.hp] = (double)r["hp"];
		extra[K.next_attack] = time + 0.15;
		extra[K.properties] = d1(K.removetype, (int64_t)0);
		boss = new_actor(K.midboss, "city.boss", arr2(1161.0, -1195.0), arr2(0.0, 0.0), INF, extra);
		boss_started = time;
		phase = 1;
		state = "fighting";
		motion = Variant();
		next_clone = time + 2.5;
		emit("mid_boss_spawn");
	}
	if (is_nil(boss) || !actors.has(Dictionary(boss)[K.id])) return;
	Dictionary b = boss;
	if (!is_nil(motion)) {
		Dictionary mo = motion;
		double t = minf(1.0, (time - (double)mo[K.at]) / (double)mo[K.duration]);
		Array s = mo[K.start];
		Array e = mo[K.end];
		b[K.pos] = arr2((double)s[0] + ((double)e[0] - (double)s[0]) * t, (double)s[1] + ((double)e[1] - (double)s[1]) * t);
		if (!(bool)mo.get(K.drop, false)) {
			Array pos = b[K.pos];
			pos[1] = (double)pos[1] - 230.0 * 4.0 * t * (1.0 - t);
		}
		if (t >= 1.0) {
			motion = Variant();
			pose(b, 4);
			sound(b, "mbland");
			b[K.grounded] = true;
			if (state == "center_jump") {
				state = "fighting";
				phase = 2;
				emit("mid_phase_two");
			}
		}
	} else if (phase == 1) {
		walk_platforms(b, dt);
	}
	if (phase == 1 && (double)b[K.hp] <= (double)r["split_hp"] && time - (double)boss_started >= (double)r["first_min_s"] &&
			!reposition) {
		reposition = true;
		state = "center_jump";
		double x = el(scene[K.mid_center], 0) + rng->randf_range(-18.0, 18.0);
		jump(arr2(x, -118.0), 1.45);
		emit("mid_center_return");
	}
	if (time >= (double)b[K.next_attack]) start_mid_volley(b);
	if (time >= next_clone) {
		int64_t clones = 0;
		rows = actors.values();
		for (int64_t i = 0; i < rows.size(); i++) {
			if (Dictionary(rows[i])[K.kind] == K.clone) clones += 1;
		}
		if (clones < 24) clone();
		double fraction = maxf(0.0, minf(1.0, (double)b[K.hp] / (double)r["hp"]));
		next_clone = time + (double)r["clone_period_low_s"] +
				((double)r["clone_period_full_s"] - (double)r["clone_period_low_s"]) * fraction;
	}
	rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary a6 = rows[i];
		if (a6[K.kind] == K.clone) {
			clone_step(a6, dt);
			if (actors.has(a6[K.id]) && time >= (double)a6[K.next_attack]) start_mid_volley(a6);
		}
	}
}

// ================================================================ boss

void CityController::enter(const String &s) {
	state = s;
	stage_at = time;
	emit("stage", d2(K.state, s, K.round, round_number));
}

void CityController::boss_gated_damage(Dictionary a, double value) {
	Dictionary r = entities[K.encounter];
	String k = a[K.kind];
	if (k == "tank") {
		if (is_nil(a[K.timer])) {
			a[K.timer] = time;
			emit("tank_timer", d1(K.id, (int64_t)a[K.id]));
		}
		a[K.damage_taken] = minf((double)r["tank_hp"], (double)a[K.damage_taken] + value);
		a[K.hp] = maxf(1.0, (double)r["tank_hp"] - (double)a[K.damage_taken]);
		props(a, d1(K.HITPOINTS, roundi((double)a[K.hp])));
	} else if (k == "claw") {
		double floor_hp = maxf(0.0, (double)r["claw_floor_start"] * (1.0 - (time - (double)a[K.born]) / (double)r["claw_min_s"]));
		a[K.hp] = maxf(floor_hp, (double)a[K.hp] - value);
		props(a, d1(K.HITPOINTS, maxi(1, ceili((double)a[K.hp]))));
		if ((double)a[K.hp] <= 0.0) {
			world_sound("dronedeath");
			remove(a, K.INTERNAL);
			emit("claw_dead", d2(K.id, (int64_t)a[K.id], K.round, round_number));
		}
	} else if (k == "body" && state != "exploding" && state != "death_fall" && state != "done") {
		double floor_hp2;
		if (is_nil(ramp_at)) {
			floor_hp2 = r["boss_opening_floor"];
		} else {
			floor_hp2 = maxf(0.0, (double)r["boss_opening_floor"] * (1.0 - (time - (double)ramp_at) / (double)r["boss_ramp_s"]));
		}
		if (round_number < 3) floor_hp2 = maxf(1.0, floor_hp2);
		a[K.hp] = maxf(floor_hp2, (double)a[K.hp] - value);
		props(a, d1(K.HITPOINTS, maxi(1, ceili((double)a[K.hp]))));
	}
}

void CityController::begin_tanks() {
	Dictionary r = entities[K.encounter];
	enter("tank_entry");
	for (int64_t side = 0; side < 2; side++) {
		Dictionary extra;
		extra[K.hp] = (double)r["tank_hp"];
		extra[K.facing] = (int64_t)(side == 0 ? 0 : 180);
		extra[K.side] = side;
		extra[K.timer] = Variant();
		extra[K.damage_taken] = 0.0;
		extra[K.roll_at] = time;
		extra[K.roll_slot] = (int64_t)6;
		extra[K.next_attack] = time + (double)r["tank_entry_s"] + 2.0;
		Dictionary pr;
		pr[K.hitpoints] = (int64_t)r["tank_hp"];
		pr[K.removetype] = (int64_t)0;
		pr[K.z] = (int64_t)65;
		extra[K.properties] = pr;
		Dictionary a = new_actor(K.tank, "city.transport", Array(scene[K.tank_starts])[side], arr2(0.0, 0.0), INF, extra);
		tanks.push_back(a[K.id]);
		for (int i = 0; i < 4; i++) spawn_formation(side, true);
	}
}

void CityController::tanks_step() {
	Dictionary r = entities[K.encounter];
	for (int64_t i = 0; i < tanks.size(); i++) {
		Variant oid = tanks[i];
		Variant found = actors.get(oid, Variant());
		if (is_nil(found) || Dictionary(found)[K.kind] != K.tank) continue;
		Dictionary a = found;
		int64_t side = a[K.side];
		if (state == "tank_entry") {
			double t = minf(1.0, (time - stage_at) / (double)r["tank_entry_s"]);
			Array start = Array(scene[K.tank_starts])[side];
			Array end = Array(scene[K.tank_ends])[side];
			a[K.pos] = arr2((double)start[0] + ((double)end[0] - (double)start[0]) * t,
					(double)start[1] + ((double)end[1] - (double)start[1]) * t);
			if (time >= (double)a[K.roll_at]) {
				int64_t roll = a[K.roll_slot];
				anim(a, roll, roll == 6 ? 2.508 : 2.706);
				sound(a, "transproll");
				a[K.roll_slot] = 13 - (int64_t)a[K.roll_slot];
				a[K.roll_at] = time + 2.5;
				schedule(1.88, "tank_slam", d1(K.owner, oid));
			}
		}
		if (state == "tanks" && time >= (double)a[K.next_attack]) {
			anim(a, 2, 2.112);
			schedule(1.056, "tank_missile", d1(K.owner, oid));
			double front = el(a[K.pos], 0) + (side == 0 ? el(a[K.size], 0) - 35.0 : 35.0);
			int64_t infantry = 0;
			Array rows = actors.values();
			for (int64_t j = 0; j < rows.size(); j++) {
				if (Dictionary(rows[j])[K.kind] == K.infantry) infantry += 1;
			}
			if (infantry < (int64_t)Dictionary(entities[K.npc])["ground_cap"]) {
				String vid = rng->randi_range(0, 1) == 0 ? "city.baller" : "city.gunner";
				spawn_infantry(arr2(front, 850.0), Variant(), vid, (int64_t)a[K.facing]);
			}
			a[K.next_attack] = time + (double)r["tank_spawn_period_s"] * rng->randf_range(0.88, 1.12);
		}
		if (state == "tanks" && !is_nil(a[K.timer]) && time - (double)a[K.timer] >= (double)r["tank_min_s"] &&
				(double)a[K.damage_taken] >= (double)r["tank_hp"]) {
			world_sound("mechdeath");
			emit("destroy_once", d2(K.id, oid, K.reason, K.INTERNAL));
			a[K.kind] = K.tank_wreck;
			a[K.expiry] = time + 3.234;
			emit("tank_dead", d2(K.id, oid, K.elapsed, time - (double)a[K.timer]));
		}
	}
	if (state == "tank_entry" && time - stage_at >= (double)r["tank_entry_s"]) {
		enter("tanks");
		for (int64_t i = 0; i < tanks.size(); i++) {
			if (actors.has(tanks[i])) {
				anim(actors[tanks[i]], 0, 0.594);
				world_sound("transpslam");
			}
		}
		next_copter = time;
		next_formation = time + 1.0;
		next_tank_fly = time + 1.0;
	}
	Array living;
	for (int64_t i = 0; i < tanks.size(); i++) {
		if (actors.has(tanks[i]) && Dictionary(actors[tanks[i]])[K.kind] == K.tank) living.push_back(actors[tanks[i]]);
	}
	if (state != "tanks") return;
	if (!living.is_empty()) {
		if (time >= next_copter) {
			int64_t copters = 0;
			Array rows = actors.values();
			for (int64_t j = 0; j < rows.size(); j++) {
				if (Dictionary(rows[j])[K.kind] == K.copter) copters += 1;
			}
			int64_t n = maxi(0, (int64_t)r["copter_cap"] - copters);
			for (int64_t j = 0; j < n; j++) {
				double x = rng->randf_range(-600.0, 1700.0);
				new_actor(K.copter, "city.copter", arr2(x, -1248.0), arr2(0.0, 0.0), INF, d1(K.next_attack, time + 3.0));
			}
			next_copter = time + (double)r["copter_respawn_s"];
		}
		if (time >= next_formation) {
			for (int64_t j = 0; j < living.size(); j++) spawn_formation((int64_t)Dictionary(living[j])[K.side], false);
			next_formation = time + (double)r["formation_period_s"];
		}
		if (time >= next_tank_fly) {
			for (int64_t j = 0; j < living.size(); j++) {
				Dictionary a3 = living[j];
				int64_t flyers = 0;
				Array rows = actors.values();
				for (int64_t q = 0; q < rows.size(); q++) {
					if (Dictionary(rows[q])[K.kind] == K.flyer) flyers += 1;
				}
				if (flyers < (int64_t)Dictionary(entities[K.npc])["fly_cap"]) {
					spawn_flyer(arr2(el(a3[K.pos], 0) + el(a3[K.size], 0) / 2.0, el(a3[K.pos], 1) - 90.0));
				}
			}
			next_tank_fly = time + 3.6;
		}
	} else {
		enter("clear_adds");
	}
}

void CityController::tank_slam(const Dictionary &e) {
	Variant found = actors.get(e[K.owner], Variant());
	if (!is_nil(found) && Dictionary(found)[K.kind] == K.tank) sound(found, "transpslam");
}

void CityController::tank_missile(const Dictionary &e) {
	Variant found = actors.get(e[K.owner], Variant());
	if (!is_nil(found) && Dictionary(found)[K.kind] == K.tank) launch_missile(found, true);
}

void CityController::spawn_body() {
	Dictionary r = entities[K.encounter];
	Dictionary extra;
	extra[K.hp] = (double)r["boss_hp"];
	Dictionary pr;
	pr[K.removetype] = (int64_t)0;
	pr[K.armor] = (int64_t)r["boss_armor"];
	pr[K.soundprefix] = "city.mech";
	extra[K.properties] = pr;
	Dictionary b = new_actor(K.body, "city.grandoverseer", scene[K.boss_start], arr2(0.0, 0.0), INF, extra);
	boss = b;
	b[K.anchors] = Dictionary();
	const double pairs[2][2] = { { -1, 75.0 }, { 1, 475.0 } };
	for (const auto &pair : pairs) {
		double dx = pair[1];
		Dictionary ae;
		ae[K.owner] = b[K.id];
		ae[K.offset] = arr2(dx, 150.0);
		Dictionary to;
		to[K.xmp] = roundi(dx * 256.0);
		to[K.ymp] = (int64_t)(150 * 256);
		Dictionary mv;
		mv[K.relativeto] = d1(K.objid, b[K.id]);
		mv[K.to] = to;
		ae[K.properties] = d1(K.move, mv);
		Dictionary anchor = new_actor(K.anchor, "", arr2(el(b[K.pos], 0) + dx, el(b[K.pos], 1) + 150.0), arr2(0.0, 0.0), INF, ae);
		DI(b[K.anchors])[(int64_t)pair[0]] = anchor[K.id];
		AR(b[K.children]).push_back(anchor[K.id]);
	}
	round_number = 1;
	phase = 1;
	enter("body_entry");
	world_sound("lab.bulkhead");
}

void CityController::make_claws() {
	Dictionary r = entities[K.encounter];
	Dictionary b = boss;
	double cx, cy;
	center(K, b, cx, cy);
	claws = Array();
	const int64_t sides[2] = { -1, 1 };
	for (int64_t side : sides) {
		Dictionary extra;
		extra[K.hp] = (double)r["claw_hp"];
		extra[K.side] = side;
		extra[K.properties] = d1(K.removetype, (int64_t)0);
		Dictionary a = new_actor(K.claw, side < 0 ? "city.pincerleft" : "city.pincerright",
				arr2(cx + (double)side * 140.0 - 125.0, cy - 125.0), arr2((double)side * 110.0, 130.0), INF, extra);
		claws.push_back(a[K.id]);
		double off0 = side < 0 ? 155.0 : 95.0, off1 = 100.0;
		Dictionary ae;
		ae[K.owner] = a[K.id];
		ae[K.offset] = arr2(off0, off1);
		Dictionary to;
		to[K.xmp] = roundi(off0 * 256.0);
		to[K.ymp] = roundi(off1 * 256.0);
		Dictionary mv;
		mv[K.relativeto] = d1(K.objid, a[K.id]);
		mv[K.to] = to;
		ae[K.properties] = d1(K.move, mv);
		Dictionary anchor =
				new_actor(K.anchor, "", arr2(el(a[K.pos], 0) + off0, el(a[K.pos], 1) + off1), arr2(0.0, 0.0), INF, ae);
		a[K.anchor] = anchor[K.id];
		AR(a[K.children]).push_back(anchor[K.id]);
		a[K.links] = Array();
		int64_t count = round_number == 1 ? 36 : 20;
		for (int64_t n = 0; n < count; n++) {
			Dictionary arm = new_actor(K.arm, "city.pincerarm", b[K.pos], arr2(0.0, 0.0), INF, d1(K.owner, a[K.id]));
			AR(a[K.links]).push_back(arm[K.id]);
			AR(a[K.children]).push_back(arm[K.id]);
		}
		a[K.links_configured] = false;
		arm_links(a);
	}
	emit("claws_spawn", d2(K.round, round_number, K.ids, claws.duplicate()));
}

void CityController::claw_step(double dt) {
	Dictionary b = boss;
	double bcx, bcy;
	center(K, b, bcx, bcy);
	for (int64_t i = 0; i < claws.size(); i++) {
		Variant oid = claws[i];
		Variant found = actors.get(oid, Variant());
		if (is_nil(found)) continue;
		Dictionary a = found;
		int64_t side = a[K.side];
		double t0 = bcx + (double)side * 450.0, t1 = el(b[K.pos], 1) + 650.0;
		double bd = INF;
		Array pv = players.values();
		for (int64_t j = 0; j < pv.size(); j++) {
			Array p = pv[j];
			if (((double)p[0] - bcx) * (double)side >= 0.0) {
				double acx, acy;
				center(K, a, acx, acy);
				double d = dist(acx, acy, p[0], p[1]);
				if (d < bd) {
					bd = d;
					t0 = p[0];
					t1 = p[1];
				}
			}
		}
		if (round_number == 1) {
			double acx, acy;
			center(K, a, acx, acy);
			Array vel = a[K.vel];
			vel[0] = approach(vel[0], maxf(-230.0, minf(230.0, (t0 - acx) * 0.22)), 120.0 * dt);
			double previous1 = vel[1];
			move_actor(a, dt, 650.0, false);
			Array v2 = a[K.vel];
			v2[1] = minf(650.0, v2[1]);
			bool contact = false;
			Array ids = a.get(K.contact_ids, Array());
			for (int64_t j = 0; j < ids.size(); j++) {
				if ((int64_t)ids[j] != 0) {
					contact = true;
					break;
				}
			}
			if (((bool)Array(a[K.blocked])[1] && previous1 > 0.0) || contact) {
				v2[1] = -rng->randf_range(360.0, 480.0);
				sound(a, "transpslam");
				emit("claw_bounce", d1(K.id, oid));
			}
		} else {
			double by = el(b[K.pos], 1);
			double desired0 = bcx + (double)side * maxf(180.0, minf(820.0, std::abs(t0 - bcx)));
			double desired1 = maxf(by - 180.0, minf(by + 850.0, t1));
			double cx, cy;
			center(K, a, cx, cy);
			double delta0 = desired0 - cx, delta1 = desired1 - cy;
			double length = maxf(1.0, std::sqrt(delta0 * delta0 + delta1 * delta1));
			double speed = minf(300.0, length * 0.8);
			Array vel = a[K.vel];
			a[K.vel] = arr2(approach(vel[0], delta0 / length * speed, 280.0 * dt), approach(vel[1], delta1 / length * speed, 280.0 * dt));
			Array body_delta = b.get(K.step_delta, arr2(0.0, 0.0));
			a[K.pos] = arr2(el(a[K.pos], 0) + (double)body_delta[0], el(a[K.pos], 1) + (double)body_delta[1]);
			move_actor(a, dt, 0.0, false);
		}
		double acx, acy;
		center(K, a, acx, acy);
		if ((acx - bcx) * (double)side < 80.0) {
			AR(a[K.pos])[0] = bcx + (double)side * 80.0 - 125.0;
			AR(a[K.vel])[0] = (double)side * std::abs(el(a[K.vel], 0));
		}
		double reach = round_number == 1 ? 1600.0 : 950.0;
		center(K, a, acx, acy);
		if (std::abs(acx - bcx) > reach) AR(a[K.vel])[0] = (double)(-side) * 160.0;
		pose(a, std::abs(el(a[K.vel], 0)) > std::abs(el(a[K.vel], 1)) ? 2 : 3);
		arm_links(a);
	}
}

void CityController::arm_links(Dictionary a) {
	Dictionary b = boss;
	Variant rf = actors.get(Dictionary(b[K.anchors]).get(a[K.side], Variant()), Variant());
	Variant tf = actors.get(a[K.anchor], Variant());
	// (actors[...] of a missing one: the script stops here)
	if (is_nil(rf) || is_nil(tf)) return;
	Dictionary root = rf;
	Dictionary tip = tf;
	root[K.pos] = arr2(el(b[K.pos], 0) + el(root[K.offset], 0), el(b[K.pos], 1) + el(root[K.offset], 1));
	tip[K.pos] = arr2(el(a[K.pos], 0) + el(tip[K.offset], 0), el(a[K.pos], 1) + el(tip[K.offset], 1));
	Array links = a[K.links];
	int64_t count = links.size();
	bool changed = !(bool)a.get(K.links_configured, false);
	int64_t n = 0;
	for (int64_t i = 0; i < links.size(); i++) {
		n += 1;
		Variant af = actors.get(links[i], Variant());
		if (is_nil(af)) return;
		Dictionary arm = af;
		int64_t pct = roundi(100.0 * (double)n / (double)(count + 1));
		double t = (double)pct / 100.0;
		double r0 = el(root[K.pos], 0), r1 = el(root[K.pos], 1), q0 = el(tip[K.pos], 0), q1 = el(tip[K.pos], 1);
		arm[K.pos] = arr2(r0 + (q0 - r0) * t - 48.0, r1 + (q1 - r1) * t - 48.0);
		if (changed) {
			Dictionary lerp;
			lerp[K.target] = d1(K.objid, tip[K.id]);
			lerp[K.percentage] = pct;
			lerp[K.center] = true;
			Dictionary mv;
			mv[K.relativeto] = d1(K.objid, root[K.id]);
			mv[K.lerp] = lerp;
			props(arm, d1(K.MOVE, mv));
		}
	}
	a[K.links_configured] = true;
}

void CityController::collapse() {
	Dictionary b = boss;
	enter("falling");
	props(b, d2(K.HITBOXDAMAGE, (int64_t)0, K.DAMAGE, (int64_t)0));
	anim(b, 2, 1.254);
	b[K.vel] = arr2(0.0, 0.0);
	if (is_nil(ramp_at)) ramp_at = time;
	emit("body_collapse", d1(K.round, round_number));
}

Variant CityController::choose_locked_target() {
	if (!players.has(locked_target)) {
		Variant best;
		Array keys = players.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Variant k = keys[i];
			if (is_nil(best)) {
				best = k;
				continue;
			}
			double ky = el(players[k], 1), by = el(players[best], 1);
			if (ky < by || (ky == by && UtilityFunctions::str(k) < UtilityFunctions::str(best))) best = k;
		}
		locked_target = best;
		emit("target_locked", d1(K.target, UtilityFunctions::str(locked_target)));
	}
	return players.get(locked_target, Variant());
}

void CityController::body_attack() {
	Dictionary b = boss;
	String mode = String(b.get(K.next_mode, "bomb"));
	b[K.next_mode] = mode == "bomb" ? "shot" : "bomb";
	emit("body_attack", d1(K.mode, mode));
	if (mode == "bomb") {
		anim(b, 6, 1.254);
		for (int64_t n = 0; n < 8; n++) schedule(1.254 + (double)n * 0.330, "body_emit", d2(K.mode, "bomb", K.index, n));
		b[K.next_attack] = time + 4.3;
	} else {
		anim(b, 3, 1.188);
		for (int64_t n = 0; n < 10; n++) schedule(1.188 + (double)n * 0.396, "body_emit", d2(K.mode, "shot", K.index, n));
		b[K.next_attack] = time + 5.4;
	}
}

void CityController::body_emit(const Dictionary &e) {
	if (state != "airborne" || round_number < 2) return;
	Dictionary b = boss;
	if (e[K.mode] == Variant("bomb")) {
		anim(b, 7, 0.330);
		schedule(0.066, "body_round", d1(K.mode, "bomb"));
	} else {
		anim(b, 4, 0.396);
		schedule(0.066, "body_round", d1(K.mode, "shot"));
	}
}

void CityController::body_round(const Dictionary &e) {
	if (state != "airborne" || round_number < 2) return;
	Dictionary b = boss;
	if (e[K.mode] == Variant("bomb")) {
		Array point = emit_point(b, 7, 0);
		Dictionary bomb = fire(b, "city.overseerb", Variant(), arr2(0.0, 1.0), point, K.bomb, d1(K.life, 2.0));
		bomb[K.vel] = arr2(rng->randf_range(-70.0, 70.0), 180.0);
	} else {
		Dictionary rules = entities[K.projectile];
		double low = maxf(1.0, minf(179.0, (double)rules["body_down_min_deg"]));
		double high = maxf(low, minf(179.0, (double)rules["body_down_max_deg"]));
		double round_spread = rules["body_round_spread_deg"];
		double round_offset = rng->randf_range(-round_spread, round_spread);
		Array angles;
		Array points = Dictionary(emitters[b[K.vid]])["4"];
		double shot_spread = rules["body_shot_spread_deg"];
		for (int64_t i = 0; i < points.size(); i++) {
			double degrees = maxf(low, minf(high, (double)Dictionary(points[i])[K.angle] + round_offset +
															   rng->randf_range(-shot_spread, shot_spread)));
			double angle = Math::deg_to_rad(degrees);
			angles.push_back(degrees);
			Array point = emit_point(b, 4, i);
			fire(b, "city.oshot", Variant(), arr2(gcos(angle), gsin(angle)), point, K.shot, Dictionary());
		}
		emit("body_downward_round", d1(K.angles, angles));
	}
}

bool CityController::final_ready() const {
	Dictionary r = entities[K.encounter];
	return round_number >= 3 && (double)Dictionary(boss)[K.hp] <= 0.0 && !is_nil(final_at) &&
			time - (double)final_at >= (double)r["final_min_s"] - 1e-8 && !is_nil(ramp_at) &&
			time - (double)ramp_at >= (double)r["boss_ramp_s"] - 1e-8;
}

void CityController::explode() {
	if (state == "exploding") return;
	enter("exploding");
	last_burst = time - 0.5;
	Dictionary values;
	values[K.HITBOXDAMAGE] = (int64_t)0;
	values[K.DAMAGE] = (int64_t)0;
	values[K.INVULNERABLE] = true;
	props(boss, values);
	for (int64_t i = 0; i < claws.size(); i++) {
		if (actors.has(claws[i])) remove(actors[claws[i]], K.INTERNAL);
	}
}

void CityController::body_step(double dt) {
	Dictionary r = entities[K.encounter];
	Dictionary b = boss;
	if (state == "body_entry" && time - stage_at >= 2.05) {
		world_sound("lab.bulkheadup");
		make_claws();
		enter("airborne");
	}
	if (state == "airborne") {
		Array before = Array(b[K.pos]).duplicate();
		if (round_number >= 2 && !special_final) {
			Variant p = choose_locked_target();
			if (!is_nil(p)) {
				double desired0 = maxf(-800.0, minf(1900.0, el(p, 0) - el(b[K.size], 0) / 2.0));
				double desired1 = maxf(-1248.0, minf(180.0, el(p, 1) - 750.0));
				Array pos = b[K.pos];
				b[K.pos] = arr2(approach(pos[0], desired0, 200.0 * dt), approach(pos[1], desired1, 180.0 * dt));
			}
			if (time >= (double)b.get(K.next_attack, 0.0)) body_attack();
		}
		b[K.step_delta] = arr2(el(b[K.pos], 0) - (double)before[0], el(b[K.pos], 1) - (double)before[1]);
		claw_step(dt);
		bool living = false;
		for (int64_t i = 0; i < claws.size(); i++) {
			if (actors.has(claws[i])) living = true;
		}
		if (final_ready()) {
			explode();
		} else if (!living && !special_final) {
			special_final = round_number >= 3;
			collapse();
		}
	} else if (state == "falling" || state == "death_fall") {
		double previous_y = el(b[K.pos], 1);
		AR(b[K.vel])[1] = (double)r["fall_speed"];
		Array pos = b[K.pos];
		pos[1] = (double)pos[1] + el(b[K.vel], 1) * dt;
		double rect0 = pos[0], rect2 = el(b[K.size], 0), rect3 = el(b[K.size], 1) + (double)pos[1] - previous_y;
		Array rows = actors.values();
		for (int64_t i = 0; i < rows.size(); i++) {
			Dictionary a = rows[i];
			if (a[K.kind] == K.cargo) {
				Array box;
				box.push_back(Array(a[K.pos])[0]);
				box.push_back(Array(a[K.pos])[1]);
				box.push_back(Array(a[K.size])[0]);
				box.push_back(Array(a[K.size])[1]);
				if (overlap(rect0, previous_y, rect2, rect3, box)) {
					remove(a, K.HITPOINTS);
					emit("cargo_crushed", d1(K.id, (int64_t)a[K.id]));
				}
			}
		}
		if (el(b[K.pos], 1) >= (double)scene[K.boss_ground_y]) {
			AR(b[K.pos])[1] = (double)scene[K.boss_ground_y];
			AR(b[K.vel])[1] = 0.0;
			sound(b, "bigslam");
			emit("shake", d2(K.magnitude, (int64_t)8, K.duration, (int64_t)500));
			if (state == "death_fall") {
				new_actor(K.corpse, "city.bosscorpse", b[K.pos], arr2(0.0, 0.0), INF, Dictionary());
				remove(b, K.BLOCKED);
				victory();
			} else {
				enter("resting");
				anim(b, 1, (double)r["ground_rest_s"]);
				sound(b, "lab.bulkhead");
			}
		}
	} else if (state == "resting" && time - stage_at >= (double)r["ground_rest_s"]) {
		enter("waking");
		anim(b, 6, (double)r["wake_s"]);
		sound(b, "lab.bulkheadup");
		// (its template's body hit: r4's 45; the normal Vanquished's 30)
		props(b, d1(K.HITBOXDAMAGE, (int64_t)props_of("city.grandoverseer").get("hitboxdamage", 45)));
	} else if (state == "waking" && time - stage_at >= (double)r["wake_s"]) {
		enter("rising");
		Array tgt = special_final ? arr2(416.0, (double)scene[K.boss_hover_y]) : arr2(el(b[K.pos], 0), (double)scene[K.boss_hover_y]);
		Dictionary mo;
		mo[K.start] = Array(b[K.pos]).duplicate();
		mo[K.end] = tgt;
		mo[K.at] = time;
		motion = mo;
	} else if (state == "rising") {
		double t = minf(1.0, (time - stage_at) / (double)r["rise_s"]);
		Dictionary mo = motion;
		Array s = mo[K.start];
		Array e = mo[K.end];
		b[K.pos] = arr2((double)s[0] + ((double)e[0] - (double)s[0]) * t, (double)s[1] + ((double)e[1] - (double)s[1]) * t);
		if (t >= 1.0) {
			enter("airborne");
			b[K.next_attack] = time + 0.3;
			if (special_final) {
				emit("final_relaunch_ready");
				if (final_ready()) explode();
			} else {
				round_number += 1;
				phase = round_number;
				choose_locked_target();
				make_claws();
				if (round_number == 3) final_at = time;
			}
		}
	} else if (state == "exploding") {
		if (time - last_burst >= 0.4) {
			anim(b, 5, 0.528);
			sound(b, "bossx");
			last_burst = time;
			double fx = el(b[K.pos], 0) + rng->randf_range(0.0, 400.0);
			double fy = el(b[K.pos], 1) + rng->randf_range(0.0, 400.0);
			new_actor(K.fx, "city.cpop", arr2(fx, fy), arr2(0.0, 0.0), 0.875, Dictionary());
		}
		if (time - stage_at >= 2.4) {
			enter("death_fall");
			b[K.vel] = arr2(0.0, 0.0);
		}
	}
}

void CityController::boss_encounter_step(double dt) {
	Dictionary r = entities[K.encounter];
	if (state == "opening") {
		int64_t flyers = 0;
		Array rows = actors.values();
		for (int64_t i = 0; i < rows.size(); i++) {
			if (Dictionary(rows[i])[K.kind] == K.flyer) flyers += 1;
		}
		if (opening_spawned < (int64_t)r["opening_count"] && time >= next_opening && flyers < (int64_t)r["opening_cap"]) {
			spawn_flyer(Variant());
			opening_spawned += 1;
			double interval = opening_spawned < 6 ? rng->randf_range(1.55, 1.95) : rng->randf_range(0.75, 1.75);
			next_opening = time + interval;
		}
		bool any_flyer = false;
		rows = actors.values();
		for (int64_t i = 0; i < rows.size(); i++) {
			if (Dictionary(rows[i])[K.kind] == K.flyer) {
				any_flyer = true;
				break;
			}
		}
		if (opening_spawned == (int64_t)r["opening_count"] && !any_flyer) begin_tanks();
	} else if (state == "tank_entry" || state == "tanks") {
		tanks_step();
	} else if (state == "clear_adds") {
		bool adds = false;
		Array rows = actors.values();
		for (int64_t i = 0; i < rows.size(); i++) {
			String k = Dictionary(rows[i])[K.kind];
			if (one_of(k, { "flyer", "infantry", "skiff", "hawk", "copter", "tank_wreck" })) {
				adds = true;
				break;
			}
		}
		if (!adds) spawn_body();
	} else if (!is_nil(boss)) {
		body_step(dt);
	}
}

Array CityController::current_targets() const {
	Array out;
	if (boss_kind) {
		for (int64_t i = 0; i < claws.size(); i++) {
			if (actors.has(claws[i])) out.push_back(claws[i]);
		}
		for (int64_t i = 0; i < tanks.size(); i++) {
			if (actors.has(tanks[i]) && Dictionary(actors[tanks[i]])[K.kind] == K.tank) out.push_back(tanks[i]);
		}
		if (!is_nil(boss) && actors.has(Dictionary(boss)[K.id])) out.push_back((int64_t)Dictionary(boss)[K.id]);
		Array rows = actors.values();
		for (int64_t i = 0; i < rows.size(); i++) {
			Dictionary a = rows[i];
			String k = a[K.kind];
			if (one_of(k, { "flyer", "infantry", "skiff", "copter", "hawk" })) out.push_back((int64_t)a[K.id]);
		}
	} else {
		if (!is_nil(boss) && actors.has(Dictionary(boss)[K.id])) out.push_back((int64_t)Dictionary(boss)[K.id]);
		Array ids = scene[K.sentry_ids];
		for (int64_t i = 0; i < ids.size(); i++) {
			int64_t id = ids[i];
			if (actors.has(id)) out.push_back(id);
		}
	}
	return out;
}
