#include "ma_forest_controller.h"
#include "ma_fields.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/templates/sort_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <initializer_list>
#include <limits>
#include <vector>

using namespace godot;

// Each function below is the GDScript function of the same name in
// forest.gd's Controller, statement for statement.

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double TAU = 6.2831853071795864769252867666;

// sin and cos kept apart (see ma_city_controller.cpp: no fused sincos)
double (*volatile libm_sin)(double) = ::sin;
double (*volatile libm_cos)(double) = ::cos;
inline double gsin(double x) { return libm_sin(x); }
inline double gcos(double x) { return libm_cos(x); }

inline double maxf(double a, double b) { return a > b ? a : b; }
inline double minf(double a, double b) { return a < b ? a : b; }
inline double clampf(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline int64_t maxi(int64_t a, int64_t b) { return a > b ? a : b; }
inline int64_t mini(int64_t a, int64_t b) { return a < b ? a : b; }
inline int64_t roundi(double x) { return (int64_t)std::round(x); }
inline bool is_nil(const Variant &v) { return v.get_type() == Variant::NIL; }
inline double el(const Variant &array, int64_t i) { return (double)Array(array)[i]; }
inline Array AR(const Variant &v) { return v; }
inline Dictionary DI(const Variant &v) { return v; }
inline Array arr2(const Variant &a, const Variant &b) {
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
inline int64_t posmod(int64_t x, int64_t y) {
	int64_t value = x % y;
	if ((value < 0 && y > 0) || (value > 0 && y < 0)) value += y;
	return value;
}
// ForestMission.center / .dist (real_t Vector2s)
inline void center(const Dictionary &a, double &cx, double &cy) {
	Array pos = a["pos"];
	Array size = a["size"];
	cx = (double)pos[0] + (double)size[0] / 2.0;
	cy = (double)pos[1] + (double)size[1] / 2.0;
}
inline double dist(double ax, double ay, double bx, double by) {
	return Vector2((real_t)ax, (real_t)ay).distance_to(Vector2((real_t)bx, (real_t)by));
}
// Pack.rect
inline void rect(const Dictionary &p, double r[4]) {
	r[0] = (double)(int64_t)p.get("xmp", 0) / 256.0;
	r[1] = (double)(int64_t)p.get("ymp", 0) / 256.0;
	r[2] = (double)(int64_t)p.get("wmp", 0) / 256.0;
	r[3] = (double)(int64_t)p.get("hmp", 0) / 256.0;
}
inline Dictionary d1(const char *k, const Variant &v) {
	Dictionary d;
	d[k] = v;
	return d;
}
inline Dictionary d2(const char *k1, const Variant &v1, const char *k2, const Variant &v2) {
	Dictionary d;
	d[k1] = v1;
	d[k2] = v2;
	return d;
}

struct Due {
	Dictionary e;
	double at;
};
struct DueBefore {
	bool operator()(const Due &a, const Due &b) const { return a.at < b.at; }
};
// choose_pillar's sort: nearer the player's x first
struct PillarNearer {
	const std::vector<double> *mid = nullptr;
	double px = 0.0;
	bool operator()(int64_t i, int64_t j) const { return std::abs((*mid)[i] - px) < std::abs((*mid)[j] - px); }
};

} // namespace

void ForestController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "pack", "seed_value"), &ForestController::setup);
	ClassDB::bind_method(D_METHOD("start"), &ForestController::start);
	ClassDB::bind_method(D_METHOD("set_players", "all"), &ForestController::set_players);
	ClassDB::bind_method(D_METHOD("add_damage", "value", "objid", "player_id", "event_id"), &ForestController::add_damage,
			DEFVAL(Variant()), DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("native_destroy", "objid", "reason"), &ForestController::native_destroy);
	ClassDB::bind_method(D_METHOD("step", "dt"), &ForestController::step);
	ClassDB::bind_method(D_METHOD("status"), &ForestController::status);
	ClassDB::bind_method(D_METHOD("internals"), &ForestController::internals);
	ClassDB::bind_method(D_METHOD("get_actors"), &ForestController::get_actors);
	ClassDB::bind_method(D_METHOD("get_state"), &ForestController::get_state);
	ClassDB::bind_method(D_METHOD("get_phase"), &ForestController::get_phase);
	ClassDB::bind_method(D_METHOD("get_time"), &ForestController::get_time);
	ClassDB::bind_method(D_METHOD("get_boss"), &ForestController::get_boss);
	ClassDB::bind_method(D_METHOD("get_players"), &ForestController::get_players);
	ClassDB::bind_method(D_METHOD("get_action"), &ForestController::get_action);
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "actors", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_actors");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "state", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_state");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "phase", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_phase");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_time");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "boss", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_boss");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "players", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "",
			"get_players");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "action", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_action");
}

void ForestController::setup(const Variant &pack, int64_t seed_value) {
	if (!ma::holder_ok(pack)) return;
	kernel.instantiate();
	next_slam = INF;
	kind = String(ma::field(pack, "kind"));
	entities = ma::field(pack, "entities");
	scene = ma::field(pack, "scene");
	templates = ma::field(pack, "templates");
	dynamic_templates = ma::field(pack, "dynamic_templates");
	solids = ma::field(pack, "solids");
	rng.instantiate();
	rng->set_seed(seed_value);
	boss_pillar = scene.get("boss_pillar", 0);
	spawn_regions = scene.get("spawn_regions", scene.get("flats", Array()));
	for (int64_t i = 0; i < spawn_regions.size(); i++) platform_next.push_back(rng->randf_range(0.1, 0.6));
	tick_boxes = solids;
	int64_t oid = scene["boss_id"];
	Dictionary p = templates[String::num_int64(oid)];
	double r[4];
	rect(p, r);
	boss["id"] = oid;
	boss["vid"] = p["vid"];
	boss["pos"] = arr2(r[0], r[1]);
	boss["size"] = arr2(r[2], r[3]);
	boss["facing"] = (int64_t)p.get("facing", 0);
	boss["pose"] = (int64_t)p.get("pose", 1);
}

Dictionary ForestController::props_of(const String &vid) const {
	return Dictionary(dynamic_templates.get(vid, Dictionary())).duplicate(true);
}

void ForestController::emit(const char *k, const Dictionary &data) {
	Dictionary e = data.duplicate(true);
	e["kind"] = String(k);
	e["at"] = time;
	events.push_back(e);
}

Array ForestController::drain() {
	Array out = events;
	events = Array();
	return out;
}

void ForestController::start() {
	if (state == "waiting") state = "dormant";
}

Variant ForestController::set_players(const Dictionary &all) {
	players = Dictionary();
	Array keys = all.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Variant value = all[keys[i]];
		if (value.get_type() != Variant::DICTIONARY) return Variant();
		Dictionary row = value;
		Variant alive = row.get("alive", true);
		Variant::Type t = alive.get_type();
		if (t != Variant::BOOL && t != Variant::INT && t != Variant::FLOAT) return Variant();
		if (!(bool)alive) continue;
		if (!row.has("center")) return Variant();
		Variant c = row["center"];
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

Variant ForestController::target(const Dictionary &a, double distance) const {
	double cx, cy;
	center(a, cx, cy);
	Variant best;
	double bd = INF;
	Array values = players.values();
	for (int64_t i = 0; i < values.size(); i++) {
		Array p = values[i];
		double d = dist(cx, cy, p[0], p[1]);
		if (d < bd) {
			bd = d;
			best = p;
		}
	}
	if (is_nil(best)) return Variant();
	return bd <= distance ? best : Variant();
}

void ForestController::face(Dictionary a, double sign) {
	int64_t f = sign >= 0 ? 0 : 180;
	if ((int64_t)a["facing"] != f) {
		a["facing"] = f;
		emit("props", d2("id", a["id"], "values", d1("FACING", f)));
	}
}

void ForestController::pose(Dictionary a, int64_t value) {
	if ((int64_t)a["pose"] != value) {
		a["pose"] = value;
		emit("props", d2("id", a["id"], "values", d1("POSE", value)));
	}
}

void ForestController::anim(const Dictionary &a, int64_t slot, double duration) {
	Dictionary d;
	d["id"] = a["id"];
	d["anim"] = slot;
	d["duration"] = duration;
	emit("anim", d);
}

void ForestController::sound(const Dictionary &a, const char *sound_name) {
	emit("sound", d2("id", a["id"], "name", String("forest.") + sound_name));
}

Dictionary ForestController::new_actor(const char *k, const String &vid, const Array &pos, const Array &vel, double life,
		const Dictionary &extra) {
	Dictionary p = props_of(vid);
	int64_t oid = next_id;
	next_id += 1;
	double r[4];
	rect(p, r);
	String kk = k;
	Dictionary a;
	a["id"] = oid;
	a["kind"] = kk;
	a["vid"] = vid;
	a["pos"] = arr2(pos[0], pos[1]);
	a["size"] = arr2(r[2], r[3]);
	a["vel"] = arr2(vel[0], vel[1]);
	a["hp"] = p.get("hitpoints", Variant());
	a["born"] = time;
	a["expiry"] = time + life;
	a["grounded"] = false;
	a["facing"] = (int64_t)0;
	a["pose"] = (int64_t)1;
	a["next_jump"] = 0.0;
	a["owner"] = boss["id"];
	a["gravity"] = 0.0;
	a["children"] = Array();
	a["patrol_sign"] = kk == "bug" ? (rng->randi_range(0, 1) == 0 ? (int64_t)-1 : (int64_t)1) : (int64_t)1;
	if (one_of(kk, { "seed", "groundseed", "fireball" })) a["facing"] = (double)vel[0] < 0 ? (int64_t)180 : (int64_t)0;
	if (kk == "firebomb") {
		a["facing"] = posmod((int64_t)(Math::rad_to_deg(std::atan2((double)vel[1], (double)vel[0])) + 180.0), 360);
	}
	a.merge(extra, true);
	actors[oid] = a;
	emit("create", d1("actor", a));
	return a;
}

void ForestController::remove(Dictionary a, const char *reason) {
	if (retired.has(a["id"])) return;
	retired[a["id"]] = true;
	actors.erase(a["id"]);
	emit("remove", d2("actor", a, "reason", String(reason)));
	Array children = a.get("children", Array());
	for (int64_t i = 0; i < children.size(); i++) {
		if (actors.has(children[i])) remove(actors[children[i]], "INTERNAL");
	}
	String k = a["kind"];
	if ((k == "frog" || k == "bug") && String(reason) == "HITPOINTS") kills += 1;
}

Array ForestController::add_damage(double value, int64_t objid, const Variant &, const Variant &) {
	if (!std::isfinite(value) || value <= 0.0) return Array();
	if (objid == (int64_t)boss["id"]) {
		if (!(state == "dormant" || state == "fighting") || one_of(action, { "cocoon", "death_seek", "death_burst", "death_fall" })) {
			return Array();
		}
		damage = minf((double)DI(entities["boss"])["required_damage"], damage + value);
		if (is_nil(timer_start)) {
			timer_start = time;
			emit("timer_started", d1("phase", phase));
		}
	} else if (actors.has(objid)) {
		Dictionary a = actors[objid];
		String k = a["kind"];
		if (k == "frog" || k == "bug") {
			a["hp"] = (double)a["hp"] - value;
			if ((double)a["hp"] <= 0.0) remove(a, "HITPOINTS");
		}
	}
	return drain();
}

Array ForestController::native_destroy(int64_t objid, int64_t reason) {
	Variant found = actors.get(objid, Variant());
	if (!is_nil(found)) {
		Dictionary a = found;
		String k = a["kind"];
		if ((k == "frog" || k == "bug") && reason == 2) {
			remove(a, "HITPOINTS");
		} else if (one_of(k, { "seed", "groundseed", "part", "flame", "fireball", "firebomb" }) && reason >= 1 && reason <= 7) {
			if (reason == 5) {
				impact(a);
			} else {
				static const char *const names[] = { "", "INTERNAL", "HITPOINTS", "SHIELD", "DAMAGES", "", "LIFETIME", "CANCEL" };
				remove(a, names[reason]);
			}
		}
	}
	return drain();
}

void ForestController::schedule(double delay, const char *k, const Dictionary &data) {
	Dictionary e = data.duplicate();
	e["at"] = time + delay;
	e["kind"] = String(k);
	pending.push_back(e);
}

bool ForestController::ready() const {
	Dictionary b = entities["boss"];
	if (damage < (double)b["required_damage"] || is_nil(timer_start)) return false;
	double minimum = kind == "mid" ? (double)b["min_s"] : (double)AR(b["phase_min_s"])[phase];
	return time - (double)timer_start >= minimum - 1e-8;
}

void ForestController::activate() {
	state = "fighting";
	next_attack = time + 0.25;
	emit("activated");
}

void ForestController::mid_attack() {
	Dictionary r = entities["boss"];
	Variant p = target(boss, INF);
	double cx, cy;
	center(boss, cx, cy);
	double distance = !is_nil(p) ? dist(cx, cy, el(p, 0), el(p, 1)) : INF;
	const char *mode = distance > (double)r["mid_medium_px"] ? "frog" : (distance <= (double)r["mid_near_px"] ? "groundseed" : "seed");
	if (!is_nil(p)) face(boss, el(p, 0) - cx);
	anim(boss, String(mode) == "frog" ? 2 : 3, 2.178);
	emit("mid_attack", d1("mode", String(mode)));
	for (int64_t i = 0; i < 3; i++) schedule(0.660 + (double)i * 0.330, "mid_emit", d2("mode", String(mode), "index", i));
	next_attack = time + (double)r["mid_attack_period_s"];
}

void ForestController::mid_emit(const Dictionary &e) {
	Dictionary b = boss;
	int64_t sign = (int64_t)b["facing"] == 0 ? 1 : -1;
	static const int64_t offsets[3][2] = { { 17, 39 }, { 20, 57 }, { 28, 32 } };
	const int64_t *d = offsets[(int64_t)e["index"]];
	Array pos = arr2(el(b["pos"], 0) + (sign > 0 ? el(b["size"], 0) - (double)d[0] - 32.0 : (double)d[0]), el(b["pos"], 1) + (double)d[1]);
	String mode = e["mode"];
	Dictionary r = entities["projectile"];
	if (mode == "frog") {
		int64_t frogs = 0;
		Array values = actors.values();
		for (int64_t i = 0; i < values.size(); i++) {
			if (DI(values[i])["kind"] == Variant("frog")) frogs += 1;
		}
		if (frogs >= (int64_t)DI(entities["npc"])["frog_cap"]) return;
		new_actor("frog", "forest.yjball", pos, arr2((double)sign * 200.0, -190.0), INF, d1("gravity", 700.0));
	} else if (mode == "seed") {
		double up = rng->randf_range(320.0, 410.0);
		double vx = (double)sign * rng->randf_range(190.0, 270.0);
		double gravity = r["seed_gravity_px_s2"];
		double life = up / gravity + rng->randf_range(0.12, 0.35);
		Dictionary a = new_actor("seed", "forest.gmseed", pos, arr2(vx, -up), life, d1("gravity", gravity));
		sound(a, "gthrow");
	} else {
		double vx = (double)sign * rng->randf_range(65.0, 110.0);
		Dictionary a2 = new_actor("groundseed", "forest.mbseed", pos, arr2(vx, -175.0), 8.0, d1("gravity", 228.8818359375));
		sound(a2, "gthrow");
	}
}

int64_t ForestController::count_bugs() const {
	int64_t n = 0;
	Array values = actors.values();
	for (int64_t i = 0; i < values.size(); i++) {
		if (DI(values[i])["kind"] == Variant("bug")) n += 1;
	}
	return n;
}

Dictionary ForestController::spawn_platform(int64_t region) {
	Dictionary r = entities["platforms"];
	Array sr = spawn_regions[region];
	static const int64_t sizes[8][2] = { { 8, 8 }, { 8, 8 }, { 12, 12 }, { 12, 12 }, { 48, 48 }, { 48, 64 }, { 64, 48 }, { 64, 64 } };
	const int64_t *size = sizes[rng->randi_range(0, 7)];
	String vid = String("forest.rock") + String::num_int64(size[0]) + "x" + String::num_int64(size[1]);
	double speed = rng->randf_range((double)r["speed_min_px_s"], (double)r["speed_max_px_s"]);
	double sr0 = sr[0], sr1 = sr[1], sr2 = sr[2];
	double x = rng->randf_range(sr0 + 8.0, sr0 + sr2 - (double)size[0] - 8.0);
	Dictionary extra;
	extra["region"] = region;
	extra["rise_speed"] = speed;
	extra["origin_y"] = sr1 + 6.0;
	extra["accelerated"] = false;
	extra["previous_y"] = sr1 + 6.0;
	extra["owner"] = (int64_t)0;
	Dictionary vel;
	vel["yvel"] = (int64_t)0;
	vel["yaccel"] = (int64_t)-5;
	vel["minyvel"] = -roundi(speed * 65536.0 / 1000.0);
	extra["properties"] = d1("move", d1("vel", vel));
	Dictionary a = new_actor("platform", vid, arr2(x, sr1 + 6.0), arr2(0.0, 0.0), (double)r["life_s"], extra);
	double ceiling = -1600.0;
	double ax = el(a["pos"], 0);
	for (int64_t i = 0; i < solids.size(); i++) {
		Array s = solids[i];
		double s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3];
		if (ax + (double)size[0] > s0 && ax < s0 + s2 && s1 + s3 < sr1 - 128.0) ceiling = maxf(ceiling, s1 + s3);
	}
	a["ceiling"] = ceiling;
	Dictionary d;
	d["id"] = a["id"];
	d["region"] = region;
	d["solid"] = size[0] >= 48;
	d["speed"] = speed;
	emit("platform_spawn", d);
	return a;
}

void ForestController::platforms_step() {
	if (kind != "boss") return;
	Dictionary r = entities["platforms"];
	if (state != "waiting") {
		for (int64_t i = 0; i < platform_next.size(); i++) {
			if (time >= (double)platform_next[i]) {
				int64_t count = 0;
				Array values = actors.values();
				for (int64_t j = 0; j < values.size(); j++) {
					Dictionary a = values[j];
					if (a["kind"] == Variant("platform") && (int64_t)a["region"] == i) count += 1;
				}
				if (count < (int64_t)r["cap_per_region"]) spawn_platform(i);
				platform_next[i] = time + (double)r["interval_s"] * rng->randf_range(0.75, 1.25);
			}
		}
	}
	platform_boxes = Array();
	// the rise as the script has it with the library: MissionKernel's
	Array recs = kernel->forest_platforms(actors, r, time);
	for (int64_t i = 0; i < recs.size(); i++) {
		Array rec = recs[i];
		Dictionary p = rec[0];
		if ((bool)rec[1]) emit("platform_accelerate", d2("id", p["id"], "speed", p["rise_speed"]));
		if ((bool)rec[2]) {
			remove(p, "BLOCKED");
			continue;
		}
		if (el(p["size"], 0) >= 48.0) {
			Array box;
			box.push_back(p["id"]);
			box.push_back(AR(p["pos"])[0]);
			box.push_back(AR(p["pos"])[1]);
			box.push_back(AR(p["size"])[0]);
			box.push_back(AR(p["size"])[1]);
			box.push_back(p["previous_y"]);
			platform_boxes.push_back(box);
		}
	}
	tick_boxes = solids;
}

void ForestController::bugs(bool air) {
	int64_t cap = DI(entities["npc"])["bug_cap"];
	const double offsets[2] = { 72.0, 152.0 };
	for (double dx : offsets) {
		if (count_bugs() >= cap) break;
		new_actor("bug", "forest.gobling", arr2(el(boss["pos"], 0) + dx, el(boss["pos"], 1) + el(boss["size"], 1) - 35.0),
				arr2(0.0, 0.0), INF, d1("gravity", (double)DI(entities["npc"])["gravity_px_s2"]));
	}
	emit("bug_drop", d2("air", air, "count", count_bugs()));
}

void ForestController::fire(bool air) {
	Dictionary b = boss;
	Dictionary r = entities["projectile"];
	Variant tgt = target(b, INF);
	Array pos = arr2(el(b["pos"], 0) + ((int64_t)b["facing"] == 0 ? 240.0 : 48.0), el(b["pos"], 1) + (air ? 180.0 : 128.0));
	double p0 = pos[0], p1 = pos[1];
	if (air) {
		double t0 = !is_nil(tgt) ? el(tgt, 0) : p0;
		double t1 = !is_nil(tgt) ? el(tgt, 1) : p1 + 500.0;
		double dx = t0 - p0;
		double dy = maxf(100.0, t1 - p1);
		double n = std::sqrt(dx * dx + dy * dy);
		double sp = r["firebomb_speed_px_s"];
		new_actor("firebomb", "forest.firebomb", pos, arr2(dx / n * sp, dy / n * sp), 12.0, Dictionary());
	} else {
		double dx2 = !is_nil(tgt) ? (el(tgt, 0) - p0) : ((int64_t)b["facing"] == 180 ? -500.0 : 500.0);
		double speed = r["fireball_speed_px_s"];
		double vx = clampf(dx2 / 2.0 + rng->randf_range(-80.0, 80.0), -380.0, 380.0);
		double vy = -std::sqrt(maxf(0.0, speed * speed - vx * vx));
		Dictionary extra;
		extra["gravity"] = (double)r["fireball_gravity_px_s2"];
		extra["max_fall"] = (double)r["fireball_max_fall_px_s"];
		Dictionary a = new_actor("fireball", "forest.fireball", pos, arr2(vx, vy), 12.0, extra);
		sound(a, "gmlaunch");
		Variant owner = a["id"];
		const int64_t sizes[5] = { 28, 24, 20, 16, 12 };
		for (int64_t size : sizes) {
			Dictionary child = new_actor("tail", String("forest.fbtail") + String::num_int64(size), pos, arr2(0.0, 0.0), 12.0,
					d1("follow", owner));
			AR(a["children"]).push_back(child["id"]);
			owner = child["id"];
		}
	}
	emit("boss_fire", d1("air", air));
}

int64_t ForestController::choose_pillar(bool adjacent) {
	Array pillars = scene["pillars"];
	Variant p = target(boss, INF);
	std::vector<int64_t> candidates;
	for (int64_t i = 0; i < pillars.size(); i++) {
		if (!adjacent || std::abs(i - boss_pillar) == 1) candidates.push_back(i);
	}
	if (candidates.empty()) return boss_pillar;
	if (!is_nil(p)) {
		std::vector<double> mid;
		for (int64_t i = 0; i < pillars.size(); i++) mid.push_back(el(pillars[i], 0) + el(pillars[i], 2) / 2.0);
		SortArray<int64_t, PillarNearer> sorter;
		sorter.compare.mid = &mid;
		sorter.compare.px = el(p, 0);
		sorter.sort(candidates.data(), (int64_t)candidates.size());
		return rng->randf() < (double)DI(entities["boss"])["jump_near_weight"] ? candidates.front() : candidates.back();
	}
	return candidates[rng->randi_range(0, (int64_t)candidates.size() - 1)];
}

void ForestController::begin_motion(const Array &destination, double duration, const String &mode, double arc) {
	if (mode == "slam_down" || mode == "slam_up") {
		Dictionary r = entities["boss"];
		bool down = mode == "slam_down";
		double start = down ? (double)r["slam_start_px_s"] : (double)r["slam_up_start_px_s"];
		double increment = down ? (double)r["slam_step_px_s"] : (double)r["slam_up_step_px_s"];
		double distance = dist(el(boss["pos"], 0), el(boss["pos"], 1), destination[0], destination[1]);
		Array origin = arr2(AR(boss["pos"])[0], AR(boss["pos"])[1]);
		Array points;
		double cumulative = 0.0;
		double o0 = origin[0], o1 = origin[1], d0 = destination[0], d1v = destination[1];
		for (int64_t i = 0; i < 10; i++) {
			int64_t ms = maxi(1, roundi(1000.0 * distance / 10.0 / (start + increment * (double)i)));
			cumulative += (double)ms / 1000.0;
			Array pos = arr2(o0 + (d0 - o0) * (double)(i + 1) / 10.0, o1 + (d1v - o1) * (double)(i + 1) / 10.0);
			Dictionary point;
			point["pos"] = pos;
			point["dt_ms"] = ms;
			point["until"] = cumulative;
			points.push_back(point);
		}
		Dictionary m;
		m["start"] = time;
		m["origin"] = origin;
		m["destination"] = destination.duplicate();
		m["duration"] = cumulative;
		m["mode"] = mode;
		m["arc"] = 0.0;
		m["points"] = points;
		motion = m;
		action = mode;
		pose(boss, 1);
		Dictionary d;
		d["id"] = boss["id"];
		d["points"] = points;
		d["mode"] = mode;
		d["duration"] = cumulative;
		emit("motion_path", d);
		return;
	}
	Dictionary m;
	m["start"] = time;
	m["origin"] = arr2(AR(boss["pos"])[0], AR(boss["pos"])[1]);
	m["destination"] = destination.duplicate();
	m["duration"] = duration;
	m["mode"] = mode;
	m["arc"] = arc;
	motion = m;
	action = mode;
	pose(boss, 1);
}

void ForestController::ground_attack() {
	Dictionary b = boss;
	Dictionary r = entities["boss"];
	Variant p = target(b, INF);
	if (!is_nil(p)) {
		double cx, cy;
		center(b, cx, cy);
		face(b, el(p, 0) - cx);
	}
	std::vector<const char *> choices = { "lob", "jump" };
	if (count_bugs() < (int64_t)DI(entities["npc"])["bug_cap"]) choices.push_back("bugs");
	String mode = choices[rng->randi_range(0, (int64_t)choices.size() - 1)];
	if (mode == "jump") {
		int64_t index = choose_pillar(true);
		Array pl = AR(scene["pillars"])[index];
		face(b, (double)pl[0] - 64.0 - el(b["pos"], 0));
		anim(b, 8, (double)r["jump_windup_s"]);
		schedule((double)r["jump_windup_s"], "jump", d1("index", index));
		next_attack = time + (double)r["jump_windup_s"] + (double)r["jump_s"] + (double)r["ground_recovery_s"];
	} else if (mode == "bugs") {
		anim(b, 1, 1.518);
		schedule(0.528, "bugs", Dictionary());
		next_attack = time + 1.518;
	} else {
		Array slots;
		slots.push_back(2);
		slots.push_back(3);
		slots.push_back(4);
		slots.push_back(5);
		// Array.shuffle: the global generator, as the script draws it. Godot's
		// own algorithm, spelled out (core/variant/array.cpp: from the last
		// item down, swap with Math::rand() % (i + 1)), so a build without
		// Godot (whose compat Array::shuffle is std::shuffle) draws the same
		for (int64_t i = slots.size() - 1; i >= 1; i--) {
			int64_t j = (int64_t)((uint32_t)UtilityFunctions::randi() % (uint32_t)(i + 1));
			Variant tmp = slots[j];
			slots[j] = slots[i];
			slots[i] = tmp;
		}
		for (int64_t i = 0; i < slots.size(); i++) schedule((double)i * 0.69, "lob", d1("slot", slots[i]));
		next_attack = time + 4.0 * 0.69 + (double)r["ground_recovery_s"];
	}
	emit("ground_attack", d1("mode", mode));
}

void ForestController::phase_transition() {
	Dictionary b = boss;
	pending = Array();
	if (phase == 0) {
		action = "cocoon";
		until = time + (double)DI(entities["boss"])["cocoon_s"];
		motion = Variant();
		b["vid"] = "forest.goblinmotherf";
		damage = 0.0;
		timer_start = Variant();
		Dictionary values;
		values["VID"] = b["vid"];
		values["INVULNERABLE"] = true;
		values["HITPOINTS"] = (int64_t)1000;
		values["POSE"] = (int64_t)1;
		emit("props", d2("id", b["id"], "values", values));
		anim(b, 1, (double)DI(entities["boss"])["cocoon_s"]);
		emit("cocoon");
	} else if (phase == 1) {
		phase = 2;
		phase_start = time;
		timer_start = time;
		damage = 0.0;
		emit("props", d2("id", b["id"], "values", d1("HITPOINTS", (int64_t)1000)));
		begin_motion(arr2(AR(b["pos"])[0], flight_height(2)), 2.2, "rise_high", 0.0);
		emit("phase", d1("phase", (int64_t)2));
		next_slam = time + 7.0;
	} else {
		begin_death();
	}
}

double ForestController::flight_height(int64_t ph) const {
	double top = INF;
	Array pillars = scene["pillars"];
	for (int64_t i = 0; i < pillars.size(); i++) top = minf(top, el(pillars[i], 1));
	return top - 320.0 - (ph == 1 ? 96.0 : 416.0);
}

void ForestController::begin_flight() {
	Dictionary b = boss;
	phase = 1;
	phase_start = time;
	timer_start = time;
	damage = 0.0;
	Dictionary values;
	values["INVULNERABLE"] = false;
	values["HITPOINTS"] = (int64_t)1000;
	values["POSE"] = (int64_t)1;
	emit("props", d2("id", b["id"], "values", values));
	double duration = maxf(0.4, std::abs(flight_height(1) - el(b["pos"], 1)) / 91.552734375);
	begin_motion(arr2(AR(b["pos"])[0], flight_height(1)), duration, "rise_low", 0.0);
	next_bug = time + 0.99;
	next_fire = time + 2.0;
	next_turn = time + duration;
	emit("phase", d1("phase", (int64_t)1));
}

void ForestController::move_boss(double) {
	Dictionary b = boss;
	if (is_nil(motion)) return;
	Dictionary m = motion;
	double u = minf(1.0, (time - (double)m["start"]) / (double)m["duration"]);
	if (m.has("points")) {
		double elapsed = time - (double)m["start"];
		Array last = m["origin"];
		double at = 0.0;
		Array points = m["points"];
		for (int64_t i = 0; i < points.size(); i++) {
			Dictionary point = points[i];
			double point_until = point["until"];
			if (elapsed <= point_until) {
				double f = clampf((elapsed - at) / (point_until - at), 0.0, 1.0);
				double l0 = last[0], l1 = last[1];
				b["pos"] = arr2(l0 + (el(point["pos"], 0) - l0) * f, l1 + (el(point["pos"], 1) - l1) * f);
				break;
			}
			last = point["pos"];
			at = point_until;
		}
	} else {
		double o0 = el(m["origin"], 0), o1 = el(m["origin"], 1), d0 = el(m["destination"], 0), d1v = el(m["destination"], 1);
		b["pos"] = arr2(o0 + (d0 - o0) * u, o1 + (d1v - o1) * u);
		AR(b["pos"])[1] = el(b["pos"], 1) - (double)m["arc"] * 4.0 * u * (1.0 - u);
	}
	if (u < 1.0 - 1e-8) return;
	b["pos"] = arr2(AR(m["destination"])[0], AR(m["destination"])[1]);
	motion = Variant();
	String mode = m["mode"];
	if (m.has("points")) emit("motion_path_end", d1("id", b["id"]));
	if (mode == "jump") {
		action = "idle";
		pose(b, 4);
		sound(b, "gmland");
	} else if (one_of(mode, { "rise_low", "rise_high", "slam_up" })) {
		action = "flying";
		next_turn = time;
		pose(b, 1);
	} else if (mode == "slam_down") {
		sound(b, "gmland");
		emit("shake", d2("magnitude", (int64_t)3, "duration", (int64_t)300));
		emit("slam_land", d1("pillar", slam_pillar));
		begin_motion(arr2(AR(b["pos"])[0], flight_height(2)), 2.4, "slam_up", 0.0);
	} else if (mode == "death_seek") {
		action = "death_burst";
		until = time + 0.594;
		anim(b, 4, 0.594);
		emit("death_burst");
	} else if (mode == "death_fall") {
		finish_death();
	}
}

void ForestController::air_step(double dt) {
	Dictionary r = entities["boss"];
	Dictionary b = boss;
	if (time >= next_fire) {
		anim(b, 2, 1.188);
		schedule(0.792, "fire", d1("air", true));
		next_fire = time + (double)r["air_attack_s"];
	}
	if (time >= next_bug) {
		if (count_bugs() < (int64_t)DI(entities["npc"])["bug_cap"]) {
			anim(b, 3, 1.188);
			schedule(0.990, "bugs", d1("air", true));
		}
		next_bug = time + (double)r["air_attack_s"];
	}
	if (action != "flying") return;
	if (time >= next_turn) {
		Variant p = target(b, INF);
		double cx, cy;
		center(b, cx, cy);
		int64_t sign = !is_nil(p) && el(p, 0) > cx ? 1 : -1;
		direction = -direction;
		double duration = (double)r["flight_leg_s"] * rng->randf_range(0.75, 1.15);
		if (direction == sign) duration *= 1.15;
		next_turn = time + duration;
		face(b, (double)direction);
	}
	double speed = phase == 1 ? (double)r["low_speed_px_s"] : (double)r["high_speed_px_s"];
	AR(b["pos"])[0] = el(b["pos"], 0) + (double)direction * speed * dt;
	double lo = scene["left"];
	double hi = (double)scene["right"] - 320.0;
	if (el(b["pos"], 0) < lo || el(b["pos"], 0) > hi) {
		AR(b["pos"])[0] = clampf(el(b["pos"], 0), lo, hi);
		next_turn = time;
	}
	if (phase == 2 && time >= next_slam) {
		slam_pillar = choose_pillar(false);
		Array pl = AR(scene["pillars"])[slam_pillar];
		begin_motion(arr2((double)pl[0] - 64.0, (double)pl[1] - 320.0), 1.45, "slam_down", 0.0);
		next_slam = time + (double)r["slam_period_s"];
		emit("slam_begin", d1("pillar", slam_pillar));
	}
}

void ForestController::begin_death() {
	pending = Array();
	state = "dying";
	Dictionary values;
	values["INVULNERABLE"] = true;
	values["DAMAGE"] = (int64_t)0;
	values["HITBOXDAMAGE"] = (int64_t)0;
	emit("props", d2("id", boss["id"], "values", values));
	Array values_list = actors.values();
	for (int64_t i = 0; i < values_list.size(); i++) {
		Dictionary a = values_list[i];
		if (a["kind"] != Variant("platform")) remove(a, "INTERNAL");
	}
	emit("death_begin", d1("phase", phase));
	if (kind == "mid") {
		emit("boss_destroy", d2("id", boss["id"], "reason", String("INTERNAL")));
		death_at = time + 0.924;
		action = "mid_death";
	} else {
		int64_t index = choose_pillar(false);
		Array pl = AR(scene["pillars"])[index];
		death_landing = arr2((double)pl[0] - 64.0, (double)pl[1] - 320.0);
		begin_motion(arr2((double)pl[0] - 64.0, (double)pl[1] - 416.0), 1.2, "death_seek", 0.0);
	}
}

void ForestController::finish_death() {
	emit("boss_destroy", d2("id", boss["id"], "reason", String("BLOCKED")));
	new_actor("corpse", "forest.bosscorpse", death_landing, arr2(0.0, 0.0), INF, d1("owner", (int64_t)0));
	death_at = time + 0.858;
	action = "death_wait";
}

void ForestController::dispatch(const Dictionary &e) {
	String k = e["kind"];
	if (k == "mid_emit") {
		mid_emit(e);
	} else if (k == "bugs") {
		bugs((bool)e.get("air", false));
	} else if (k == "lob") {
		anim(boss, e["slot"], 0.660);
		schedule(0.132, "fire", d2("air", false, "slot", e["slot"]));
	} else if (k == "fire") {
		fire((bool)e.get("air", false));
	} else if (k == "jump") {
		int64_t previous = boss_pillar;
		boss_pillar = e["index"];
		Array pl = AR(scene["pillars"])[boss_pillar];
		begin_motion(arr2((double)pl[0] - 64.0, (double)pl[1] - 320.0), (double)DI(entities["boss"])["jump_s"], "jump", 192.0);
		sound(boss, "gmjump");
		emit("jump", d2("source", previous, "destination", boss_pillar));
	}
}

void ForestController::impact(Dictionary a) {
	if (!actors.has(a["id"])) return;
	double cx, cy;
	center(a, cx, cy);
	String k = a["kind"];
	Dictionary r = entities["projectile"];
	remove(a, "BLOCKED");
	if (k == "seed") {
		new_actor("fx", "forest.gmseedx", arr2(cx - 32.0, cy - 32.0), arr2(0.0, 0.0), 0.25, Dictionary());
		double base = rng->randf() * TAU;
		for (int64_t i = 0; i < 5; i++) {
			double angle = base + (double)i * TAU / 5.0;
			double sp = r["part_speed_px_s"];
			new_actor("part", "forest.gmseedpart", arr2(cx - 10.0, cy - 10.0), arr2(gcos(angle) * sp, gsin(angle) * sp),
					(double)r["part_life_s"], Dictionary());
		}
		emit("seed_split", d2("id", a["id"], "parts", (int64_t)5));
	} else if (k == "groundseed") {
		Dictionary f;
		const int64_t signs[2] = { -1, 1 };
		for (int64_t sign : signs) {
			f = new_actor("flame", "forest.lpflame", arr2(cx - 16.0, cy - 32.0),
					arr2((double)sign * (double)r["ground_fire_speed_px_s"], -60.0), (double)r["ground_fire_life_s"],
					d1("gravity", 350.0));
			face(f, (double)sign);
		}
		sound(f, "lpseedsplit");
		emit("ground_split", d1("id", a["id"]));
	} else if (k == "fireball" || k == "firebomb") {
		Dictionary fx = new_actor("fx", "forest.firebombx", arr2(cx - 48.0, cy - 48.0), arr2(0.0, 0.0), (double)r["explosion_s"],
				Dictionary());
		sound(fx, "firex");
		emit("fire_explosion", d1("id", a["id"]));
	}
}

void ForestController::ground(Dictionary a, double dt) {
	// the walk, fall and landing as the script has them with the library
	bool landed_before = kernel->forest_ground(a, dt, solids, platform_boxes, actors);
	resolve_embedded(a);
	if (a["kind"] == Variant("frog") && (bool)a["grounded"] && !landed_before) {
		a["next_jump"] = time + (double)DI(entities["npc"])["frog_rest_s"];
		pose(a, 1);
	}
}

namespace {
// Controller._overlaps
inline bool overlaps(double p0, double p1, double w, double h, const Array &box) {
	double b0 = box[0], b1 = box[1], b2 = box[2], b3 = box[3];
	return p0 + w > b0 + 0.05 && p0 < b0 + b2 - 0.05 && p1 + h > b1 + 0.05 && p1 < b1 + b3 - 0.05;
}
} // namespace

void ForestController::resolve_embedded(Dictionary a) {
	double x = el(a["pos"], 0);
	double y = el(a["pos"], 1);
	double w = el(a["size"], 0);
	double h = el(a["size"], 1);
	bool hit = kernel->forest_embedded(a["pos"], w, h, solids);
	if (!hit) return;
	std::vector<std::pair<double, double>> candidates;
	for (int64_t i = 0; i < solids.size(); i++) {
		Array s = solids[i];
		double s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3];
		if (x + w > s0 && x < s0 + s2) {
			candidates.push_back({ x, s1 - h });
			candidates.push_back({ x, s1 + s3 });
		}
		if (y + h > s1 && y < s1 + s3) {
			candidates.push_back({ s0 - w, y });
			candidates.push_back({ s0 + s2, y });
		}
	}
	bool found = false;
	std::pair<double, double> best;
	double bd = INF;
	double left = scene["left"];
	double right = scene["right"];
	for (const auto &c : candidates) {
		if (c.first < left || c.first > right - w) continue;
		bool bad = false;
		for (int64_t i = 0; i < solids.size(); i++) {
			if (overlaps(c.first, c.second, w, h, solids[i])) {
				bad = true;
				break;
			}
		}
		if (bad) continue;
		double d = dist(c.first, c.second, x, y);
		if (d < bd) {
			bd = d;
			best = c;
			found = true;
		}
	}
	if (!found) return;
	a["pos"] = arr2(best.first, best.second);
	if (best.second != y) {
		AR(a["vel"])[1] = 0.0;
		a["grounded"] = best.second < y;
	}
	if (best.first != x) AR(a["vel"])[0] = 0.0;
}

void ForestController::actors_step(double dt) {
	Array values = actors.values();
	for (int64_t i = 0; i < values.size(); i++) {
		Dictionary a = values[i];
		if (!actors.has(a["id"])) continue;
		String k = a["kind"];
		if (time >= (double)a["expiry"]) {
			if (k == "seed") {
				impact(a);
			} else {
				remove(a, "LIFETIME");
			}
			continue;
		}
		if (k == "frog" || k == "bug") {
			Dictionary r = entities["npc"];
			Variant p = target(a, (double)r["acquire_px"]);
			if ((bool)a["grounded"]) {
				AR(a["vel"])[0] = 0.0;
				if (!is_nil(p)) {
					double cx, cy;
					center(a, cx, cy);
					int64_t sign = el(p, 0) > cx ? 1 : -1;
					face(a, (double)sign);
					if (k == "frog" && time >= (double)a["next_jump"]) {
						a["vel"] = arr2((double)sign * (double)r["speed_px_s"], -(double)r["frog_jump_px_s"]);
						pose(a, 3);
						sound(a, "jumperjump");
					} else if (k == "bug") {
						AR(a["vel"])[0] = (double)sign * (double)r["speed_px_s"];
					}
				} else if (k == "bug") {
					AR(a["vel"])[0] = (double)(int64_t)a["patrol_sign"] * (double)r["speed_px_s"];
					face(a, (double)a["patrol_sign"]);
				}
			} else if (k == "bug" || is_nil(p)) {
				AR(a["vel"])[0] = 0.0;
			}
			double old_x = el(a["pos"], 0);
			double intended = el(a["vel"], 0);
			ground(a, dt);
			if (k == "bug" && (bool)a["grounded"] && is_nil(p) && std::abs(intended) > 0.0 &&
					std::abs(el(a["pos"], 0) - old_x) < std::abs(intended * dt) * 0.1) {
				a["patrol_sign"] = -(int64_t)a["patrol_sign"];
			}
		} else if (k == "flame") {
			ground(a, dt);
		} else if (k == "tail") {
			Variant of = actors.get(a["follow"], Variant());
			if (is_nil(of)) {
				remove(a, "INTERNAL");
				continue;
			}
			double t0, t1, c0, c1;
			center(of, t0, t1);
			center(a, c0, c1);
			double d = dist(c0, c1, t0, t1);
			if (d > 20.0) {
				a["pos"] = arr2(el(a["pos"], 0) + (t0 - c0) * (d - 20.0) / d, el(a["pos"], 1) + (t1 - c1) * (d - 20.0) / d);
			}
		} else if (one_of(k, { "seed", "groundseed", "part", "fireball", "firebomb" })) {
			Array vel = a["vel"];
			vel[1] = (double)vel[1] + (double)a["gravity"] * dt;
			if (a.has("max_fall")) vel[1] = minf((double)a["max_fall"], (double)vel[1]);
			Array end = arr2(el(a["pos"], 0) + (double)vel[0] * dt, el(a["pos"], 1) + (double)vel[1] * dt);
			double u = kernel->forest_sweep(a["pos"], end, a["size"], tick_boxes);
			if (u >= 0.0) {
				double f = maxf(0.0, u - 0.001);
				double p0 = el(a["pos"], 0), p1 = el(a["pos"], 1);
				a["pos"] = arr2(p0 + ((double)end[0] - p0) * f, p1 + ((double)end[1] - p1) * f);
				impact(a);
			} else {
				a["pos"] = end;
			}
		}
		if (actors.has(a["id"]) && el(a["pos"], 1) > (double)scene["floor"] + 512.0) remove(a, "LIFETIME");
	}
}

void ForestController::tick(double dt) {
	time += dt;
	platforms_step();
	if (kind == "mid") tick_boxes = solids;
	if (state == "dormant" && !is_nil(target(boss, (double)DI(entities["boss"])["acquire_px"]))) activate();
	move_boss(dt);
	if (state == "fighting") {
		if (kind == "mid") {
			if (ready()) {
				begin_death();
			} else if (time >= next_attack) {
				mid_attack();
			}
		} else if (action == "cocoon") {
			if (time >= until) begin_flight();
		} else if (ready() && !one_of(action, { "jump", "slam_down", "slam_up" })) {
			phase_transition();
		} else if (phase == 0) {
			if (time >= next_attack && is_nil(motion)) ground_attack();
		} else {
			air_step(dt);
		}
	}
	if (state == "dying") {
		if (action == "death_burst" && time >= until) begin_motion(death_landing, 0.55, "death_fall", 0.0);
		if (!is_nil(death_at) && time >= (double)death_at) {
			state = "done";
			emit("victory");
		}
	}
	std::vector<Due> ready_list;
	Array keep;
	for (int64_t i = 0; i < pending.size(); i++) {
		Dictionary e = pending[i];
		double at = e["at"];
		if (at <= time + 1e-9) ready_list.push_back({ e, at });
		if (at > time + 1e-9) keep.push_back(e);
	}
	pending = keep;
	if (!ready_list.empty()) {
		SortArray<Due, DueBefore> sorter;
		sorter.sort(ready_list.data(), (int64_t)ready_list.size());
	}
	for (const Due &d : ready_list) {
		if (state == "fighting" && action != "cocoon") dispatch(d.e);
	}
	actors_step(dt);
	if (time >= next_wire) {
		next_wire = time + 0.05;
		bool path_motion = !is_nil(motion) && DI(motion).has("points");
		if ((!(state == "dying" || state == "done") || action == "death_seek" || action == "death_fall") && !path_motion) {
			emit("move", d2("id", boss["id"], "pos", arr2(AR(boss["pos"])[0], AR(boss["pos"])[1])));
		}
		Array values = actors.values();
		for (int64_t i = 0; i < values.size(); i++) {
			Dictionary a = values[i];
			String k = a["kind"];
			if (!one_of(k, { "fx", "corpse", "platform" })) {
				emit("move", d2("id", a["id"], "pos", arr2(AR(a["pos"])[0], AR(a["pos"])[1])));
			}
		}
	}
}

Array ForestController::step(double dt) {
	if (state == "waiting") return drain();
	while (dt > 1e-9) {
		double chunk = minf(dt, 1.0 / 120.0);
		tick(chunk);
		dt -= chunk;
	}
	return drain();
}

Dictionary ForestController::status() const {
	Dictionary out;
	out["state"] = state;
	out["phase"] = phase;
	out["action"] = action;
	out["time"] = time;
	out["damage"] = damage;
	out["bugs"] = count_bugs();
	out["actors"] = actors.size();
	out["kills"] = kills;
	out["boss_pillar"] = boss_pillar;
	return out;
}

Dictionary ForestController::internals() const {
	Dictionary out;
	out["time"] = time;
	out["state"] = state;
	out["phase"] = phase;
	out["players"] = players;
	out["actors"] = actors;
	out["next_id"] = next_id;
	out["next_wire"] = next_wire;
	out["retired"] = retired;
	out["pending"] = pending;
	out["damage"] = damage;
	out["timer_start"] = timer_start;
	out["phase_start"] = phase_start;
	out["next_attack"] = next_attack;
	out["action"] = action;
	out["motion"] = motion;
	out["next_slam"] = next_slam;
	out["next_turn"] = next_turn;
	out["direction"] = direction;
	out["next_bug"] = next_bug;
	out["next_fire"] = next_fire;
	out["death_at"] = death_at;
	out["kills"] = kills;
	out["boss_pillar"] = boss_pillar;
	out["platform_next"] = platform_next;
	out["platform_boxes"] = platform_boxes;
	out["boss"] = boss;
	out["until"] = until;
	out["slam_pillar"] = slam_pillar;
	out["death_landing"] = death_landing;
	return out;
}
