// ScBonesawMission.Controller (game/scripts/missions/sc_bonesaw.gd) in native
// code: lane MB module MB2. See mb_sc_bonesaw.h. Each function follows the
// script's of the same name, statement for statement (r4's units: client px
// and seconds); in-place writes stay in place and new arrays stay new, so the
// events share what the script's share.

#include "mb_sc_bonesaw.h"

#include "gds_rules.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

namespace {

inline double F(const Variant &v) { return double(v); }
inline bool truthy(const Variant &v) { return v.booleanize(); }
inline bool is_null(const Variant &v) { return v.get_type() == Variant::NIL; }
inline bool text_is(const Variant &v, const char *s) { return v.get_type() == Variant::STRING && String(v) == s; }
inline int64_t roundi(double v) { return int64_t(std::round(v)); }

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> list) {
	Dictionary d;
	for (const auto &p : list) {
		d[p.first] = p.second;
	}
	return d;
}

} // namespace

ScBonesawController::ScBonesawController() {
	rng.instantiate();
	state = "waiting";
	next_id = 2000;
}

double ScBonesawController::ray_box(const Array &origin, const Array &direction, const Array &rect) {
	double lo = 0.0;
	double hi = mb::INF;
	for (int64_t j = 0; j < 2; j++) {
		const double p = origin[j];
		const double d = direction[j];
		const double a = rect[j];
		const double size = rect[j + 2];
		if (std::fabs(d) < 1e-10) {
			if (p < a || p > a + size) {
				return -1.0;
			}
		} else {
			const double nearv = (a - p) / d;
			const double farv = (a + size - p) / d;
			lo = mb::maxf(lo, mb::minf(nearv, farv));
			hi = mb::minf(hi, mb::maxf(nearv, farv));
			if (hi < lo) {
				return -1.0;
			}
		}
	}
	return hi >= 0.0 ? lo : -1.0;
}

void ScBonesawController::setup(const Dictionary &p_scene, const Dictionary &p_entities, const Dictionary &p_templates, const Array &p_solids,
		int64_t p_seed, const Callable &p_players_script) {
	scene = p_scene;
	e = p_entities;
	templates = p_templates;
	solids = p_solids;
	players_script = p_players_script;
	rng->set_seed(p_seed);
	const Array boss_ids = scene["boss_ids"];
	for (int64_t n = 0; n < boss_ids.size(); n++) {
		const Variant oid = boss_ids[n];
		const Dictionary p = templates[String(Variant(oid).stringify())];
		Dictionary b;
		b["id"] = int64_t(oid);
		b["x"] = F(p["xmp"]) / 256.0;
		b["y"] = F(p["ymp"]) / 256.0;
		b["damage"] = 0.0;
		b["timer_start"] = Variant();
		b["action"] = "rest";
		b["until"] = 0.0;
		b["move_start"] = 0.0;
		b["move_from"] = 448.0;
		b["move_to"] = -32.0;
		b["dead"] = false;
		b["next_saw"] = 0.0;
		b["saw_release"] = Variant();
		b["saws"] = (int64_t)0;
		b["travel"] = 1.0;
		bosses[int64_t(oid)] = b;
	}
	const Array turret_ids = scene["turret_ids"];
	for (int64_t n = 0; n < turret_ids.size(); n++) {
		const Variant oid = turret_ids[n];
		const Dictionary p = templates[String(Variant(oid).stringify())];
		const Dictionary move = p["move"];
		const Dictionary rel = move["to"];
		Dictionary t;
		t["id"] = int64_t(oid);
		t["owner"] = int64_t(Dictionary(move["relativeto"])["objid"]);
		t["offset"] = mb::pair(F(rel["xmp"]) / 256.0, F(rel["ymp"]) / 256.0);
		t["normal"] = F(p["facing"]);
		t["angle"] = F(p["facing"]);
		t["next"] = 0.0;
		t["attack"] = Variant();
		t["target"] = Variant();
		turrets[int64_t(oid)] = t;
	}
}

void ScBonesawController::_emit(const char *kind, const Dictionary &data) {
	Dictionary ev;
	ev["kind"] = kind;
	ev["at"] = time;
	ev.merge(data, true);
	events.push_back(ev);
}

void ScBonesawController::emit(const String &kind, const Dictionary &data) {
	Dictionary ev;
	ev["kind"] = kind;
	ev["at"] = time;
	ev.merge(data, true);
	events.push_back(ev);
}

Array ScBonesawController::drain() {
	Array out = events;
	events = Array();
	return out;
}

void ScBonesawController::start() {
	if (state != "waiting") {
		return;
	}
	state = "fighting";
	const Array bs = bosses.values();
	for (int64_t n = 0; n < bs.size(); n++) {
		Dictionary b = bs[n];
		b["until"] = time + rng->randf_range(4.0, 6.0);
		b["next_saw"] = time + rng->randf_range(0.3, 2.0);
	}
	const Array ts = turrets.values();
	for (int64_t n = 0; n < ts.size(); n++) {
		Dictionary t = ts[n];
		t["next"] = time + rng->randf_range(0.5, 4.0);
	}
}

void ScBonesawController::set_players(const Dictionary &all) {
	const Array keys = all.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Variant pv = all[keys[n]];
		if (!gds::is_dict(pv)) {
			players_script.call(this, all);
			return;
		}
		const Dictionary pl = pv;
		const Variant alive = pl.get("alive", true);
		if (!gds::bool_ok(alive)) {
			players_script.call(this, all);
			return;
		}
		if (bool(alive)) {
			const Variant c = pl.get("center", Variant());
			if (!pl.has("center") || !gds::is_array(c) || Array(c).size() < 2 || !gds::num_ok(Array(c)[0]) || !gds::num_ok(Array(c)[1])) {
				players_script.call(this, all);
				return;
			}
		}
	}
	players = Dictionary();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Dictionary pl = all[keys[n]];
		if (bool(pl.get("alive", true))) {
			const Array c = pl["center"];
			players[keys[n]] = mb::pair(gds::as_float(c[0]) / 256.0, gds::as_float(c[1]) / 256.0);
		}
	}
}

Array ScBonesawController::add_damage(double value, int64_t objid) {
	const Variant bv = bosses.get(objid, Variant());
	if (is_null(bv)) {
		return Array();
	}
	Dictionary b = bv;
	if (truthy(b["dead"]) || text_is(b["action"], "dying") || state != "fighting" || !std::isfinite(value) || value <= 0.0) {
		return Array();
	}
	const Dictionary r = e["boss"];
	b["damage"] = mb::minf(F(r["required_damage"]), F(b["damage"]) + value);
	if (is_null(b["timer_start"]) && F(b["damage"]) >= F(r["timer_damage"])) {
		b["timer_start"] = time;
	}
	return drain();
}

Array ScBonesawController::turret_center(const Dictionary &t) const {
	const Dictionary b = bosses[t["owner"]];
	const Array offset = t["offset"];
	return mb::pair(F(b["x"]) + F(offset[0]) + 32.0, F(b["y"]) + F(offset[1]) + 32.0);
}

Variant ScBonesawController::target(const Dictionary &t) const {
	const Array origin = turret_center(t);
	const double ox = origin[0], oy = origin[1];
	const Dictionary r = e["turret"];
	Variant best;
	const int64_t owner = t["owner"];
	const Array keys = players.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Array pl = players[keys[n]];
		const double x = pl[0];
		const double y = pl[1];
		if (owner == 28 && x > F(Dictionary(bosses[29])["x"]) + 256.0) {
			continue;
		}
		if (owner == 29 && x < F(Dictionary(bosses[28])["x"])) {
			continue;
		}
		const double dx = x - ox;
		const double dy = y - oy;
		const double distance = std::sqrt(dx * dx + dy * dy);
		const double angle = Math::fposmod(Math::rad_to_deg(std::atan2(dy, dx)), 360.0);
		if (distance > F(r["range_px"]) ||
				std::fabs(Math::fposmod(angle - F(t["normal"]) + 180.0, 360.0) - 180.0) > F(r["arc_deg"]) / 2.0) {
			continue;
		}
		const Array direction = distance > 0.0 ? mb::pair(dx / distance, dy / distance) : mb::pair(1.0, 0.0);
		bool blocked = false;
		const Array bs = bosses.values();
		for (int64_t m = 0; m < bs.size(); m++) {
			const Dictionary b = bs[m];
			if (truthy(b["dead"])) {
				continue;
			}
			Array box;
			box.push_back(b["x"]);
			box.push_back(b["y"]);
			box.push_back(256.0);
			box.push_back(256.0);
			const double hit = ray_box(origin, direction, box);
			if (hit >= 0.0 && hit < distance) {
				blocked = true;
				break;
			}
		}
		if (blocked) {
			continue;
		}
		if (is_null(best) || distance < F(Array(best)[0])) {
			Array bb;
			bb.push_back(distance);
			bb.push_back(keys[n]);
			bb.push_back(angle);
			best = bb;
		}
	}
	return best;
}

Dictionary ScBonesawController::new_actor(const String &vid, const Array &pos, int64_t owner, const Dictionary &fields) {
	const int64_t oid = next_id;
	next_id += 1;
	Dictionary a;
	a["id"] = oid;
	a["vid"] = vid;
	a["pos"] = pos.duplicate();
	a["owner"] = owner;
	a["born"] = time;
	a["kind"] = "effect";
	a["until"] = mb::INF;
	a.merge(fields, true);
	actors[oid] = a;
	_emit("create", kv({ { "actor", a.duplicate() } }));
	return a;
}

void ScBonesawController::remove(int64_t oid, const String &reason) {
	if (actors.has(oid)) {
		actors.erase(oid);
		_emit("remove", kv({ { "id", oid }, { "reason", reason } }));
	}
}

Array ScBonesawController::native_destroy(int64_t objid, int64_t reason) {
	const Variant av = actors.get(objid, Variant());
	if (!is_null(av) && text_is(Dictionary(av)["kind"], "spirit") && reason >= 3 && reason <= 6) {
		remove(objid, reason == 3 ? "SHIELD" : "BLOCKED");
	}
	return drain();
}

Array ScBonesawController::beam_end(const Dictionary &t, double angle) const {
	const Array origin = turret_center(t);
	const Array direction = mb::pair(mb::cos(Math::deg_to_rad(angle)), mb::sin(Math::deg_to_rad(angle)));
	Array boxes = solids.duplicate();
	const Array bs = bosses.values();
	for (int64_t n = 0; n < bs.size(); n++) {
		const Dictionary b = bs[n];
		if (!truthy(b["dead"])) {
			Array box;
			box.push_back(b["x"]);
			box.push_back(b["y"]);
			box.push_back(256.0);
			box.push_back(256.0);
			boxes.push_back(box);
		}
	}
	double length = 2400.0;
	for (int64_t n = 0; n < boxes.size(); n++) {
		const double d = ray_box(origin, direction, boxes[n]);
		if (d > 1e-6) {
			length = mb::minf(length, d);
		}
	}
	Array out;
	out.push_back(origin);
	out.push_back(direction);
	out.push_back(length);
	return out;
}

void ScBonesawController::begin_laser(Dictionary t) {
	const Dictionary r = e["turret"];
	const Array be = beam_end(t, F(t["angle"]));
	const Array origin = be[0];
	const Array direction = be[1];
	const double length = be[2];
	const double o0 = origin[0], o1 = origin[1], d0 = direction[0], d1 = direction[1];
	Dictionary attack;
	attack["kind"] = "laser";
	attack["release"] = time + F(r["warning_s"]);
	attack["end"] = time + F(r["warning_s"]) + F(r["active_s"]);
	attack["angle"] = t["angle"];
	attack["length"] = length;
	attack["active"] = false;
	attack["ids"] = Array();
	t["attack"] = attack;
	Array ids = attack["ids"];
	const int64_t owner = int64_t(t["owner"]);
	int64_t d = 32;
	while (d < mb::maxi(33, int64_t(length))) {
		Dictionary f;
		f["facing"] = roundi(F(t["angle"]));
		f["attach"] = t["id"];
		f["relative"] = mb::pair(d0 * double(d), d1 * double(d));
		Dictionary a = new_actor("sc.aim", mb::pair(o0 + d0 * double(d) - 32.0, o1 + d1 * double(d) - 32.0), owner, f);
		a["until"] = attack["end"];
		a["kind"] = "beam";
		ids.push_back(a["id"]);
		_emit("anim", kv({ { "id", a["id"] }, { "anim", (int64_t)1 }, { "duration", 0.264 } }));
		d += 32;
	}
	Dictionary f;
	f["facing"] = roundi(F(t["angle"]));
	f["attach"] = t["id"];
	f["relative"] = mb::pair(d0 * length, d1 * length);
	Dictionary a2 = new_actor("sc.aimend", mb::pair(o0 + d0 * length - 32.0, o1 + d1 * length - 32.0), owner, f);
	a2["until"] = attack["end"];
	a2["kind"] = "beam";
	ids.push_back(a2["id"]);
	_emit("sound", kv({ { "id", t["id"] }, { "name", "sc.cturret2" } }));
}

void ScBonesawController::fire_laser(Dictionary t) {
	Dictionary attack = t["attack"];
	attack["active"] = true;
	const Array be = beam_end(t, F(attack["angle"]));
	const Array origin = be[0];
	const Array direction = be[1];
	const double length = mb::minf(F(be[2]), F(attack["length"]));
	const double o0 = origin[0], o1 = origin[1], d0 = direction[0], d1 = direction[1];
	Array ids = attack["ids"];
	const int64_t owner = int64_t(t["owner"]);
	int64_t d = 32;
	while (d < mb::maxi(33, int64_t(length))) {
		Dictionary props;
		props["wmp"] = (int64_t)4096;
		props["hmp"] = (int64_t)4096;
		props["damage"] = (int64_t)35;
		props["draw"] = false;
		props["ownertype"] = (int64_t)2;
		props["lifetime"] = roundi((F(attack["end"]) - time) * 1000.0);
		Dictionary f;
		f["attach"] = t["id"];
		f["relative"] = mb::pair(d0 * double(d), d1 * double(d));
		f["properties"] = props;
		Dictionary a = new_actor("", mb::pair(o0 + d0 * double(d) - 8.0, o1 + d1 * double(d) - 8.0), owner, f);
		a["until"] = attack["end"];
		a["kind"] = "beam";
		ids.push_back(a["id"]);
		d += 32;
	}
}

void ScBonesawController::cancel_attack(Dictionary t) {
	if (!is_null(t["attack"])) {
		const Array ids = Dictionary(t["attack"]).get("ids", Array());
		for (int64_t n = 0; n < ids.size(); n++) {
			remove(int64_t(ids[n]), "INTERNAL");
		}
	}
	t["attack"] = Variant();
}

void ScBonesawController::begin_death(Dictionary b) {
	b["action"] = "dying";
	b["until"] = time + F(Dictionary(e["boss"])["death_s"]);
	b["saw_release"] = Variant();
	_emit("boss_dying", kv({ { "id", b["id"] } }));
	_emit("anim", kv({ { "id", b["id"] }, { "anim", (int64_t)1 }, { "duration", 0.528 } }));
	const Array ts = turrets.values();
	for (int64_t n = 0; n < ts.size(); n++) {
		Dictionary t = ts[n];
		if (t["owner"] == b["id"]) {
			cancel_attack(t);
			_emit("retire_turret", kv({ { "id", t["id"] } }));
		}
	}
	for (int n = 0; n < 12; n++) {
		const double x = F(b["x"]) + rng->randf_range(-40.0, 200.0);
		const double y = F(b["y"]) + rng->randf_range(-40.0, 200.0);
		Dictionary a = new_actor("sc.xfx", mb::pair(x, y), int64_t(b["id"]), Dictionary());
		a["until"] = time + 1.2;
	}
}

void ScBonesawController::_boss_step(Dictionary b) {
	const Dictionary r = e["boss"];
	const Dictionary s = e["saw"];
	if (truthy(b["dead"])) {
		return;
	}
	if (text_is(b["action"], "dying")) {
		if (time + 1e-8 >= F(b["until"])) {
			b["dead"] = true;
			_emit("boss_dead", kv({ { "id", b["id"] } }));
		}
		return;
	}
	if (!is_null(b["timer_start"]) && F(b["damage"]) >= F(r["required_damage"]) && time - F(b["timer_start"]) + 1e-8 >= F(r["min_s"])) {
		begin_death(b);
		return;
	}
	if (text_is(b["action"], "move")) {
		const double f = mb::minf(1.0, (time - F(b["move_start"])) / F(b["travel"]));
		b["y"] = F(b["move_from"]) + (F(b["move_to"]) - F(b["move_from"])) * f;
		if (f >= 1.0) {
			b["action"] = "rest";
			b["until"] = time + rng->randf_range(F(r["dwell_min_s"]), F(r["dwell_max_s"]));
		}
	}
	if (!is_null(b["saw_release"]) && time + 1e-8 >= F(b["saw_release"])) {
		b["saw_release"] = Variant();
		b["saws"] = int64_t(b["saws"]) + 1;
		const int64_t direction = int64_t(b["id"]) == 28 ? -1 : 1;
		Dictionary f;
		f["direction"] = direction;
		f["edge"] = "launch";
		f["facing"] = (int64_t)0;
		f["pose"] = (int64_t)2;
		Dictionary a = new_actor("sc.saw", mb::pair(F(b["x"]) + (direction < 0 ? 131.0 : 29.0), F(b["y"]) + 115.0), int64_t(b["id"]), f);
		a["kind"] = "saw";
		_emit("sound", kv({ { "id", a["id"] }, { "name", "sc.saw" } }));
	}
	if (text_is(b["action"], "rest")) {
		const int64_t cap = int64_t(F(b["damage"]) >= F(r["fast_damage"]) ? s["cap"] : s["early_cap"]);
		if (time >= F(b["next_saw"]) && is_null(b["saw_release"]) && int64_t(b["saws"]) < cap && F(b["until"]) - time > F(s["windup_s"])) {
			b["next_saw"] = time + F(s["cooldown_s"]);
			if (rng->randf() < F(s["stationary_chance"])) {
				b["saw_release"] = time + F(s["windup_s"]);
				_emit("anim", kv({ { "id", b["id"] }, { "anim", (int64_t)3 }, { "duration", 0.594 } }));
			}
		}
		if (time + 1e-8 >= F(b["until"]) && is_null(b["saw_release"])) {
			b["action"] = "move";
			b["move_start"] = time;
			b["move_from"] = b["y"];
			b["move_to"] = F(b["y"]) > 200.0 ? F(r["top_y"]) : F(r["bottom_y"]);
			b["travel"] = F(b["damage"]) >= F(r["fast_damage"]) ? F(r["fast_travel_s"]) : F(r["travel_s"]);
			_emit("body_move", kv({ { "id", b["id"] }, { "x", b["x"] }, { "y", b["move_to"] }, { "duration", b["travel"] } }));
		}
	}
}

void ScBonesawController::_turret_step(Dictionary t, double dt) {
	const Dictionary b = bosses[t["owner"]];
	if (truthy(b["dead"]) || text_is(b["action"], "dying")) {
		return;
	}
	const Dictionary r = e["turret"];
	const Variant attack_v = t["attack"];
	if (!is_null(attack_v)) {
		Dictionary attack = attack_v;
		if (time + 1e-8 >= F(attack["release"]) && !truthy(attack.get("active", false))) {
			if (text_is(attack["kind"], "laser")) {
				fire_laser(t);
			} else {
				attack["active"] = true;
				const double angle = attack["angle"];
				const Array origin = turret_center(t);
				const double d0 = mb::cos(Math::deg_to_rad(angle)), d1 = mb::sin(Math::deg_to_rad(angle));
				const double speed = F(r["spirit_speed_px_s"]);
				Dictionary f;
				f["facing"] = roundi(angle);
				f["pose"] = (int64_t)3;
				f["velocity"] = mb::pair(d0 * speed, d1 * speed);
				Dictionary a = new_actor("sc.spirit", mb::pair(F(origin[0]) + d0 * 54.0 - 16.0, F(origin[1]) + d1 * 54.0 - 16.0), int64_t(t["owner"]),
						f);
				a["kind"] = "spirit";
				a["until"] = time + F(r["spirit_life_s"]);
				_emit("sound", kv({ { "id", a["id"] }, { "name", "sc.tbullet" } }));
			}
		}
		if (time + 1e-8 >= F(attack["end"])) {
			cancel_attack(t);
		}
		return;
	}
	const Variant tgt = target(t);
	if (!is_null(tgt)) {
		const Array tg = tgt;
		t["target"] = tg[1];
		const double angle2 = tg[2];
		const double delta = Math::fposmod(angle2 - F(t["angle"]) + 180.0, 360.0) - 180.0;
		const double turn = F(r["turn_deg_s"]) * dt;
		t["angle"] = Math::fposmod(F(t["angle"]) + mb::maxf(-turn, mb::minf(turn, delta)), 360.0);
		if (time >= F(t["next"]) && std::fabs(delta) < 8.0) {
			t["next"] = time + rng->randf_range(F(r["cooldown_min_s"]), F(r["cooldown_max_s"]));
			if (rng->randf() < F(r["laser_chance"])) {
				begin_laser(t);
			} else {
				Dictionary attack;
				attack["kind"] = "spirit";
				attack["release"] = time + F(r["spirit_windup_s"]);
				attack["end"] = time + 0.66;
				attack["angle"] = t["angle"];
				attack["active"] = false;
				t["attack"] = attack;
				_emit("sound", kv({ { "id", t["id"] }, { "name", "sc.cturret1" } }));
				_emit("anim", kv({ { "id", t["id"] }, { "anim", (int64_t)0 }, { "duration", 0.66 } }));
			}
		}
	}
}

void ScBonesawController::_saw_step(Dictionary a, double dt) {
	const Array pos = a["pos"];
	double x = pos[0];
	double y = pos[1];
	const double speed = F(Dictionary(e["saw"])["speed_px_s"]);
	const double left = F(scene["left"]);
	const double right = F(scene["right"]) - 96.0;
	const double top = F(scene["top"]);
	const double bottom = F(scene["bottom"]) - 96.0;
	double budget = speed * dt;
	while (budget > 1e-9) {
		const String edge = a["edge"];
		double t0, t1;
		const char *after;
		if (edge == "launch") {
			const bool neg = int64_t(a["direction"]) < 0;
			t0 = neg ? left : right;
			t1 = y;
			after = neg ? "left" : "right";
		} else if (edge == "left") {
			t0 = left;
			t1 = top;
			after = "top";
		} else if (edge == "top") {
			t0 = right;
			t1 = top;
			after = "right";
		} else if (edge == "right") {
			t0 = right;
			t1 = bottom;
			after = "bottom";
		} else {
			t0 = left;
			t1 = bottom;
			after = "left";
		}
		// Vector2(...).length(): real_t (float) components
		const float vx = float(t0 - x), vy = float(t1 - y);
		const double dist = double(std::sqrt(vx * vx + vy * vy));
		if (dist <= budget + 1e-9) {
			x = t0;
			y = t1;
			budget -= dist;
			a["edge"] = after;
			const bool side = String(after) == "left" || String(after) == "right";
			Dictionary values;
			values["POSE"] = (int64_t)(side ? 3 : 2);
			_emit("props", kv({ { "id", a["id"] }, { "values", values } }));
		} else {
			x += (t0 - x) * budget / dist;
			y += (t1 - y) * budget / dist;
			budget = 0.0;
		}
	}
	a["pos"] = mb::pair(x, y);
}

void ScBonesawController::_step(double dt) {
	time += dt;
	if (state == "waiting") {
		return;
	}
	{
		const Array bs = bosses.values();
		for (int64_t n = 0; n < bs.size(); n++) {
			_boss_step(bs[n]);
		}
	}
	if (state != "done") {
		bool all_dead = true;
		const Array bs = bosses.values();
		for (int64_t n = 0; n < bs.size(); n++) {
			if (!truthy(Dictionary(bs[n])["dead"])) {
				all_dead = false;
			}
		}
		if (all_dead) {
			state = "done";
			const Array keys = actors.keys();
			for (int64_t n = 0; n < keys.size(); n++) {
				remove(keys[n], "INTERNAL");
			}
			_emit("victory");
			return;
		}
	}
	{
		const Array ts = turrets.values();
		for (int64_t n = 0; n < ts.size(); n++) {
			_turret_step(ts[n], dt);
		}
	}
	Array boxes = solids.duplicate();
	{
		const Array bs = bosses.values();
		for (int64_t n = 0; n < bs.size(); n++) {
			const Dictionary b = bs[n];
			if (!truthy(b["dead"])) {
				Array box;
				box.push_back(b["x"]);
				box.push_back(b["y"]);
				box.push_back(256.0);
				box.push_back(256.0);
				boxes.push_back(box);
			}
		}
	}
	const Array list = actors.values();
	for (int64_t n = 0; n < list.size(); n++) {
		Dictionary a = list[n];
		if (!actors.has(a["id"])) {
			continue;
		}
		if (time >= F(a["until"])) {
			remove(int64_t(a["id"]), "LIFETIME");
			continue;
		}
		if (text_is(a["kind"], "saw")) {
			_saw_step(a, dt);
		} else if (text_is(a["kind"], "spirit")) {
			const Array vel = a["velocity"];
			const double vx = vel[0];
			const double vy = vel[1];
			const double distance = std::sqrt(vx * vx + vy * vy) * dt;
			const Array direction = distance > 0.0 ? mb::pair(vx * dt / distance, vy * dt / distance) : mb::pair(1.0, 0.0);
			const Array pos = a["pos"];
			const Array origin = mb::pair(F(pos[0]) + 16.0, F(pos[1]) + 16.0);
			bool hit_any = false;
			for (int64_t m = 0; m < boxes.size(); m++) {
				const Array box = boxes[m];
				const double hit = ray_box(origin, direction, mb::quad(F(box[0]) - 16.0, F(box[1]) - 16.0, F(box[2]) + 32.0, F(box[3]) + 32.0));
				if (hit >= 0.0 && hit <= distance) {
					hit_any = true;
					break;
				}
			}
			if (hit_any) {
				remove(int64_t(a["id"]), "BLOCKED");
				continue;
			}
			a["pos"] = mb::pair(F(pos[0]) + vx * dt, F(pos[1]) + vy * dt);
		}
	}
	if (time + 1e-8 >= next_wire) {
		next_wire = time + 0.05;
		const Array ts = turrets.values();
		for (int64_t n = 0; n < ts.size(); n++) {
			const Dictionary t2 = ts[n];
			const Dictionary owner = bosses[t2["owner"]];
			if (!truthy(owner["dead"]) && !text_is(owner["action"], "dying")) {
				Dictionary values;
				values["FACING"] = roundi(F(t2["angle"]));
				_emit("props", kv({ { "id", t2["id"] }, { "values", values } }));
			}
		}
		const Array as = actors.values();
		for (int64_t n = 0; n < as.size(); n++) {
			const Dictionary a2 = as[n];
			if (text_is(a2["kind"], "saw") || text_is(a2["kind"], "spirit")) {
				_emit("move", kv({ { "id", a2["id"] }, { "pos", Array(a2["pos"]).duplicate() } }));
			}
		}
	}
}

Array ScBonesawController::step(double dt) {
	while (dt > 1e-9) {
		const double d = mb::minf(dt, 1.0 / 120.0);
		_step(d);
		dt -= d;
	}
	return drain();
}

Dictionary ScBonesawController::status() const {
	Dictionary out;
	const Array keys = bosses.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Dictionary b = bosses[keys[n]];
		out[keys[n]] = kv({ { "damage", b["damage"] }, { "action", b["action"] }, { "dead", b["dead"] }, { "saws", b["saws"] } });
	}
	return kv({ { "time", time }, { "state", state }, { "bosses", out }, { "actors", actors.size() } });
}

void ScBonesawController::_bind_methods() {
	ClassDB::bind_static_method("ScBonesawController", D_METHOD("ray_box", "origin", "direction", "rect"), &ScBonesawController::ray_box);
	ClassDB::bind_method(D_METHOD("setup", "scene", "entities", "templates", "solids", "seed", "players_script"), &ScBonesawController::setup);
	ClassDB::bind_method(D_METHOD("emit", "kind", "data"), &ScBonesawController::emit, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("drain"), &ScBonesawController::drain);
	ClassDB::bind_method(D_METHOD("start"), &ScBonesawController::start);
	ClassDB::bind_method(D_METHOD("set_players", "all"), &ScBonesawController::set_players);
	ClassDB::bind_method(D_METHOD("add_damage", "value", "objid"), &ScBonesawController::add_damage);
	ClassDB::bind_method(D_METHOD("turret_center", "t"), &ScBonesawController::turret_center);
	ClassDB::bind_method(D_METHOD("target", "t"), &ScBonesawController::target);
	ClassDB::bind_method(D_METHOD("new_actor", "vid", "pos", "owner", "fields"), &ScBonesawController::new_actor, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("remove", "oid", "reason"), &ScBonesawController::remove, DEFVAL("INTERNAL"));
	ClassDB::bind_method(D_METHOD("native_destroy", "objid", "reason"), &ScBonesawController::native_destroy);
	ClassDB::bind_method(D_METHOD("beam_end", "t", "angle"), &ScBonesawController::beam_end);
	ClassDB::bind_method(D_METHOD("begin_laser", "t"), &ScBonesawController::begin_laser);
	ClassDB::bind_method(D_METHOD("fire_laser", "t"), &ScBonesawController::fire_laser);
	ClassDB::bind_method(D_METHOD("cancel_attack", "t"), &ScBonesawController::cancel_attack);
	ClassDB::bind_method(D_METHOD("begin_death", "b"), &ScBonesawController::begin_death);
	ClassDB::bind_method(D_METHOD("step", "dt"), &ScBonesawController::step);
	ClassDB::bind_method(D_METHOD("status"), &ScBonesawController::status);
	MB_BIND(ScBonesawController, DICTIONARY, e)
	MB_BIND(ScBonesawController, OBJECT, rng)
	MB_BIND(ScBonesawController, FLOAT, time)
	MB_BIND(ScBonesawController, STRING, state)
	MB_BIND(ScBonesawController, DICTIONARY, players)
	MB_BIND(ScBonesawController, ARRAY, events)
	MB_BIND(ScBonesawController, DICTIONARY, actors)
	MB_BIND(ScBonesawController, INT, next_id)
	MB_BIND(ScBonesawController, FLOAT, next_wire)
	MB_BIND(ScBonesawController, DICTIONARY, bosses)
	MB_BIND(ScBonesawController, DICTIONARY, turrets)
}
