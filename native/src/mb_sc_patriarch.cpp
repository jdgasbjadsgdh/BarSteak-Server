// ScPatriarchMission.Controller (game/scripts/missions/sc_patriarch.gd) in
// native code: lane MB module MB3. See mb_sc_patriarch.h. Each function
// follows the script's of the same name, statement for statement (r4's
// units: client px and seconds); in-place writes stay in place and new
// arrays stay new.

#include "mb_sc_patriarch.h"
#include "mb_sort.h"

#include "gds_rules.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

namespace {

constexpr int64_t BOSS = 4;
constexpr double STEP = 1.0 / 120.0;

inline double F(const Variant &v) { return double(v); }
inline bool truthy(const Variant &v) { return v.booleanize(); }
inline bool is_null(const Variant &v) { return v.get_type() == Variant::NIL; }
inline bool text_is(const Variant &v, const char *s) { return v.get_type() == Variant::STRING && String(v) == s; }
inline int64_t roundi(double v) { return int64_t(std::round(v)); }
// Vector2(a, b).length(): real_t (float) components
inline double vlength(double a, double b) {
	const float x = float(a), y = float(b);
	return double(std::sqrt(x * x + y * y));
}

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> list) {
	Dictionary d;
	for (const auto &p : list) {
		d[p.first] = p.second;
	}
	return d;
}

Dictionary boss_values(std::initializer_list<std::pair<const char *, Variant>> values) {
	return kv({ { "id", BOSS }, { "values", kv(values) } });
}

// keys.sort_custom(func(a, b): return str(a) < str(b))
bool by_str(const Variant &a, const Variant &b) { return a.stringify() < b.stringify(); }

} // namespace

ScPatriarchController::ScPatriarchController() {
	rng.instantiate();
	state = "waiting";
	action = "idle";
	until = mb::INF;
	next_id = 2000;
	hp = 10000;
	boss_pos = mb::pair(864.0, 576.0);
}

void ScPatriarchController::setup(const Dictionary &p_entities, const Array &p_solids, int64_t p_seed, const Callable &p_players_script) {
	e = p_entities;
	solids = p_solids;
	players_script = p_players_script;
	rng->set_seed(p_seed);
	hp = mb::maxi(1, roundi(F(Dictionary(e["boss"])["hp"])));
	const Array mounts = Dictionary(e["turrets"])["mounts"];
	for (int64_t n = 0; n < mounts.size(); n++) {
		const Dictionary mount = mounts[n];
		Dictionary t = mount.duplicate();
		t.merge(kv({ { "angle", F(mount["facing"]) }, { "next", mb::INF }, { "next_cycle", mb::INF }, { "remaining", (int64_t)0 },
						{ "pending", Variant() }, { "next_sync", 0.0 } }),
				true);
		turrets[int64_t(mount["id"])] = t;
	}
}

void ScPatriarchController::_emit(const char *kind, const Dictionary &data) {
	Dictionary ev;
	ev["kind"] = kind;
	ev["at"] = time;
	ev.merge(data.duplicate(true), true);
	events.push_back(ev);
}

void ScPatriarchController::emit(const String &kind, const Dictionary &data) {
	Dictionary ev;
	ev["kind"] = kind;
	ev["at"] = time;
	ev.merge(data.duplicate(true), true);
	events.push_back(ev);
}

Array ScPatriarchController::drain() {
	Array out = events;
	events = Array();
	return out;
}

void ScPatriarchController::set_players(const Dictionary &all) {
	const Array keys = all.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Variant pv = all[keys[n]];
		if (!gds::is_dict(pv) || !Dictionary(pv).has("center")) {
			players_script.call(this, all);
			return;
		}
		const Variant c = Dictionary(pv)["center"];
		if (!gds::is_array(c) || Array(c).size() < 2 || !gds::num_ok(Array(c)[0]) || !gds::num_ok(Array(c)[1])) {
			players_script.call(this, all);
			return;
		}
	}
	players = Dictionary();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Dictionary pl = all[keys[n]];
		const Array c = pl["center"];
		players[keys[n]] = kv({ { "center", mb::pair(gds::as_float(c[0]) / 256.0, gds::as_float(c[1]) / 256.0) },
				{ "name", pl.get("name", "Player") } });
	}
}

void ScPatriarchController::start() {
	if (state != "waiting") {
		return;
	}
	state = "selecting";
	until = time + F(Dictionary(e["boss"])["select_delay_s"]);
	_emit("activated", kv({ { "id", BOSS } }));
}

bool ScPatriarchController::_select() {
	if (players.is_empty()) {
		return false;
	}
	Array keys = players.keys();
	mb::sort_custom(keys, &by_str);
	selected = keys[rng->randi_range(0, int32_t(keys.size() - 1))];
	_emit("selected", kv({ { "player", selected }, { "name", Dictionary(players[selected])["name"] } }));
	_emit("props", boss_values({ { "INVULNERABLE", false } }));
	state = "fighting";
	action = "idle";
	_turrets_activate();
	until = time + F(Dictionary(e["boss"])["first_attack_delay_s"]);
	return true;
}

Variant ScPatriarchController::target() const {
	if (!is_null(selected) && players.has(selected)) {
		return Dictionary(players[selected])["center"];
	}
	return Variant();
}

void ScPatriarchController::_abandon() {
	_turrets_stop();
	const Array keys = actors.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		remove(keys[n], "INTERNAL");
	}
	pending = Array();
	rock_queue = Array();
	body_motion = Variant();
	boss_pos = mb::pair(864.0, 576.0);
	_emit("body_move", kv({ { "pos", boss_pos }, { "duration", 0.001 } }));
	_emit("props", boss_values({ { "INVULNERABLE", true }, { "FACING", (int64_t)180 } }));
	_emit("selection_reset", kv({ { "player", selected } }));
	selected = Variant();
	state = "selecting";
	action = "idle";
	until = time + F(Dictionary(e["lifecycle"])["reselect_delay_s"]);
}

Array ScPatriarchController::add_damage(double value, int64_t objid) {
	if (objid != BOSS || state != "fighting" || !std::isfinite(value) || value <= 0.0) {
		return Array();
	}
	hp = mb::maxi(0, hp - int64_t(value));
	_emit("props", boss_values({ { "HITPOINTS", hp } }));
	if (hp == 0) {
		_die();
	}
	return drain();
}

void ScPatriarchController::_die() {
	if (state == "dying" || state == "done") {
		return;
	}
	state = "dying";
	until = time + F(Dictionary(e["boss"])["death_s"]);
	_turrets_stop();
	pending = Array();
	rock_queue = Array();
	body_motion = Variant();
	const Array keys = actors.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		remove(keys[n], "INTERNAL");
	}
	_emit("sound", kv({ { "id", BOSS }, { "name", "sc.patriarchdeath" } }));
	_emit("remove", kv({ { "id", BOSS }, { "reason", "HITPOINTS" } }));
	_emit("selection_reset", kv({ { "player", selected } }));
	selected = Variant();
}

Array ScPatriarchController::native_destroy(int64_t objid, int64_t reason) {
	if (objid == BOSS && reason == 2 && hp <= 0) {
		_die();
	}
	const Variant av = actors.get(objid, Variant());
	if (!is_null(av) && reason >= 3 && reason <= 6) {
		const String kind = Dictionary(av)["kind"];
		if (kind == "rock" || kind == "bomb" || kind == "snake" || kind == "spirit") {
			static const char *const REASONS[] = { "SHIELD", "DAMAGES", "BLOCKED", "LIFETIME" };
			remove(objid, REASONS[reason - 3]);
		}
	}
	return drain();
}

Dictionary ScPatriarchController::new_actor(const String &vid, const Array &pos, const String &kind, const Array &vel, double life,
		const Dictionary &fields) {
	const int64_t oid = next_id;
	next_id += 1;
	Dictionary a;
	a["id"] = oid;
	a["vid"] = vid;
	a["pos"] = pos.duplicate();
	a["size"] = kind == "incen" ? mb::pair(16.0, 16.0) : mb::pair(32.0, 32.0);
	a["kind"] = kind;
	a["vel"] = vel.duplicate();
	a["born"] = time;
	a["until"] = time + life;
	a.merge(fields, true);
	actors[oid] = a;
	_emit("create", kv({ { "actor", a } }));
	return a;
}

void ScPatriarchController::remove(int64_t oid, const String &reason) {
	if (!actors.has(oid)) {
		return;
	}
	const Dictionary a = actors[oid];
	actors.erase(oid);
	if (text_is(a["kind"], "rock") && reason != "INTERNAL") {
		const Array pos = a["pos"];
		_emit("world_sound", kv({ { "name", "sc.sliverx" }, { "pos", mb::pair(F(pos[0]) + 16.0, F(pos[1]) + 16.0) } }));
	}
	_emit("remove", kv({ { "id", oid }, { "reason", reason } }));
}

void ScPatriarchController::animate(int64_t slot, double duration) {
	_emit("anim", kv({ { "id", BOSS }, { "anim", slot }, { "duration", duration } }));
}

void ScPatriarchController::body_move(const Array &pos, double duration) {
	body_motion = kv({ { "start", time }, { "end", time + duration }, { "origin", boss_pos.duplicate() }, { "dest", pos.duplicate() } });
	_emit("body_move", kv({ { "pos", pos }, { "duration", duration } }));
}

void ScPatriarchController::choose_attack() {
	const Dictionary weights = Dictionary(e["boss"])["weights"];
	Array choices;
	const Array wk = weights.keys();
	for (int64_t n = 0; n < wk.size(); n++) {
		if (F(weights[wk[n]]) > 0.0) {
			choices.push_back(wk[n]);
		}
	}
	if (choices.is_empty()) {
		begin_attack("charge");
		return;
	}
	if (choices.size() > 1 && choices.has(last_attack)) {
		choices.erase(last_attack);
	}
	double total = 0.0;
	for (int64_t n = 0; n < choices.size(); n++) {
		total += F(weights[choices[n]]);
	}
	double pick = rng->randf() * total;
	String kind = choices[choices.size() - 1];
	for (int64_t n = 0; n < choices.size(); n++) {
		pick -= F(weights[choices[n]]);
		if (pick < 0.0) {
			kind = choices[n];
			break;
		}
	}
	begin_attack(kind);
}

void ScPatriarchController::begin_attack(const String &kind) {
	if (state != "fighting") {
		return;
	}
	last_attack = kind;
	action = kind;
	volley = 0;
	pending = Array();
	_emit("attack", kv({ { "attack", kind } }));
	if (kind == "charge") {
		const Dictionary r = e["charge"];
		animate(4, F(r["windup_s"]));
		until = time + F(r["windup_s"]);
		action = "charge_ready";
	} else if (kind == "rocks") {
		const Dictionary r2 = e["rocks"];
		animate(2, F(r2["rise_s"]));
		rock_queue = Array();
		const int64_t count = int64_t(r2["count"]);
		for (int64_t n = 0; n < count; n++) {
			const double x = rng->randf_range(768.0, 944.0);
			const double y = rng->randf_range(432.0, 640.0);
			const Dictionary a = new_actor("sc.rock", mb::pair(x, 704.0), "rock", mb::pair(0.0, 0.0), F(r2["life_s"]),
					kv({ { "phase", "rising" }, { "rise_from", 704.0 }, { "rise_to", y }, { "rise_end", time + F(r2["rise_s"]) },
							{ "target_velocity", mb::pair(0.0, 0.0) } }));
			_emit("actor_lerp", kv({ { "id", a["id"] }, { "pos", mb::pair(x, y) }, { "duration", F(r2["rise_s"]) } }));
			rock_queue.push_back(a["id"]);
		}
		until = time + F(r2["rise_s"]) + 0.62;
	} else if (kind == "acid") {
		const Dictionary r3 = e["acid"];
		body_move(mb::pair(864.0, F(r3["hover_y"])), F(r3["rise_s"]));
		action = "acid_rise";
		until = time + F(r3["rise_s"]) / 2.0;
	} else if (kind == "snakes") {
		const Dictionary r4 = e["snakes"];
		animate(6, F(r4["interval_s"]));
		action = "snake_emit";
		until = time + F(r4["emit_s"]);
	}
}

void ScPatriarchController::_release_rock() {
	const Dictionary r = e["rocks"];
	while (!rock_queue.is_empty()) {
		const Variant av = actors.get(rock_queue.pop_back(), Variant());
		if (is_null(av)) {
			continue;
		}
		Dictionary a = av;
		const Variant tv = target();
		const Array tgt = !is_null(tv) ? Array(tv) : mb::pair(100.0, 600.0);
		const Array pos = a["pos"];
		const double d0 = F(tgt[0]) - (F(pos[0]) + 16.0);
		const double d1 = F(tgt[1]) - (F(pos[1]) + 16.0);
		double n = vlength(d0, d1);
		if (n == 0.0) {
			n = 1.0;
		}
		a["phase"] = "released";
		a["vel"] = mb::pair(0.0, 0.0);
		a["target_velocity"] = mb::pair(d0 / n * F(r["speed_px_s"]), d1 / n * F(r["speed_px_s"]));
		animate(1, 1.056);
		_emit("sound", kv({ { "id", BOSS }, { "name", "sc.patlob" } }));
		_emit("rock_launch", kv({ { "id", a["id"] }, { "velocity", a["target_velocity"] } }));
		break;
	}
	if (!rock_queue.is_empty()) {
		until = time + F(r["release_interval_s"]);
	} else {
		_rest();
	}
}

void ScPatriarchController::_bomb() {
	const Dictionary r = e["acid"];
	const Array origin = mb::pair(F(boss_pos[0]) + 4.0, F(boss_pos[1]) + 36.0);
	const int64_t angle = rng->randi_range(int32_t(int64_t(r["throw_angle_min_deg"])), int32_t(int64_t(r["throw_angle_max_deg"])));
	const double rad = Math::deg_to_rad(double(angle));
	const Array velocity = mb::pair(mb::cos(rad) * F(r["speed_px_s"]), mb::sin(rad) * F(r["speed_px_s"]));
	new_actor("sc.bomb", origin, "bomb", velocity, 6.0, Dictionary());
	animate(5, 0.264);
	_emit("sound", kv({ { "id", BOSS }, { "name", "sc.patdrop" } }));
	volley += 1;
	if (volley < int64_t(r["count"])) {
		until = time + F(r["interval_s"]);
	} else {
		action = "acid_return";
		until = mb::maxf(time, !is_null(body_motion) ? F(Dictionary(body_motion)["end"]) : time) + F(r["hold_s"]);
	}
}

void ScPatriarchController::_snakes() {
	const Dictionary r = e["snakes"];
	const Array origin = mb::pair(F(boss_pos[0]) - 8.0, F(boss_pos[1]) + 37.0);
	const double shift = rng->randf_range(-0.12, 0.12);
	const int64_t count = int64_t(r["count"]);
	const int64_t segments = int64_t(r["segments"]);
	for (int64_t i = 0; i < count; i++) {
		const double a = Math::TAU * double(i) / F(r["count"]) + shift;
		const Array velocity = mb::pair(mb::cos(a) * F(r["speed_px_s"]), mb::sin(a) * F(r["speed_px_s"]));
		_snake_segment(origin, velocity);
		for (int64_t segment = 1; segment < segments; segment++) {
			pending.push_back(kv({ { "at", time + double(segment) * F(r["segment_interval_s"]) }, { "pos", origin.duplicate() },
					{ "vel", velocity } }));
		}
	}
	_emit("sound", kv({ { "id", BOSS }, { "name", "sc.patshoot" } }));
	volley += 1;
	if (volley < int64_t(r["volleys"])) {
		action = "snake_ready";
		until = time + mb::maxf(0.0, F(r["interval_s"]) - F(r["emit_s"]));
	} else {
		_rest();
	}
}

void ScPatriarchController::_snake_segment(const Array &origin, const Array &velocity) {
	new_actor("sc.bomb", origin, "snake", velocity, F(Dictionary(e["snakes"])["life_s"]),
			kv({ { "properties", kv({ { "movetrail", "sc.bomb" }, { "rotate", true }, { "blocktype", (int64_t)4 } }) } }));
}

void ScPatriarchController::splash(const Array &pos) {
	const Dictionary r = e["acid"];
	Variant first;
	const int64_t count = int64_t(r["spread_count"]);
	for (int64_t i = 0; i < count; i++) {
		const double angle = Math::deg_to_rad(double(i) * F(r["spread_angle_step_deg"]));
		const Array velocity = mb::pair(mb::cos(angle) * F(r["spread_speed_px_s"]), mb::sin(angle) * F(r["spread_speed_px_s"]));
		const Dictionary a = new_actor("sc.incen", mb::pair(F(pos[0]), 704.0), "incen", velocity, F(r["spread_life_s"]),
				kv({ { "grounded", false }, { "next_motion", time + F(r["spread_update_s"]) } }));
		if (is_null(first)) {
			first = a["id"];
		}
	}
	_emit("sound", kv({ { "id", first }, { "name", "sc.bombx" } }));
}

void ScPatriarchController::_rest() {
	action = "idle";
	until = time + F(Dictionary(e["boss"])["recovery_s"]);
}

void ScPatriarchController::_transition() {
	if (action == "idle") {
		choose_attack();
	} else if (action == "charge_ready") {
		const Dictionary r = e["charge"];
		animate(7, 0.924);
		_emit("sound", kv({ { "id", BOSS }, { "name", "sc.patcharge" } }));
		_emit("props", boss_values({ { "FACING", (int64_t)180 } }));
		body_move(mb::pair(F(r["left_x"]), 576.0), F(r["travel_s"]));
		action = "charge_left";
		until = time + F(r["travel_s"]);
	} else if (action == "charge_left") {
		const Dictionary r2 = e["charge"];
		animate(7, 0.924);
		_emit("sound", kv({ { "id", BOSS }, { "name", "sc.patcharge" } }));
		_emit("props", boss_values({ { "FACING", (int64_t)0 } }));
		body_move(mb::pair(F(r2["right_x"]), 576.0), F(r2["travel_s"]));
		action = "charge_right";
		until = time + F(r2["travel_s"]);
	} else if (action == "charge_right") {
		_emit("props", boss_values({ { "FACING", (int64_t)180 } }));
		_rest();
	} else if (action == "rocks") {
		_release_rock();
	} else if (action == "acid_rise") {
		action = "acid_drop";
		_bomb();
	} else if (action == "acid_drop") {
		_bomb();
	} else if (action == "acid_return") {
		const Dictionary r3 = e["acid"];
		body_move(mb::pair(864.0, 576.0), F(r3["rise_s"]));
		action = "acid_land";
		until = time + F(r3["rise_s"]);
	} else if (action == "acid_land") {
		_rest();
	} else if (action == "snake_ready") {
		const Dictionary r4 = e["snakes"];
		animate(6, F(r4["interval_s"]));
		action = "snake_emit";
		until = time + F(r4["emit_s"]);
	} else if (action == "snake_emit") {
		_snakes();
	}
}

double ScPatriarchController::sweep(const Array &origin, const Array &delta, const Array &box, const Array &size) {
	double lo = 0.0;
	double hi = 1.0;
	for (int64_t j = 0; j < 2; j++) {
		const double p = origin[j];
		const double d = delta[j];
		const double nearv = F(box[j]) - F(size[j]);
		const double farv = F(box[j]) + F(box[j + 2]);
		if (std::fabs(d) < 1e-10) {
			if (!(nearv < p && p < farv)) {
				return -1.0;
			}
		} else {
			const double a = (nearv - p) / d;
			const double z = (farv - p) / d;
			lo = mb::maxf(lo, mb::minf(a, z));
			hi = mb::minf(hi, mb::maxf(a, z));
			if (hi < lo) {
				return -1.0;
			}
		}
	}
	return hi >= 0.0 && lo <= 1.0 ? lo : -1.0;
}

void ScPatriarchController::_advance_actors(double dt) {
	Array boxes = solids.duplicate();
	boxes.push_back(mb::quad(32.0, 224.0, 960.0, 32.0));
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
		const String kind = a["kind"];
		const Array old = Array(a["pos"]).duplicate();
		if (kind == "rock") {
			if (text_is(a["phase"], "rising")) {
				const double f = mb::minf(1.0, (time - F(a["born"])) / (F(a["rise_end"]) - F(a["born"])));
				Array rising = a["pos"];
				rising[1] = F(a["rise_from"]) + (F(a["rise_to"]) - F(a["rise_from"])) * f;
				if (f >= 1.0) {
					a["phase"] = "waiting";
				}
				continue;
			}
			if (text_is(a["phase"], "waiting")) {
				continue;
			}
			const Array goal = a["target_velocity"];
			double nn = vlength(F(goal[0]), F(goal[1]));
			if (nn == 0.0) {
				nn = 1.0;
			}
			Array vel = a["vel"];
			const double accel = F(Dictionary(e["rocks"])["acceleration_px_s2"]);
			for (int64_t j = 0; j < 2; j++) {
				const double dv = F(goal[j]) - F(vel[j]);
				const double limit = std::fabs(F(goal[j])) / nn * accel * dt;
				vel[j] = F(vel[j]) + mb::maxf(-limit, mb::minf(limit, dv));
			}
		} else if (kind == "incen") {
			if (truthy(a["grounded"])) {
				continue;
			}
			if (time + 1e-9 < F(a["next_motion"])) {
				continue;
			}
			const Dictionary r = e["acid"];
			const double st = F(r["spread_update_s"]);
			const double g = F(r["spread_gravity_px_s2"]);
			{
				const Array vel = a["vel"];
				a["pos"] = mb::pair(F(old[0]) + F(vel[0]) * st, F(old[1]) + F(vel[1]) * st + 0.5 * g * st * st);
			}
			Array vel = a["vel"];
			vel[1] = F(vel[1]) + g * st;
			a["next_motion"] = F(a["next_motion"]) + st;
			Array pos = a["pos"];
			pos[0] = mb::maxf(32.0, mb::minf(976.0, F(pos[0])));
			if (F(pos[1]) >= 720.0) {
				pos[1] = 720.0;
				a["vel"] = mb::pair(0.0, 0.0);
				a["grounded"] = true;
				_emit("props", kv({ { "id", a["id"] }, { "values", kv({ { "POSE", (int64_t)4 } }) } }));
			}
			_emit("move", kv({ { "id", a["id"] }, { "pos", pos.duplicate() } }));
			continue;
		}
		const Array vel = a["vel"];
		const double dx = F(vel[0]) * dt, dy = F(vel[1]) * dt;
		const Array delta = mb::pair(dx, dy);
		double best = mb::INF;
		Variant best_box;
		const Array size = a["size"];
		for (int64_t m = 0; m < boxes.size(); m++) {
			const double hit = sweep(old, delta, boxes[m], size);
			if (hit >= 0.0 && hit < best) {
				best = hit;
				best_box = boxes[m];
			}
		}
		if (!is_null(best_box)) {
			a["pos"] = mb::pair(F(old[0]) + dx * best, F(old[1]) + dy * best);
			if (kind == "bomb" && dy > 0.0 && F(Array(best_box)[1]) == 736.0) {
				splash(a["pos"]);
			}
			remove(int64_t(a["id"]), "BLOCKED");
			continue;
		}
		a["pos"] = mb::pair(F(old[0]) + dx, F(old[1]) + dy);
	}
}

void ScPatriarchController::_turrets_activate() {
	turrets_active = true;
	const Dictionary r = e["turrets"];
	const Array order = r["fire_order"];
	for (int64_t i = 0; i < order.size(); i++) {
		Dictionary t = turrets[int64_t(order[i])];
		t.merge(kv({ { "next", time + F(r["first_delay_s"]) + double(i) * F(r["stagger_s"]) }, { "remaining", (int64_t)0 }, { "pending", Variant() },
						{ "next_cycle", mb::INF } }),
				true);
	}
}

void ScPatriarchController::_turrets_stop() {
	turrets_active = false;
	const Array ts = turrets.values();
	for (int64_t n = 0; n < ts.size(); n++) {
		Dictionary t = ts[n];
		t.merge(kv({ { "next", mb::INF }, { "next_cycle", mb::INF }, { "remaining", (int64_t)0 }, { "pending", Variant() } }), true);
	}
}

void ScPatriarchController::_turrets_step(double dt) {
	const Dictionary r = e["turrets"];
	const Variant tv = target();
	if (!turrets_active || state != "fighting" || is_null(tv)) {
		return;
	}
	const Array tgt = tv;
	const Array ts = turrets.values();
	for (int64_t n = 0; n < ts.size(); n++) {
		Dictionary t = ts[n];
		if (!is_null(t["pending"])) {
			const Dictionary p = t["pending"];
			if (time + 1e-9 >= F(p["at"])) {
				_turret_fire(t, F(p["angle"]));
				t["pending"] = Variant();
			}
			continue;
		}
		const double dx = F(tgt[0]) - (F(t["x"]) + 32.0);
		const double dy = F(tgt[1]) - (F(t["y"]) + 32.0);
		if (dx * (text_is(t["side"], "left") ? 1.0 : -1.0) <= 0.0) {
			continue;
		}
		const double desired = Math::fposmod(Math::rad_to_deg(std::atan2(dy, dx)), 360.0);
		const double delta = Math::fposmod(desired - F(t["angle"]) + 180.0, 360.0) - 180.0;
		const double turn = F(r["turn_deg_s"]) * dt;
		t["angle"] = Math::fposmod(F(t["angle"]) + mb::maxf(-turn, mb::minf(turn, delta)), 360.0);
		if (time >= F(t["next_sync"]) && std::fabs(delta) > 1.0) {
			_emit("props", kv({ { "id", t["id"] }, { "values", kv({ { "FACING", roundi(F(t["angle"])) % 360 } }) } }));
			t["next_sync"] = time + 0.1;
		}
		if (time + 1e-9 < F(t["next"]) || std::fabs(delta) > 5.0) {
			continue;
		}
		if (int64_t(t["remaining"]) == 0) {
			t["remaining"] = int64_t(r["burst_count"]);
			t["next_cycle"] = time + F(r["cycle_s"]);
		}
		t["remaining"] = int64_t(t["remaining"]) - 1;
		t["pending"] = kv({ { "at", time + F(r["windup_s"]) }, { "angle", t["angle"] } });
		t["next"] = int64_t(t["remaining"]) > 0 ? time + F(r["shot_interval_s"]) : F(t["next_cycle"]);
		_emit("props", kv({ { "id", t["id"] }, { "values", kv({ { "FACING", roundi(F(t["angle"])) % 360 } }) } }));
		_emit("anim", kv({ { "id", t["id"] }, { "anim", (int64_t)0 }, { "duration", F(r["animation_s"]) } }));
		_emit("sound", kv({ { "id", t["id"] }, { "name", "sc.cturret1" } }));
	}
}

void ScPatriarchController::_turret_fire(Dictionary t, double angle) {
	const Dictionary r = e["turrets"];
	int64_t spirits = 0;
	const Array list = actors.values();
	for (int64_t n = 0; n < list.size(); n++) {
		if (text_is(Dictionary(list[n])["kind"], "spirit")) {
			spirits += 1;
		}
	}
	if (spirits >= int64_t(r["cap"])) {
		return;
	}
	const double d0 = mb::cos(Math::deg_to_rad(angle)), d1 = mb::sin(Math::deg_to_rad(angle));
	const double o0 = F(t["x"]) + 32.0, o1 = F(t["y"]) + 32.0;
	const Array pos = mb::pair(o0 + d0 * F(r["muzzle_px"]) - 16.0, o1 + d1 * F(r["muzzle_px"]) - 16.0);
	const Dictionary a2 = new_actor("sc.spirit", pos, "spirit", mb::pair(d0 * F(r["speed_px_s"]), d1 * F(r["speed_px_s"])), F(r["life_s"]),
			kv({ { "creator", t["id"] }, { "properties", kv({ { "damage", int64_t(r["damage"]) }, { "facing", roundi(angle) % 360 } }) } }));
	_emit("sound", kv({ { "id", a2["id"] }, { "name", "sc.tbullet" } }));
}

Array ScPatriarchController::step(double dt) {
	if (state == "waiting") {
		return drain();
	}
	remainder += dt;
	while (remainder + 1e-10 >= STEP) {
		remainder -= STEP;
		time += STEP;
		if (state == "fighting" && (is_null(selected) || !players.has(selected))) {
			_abandon();
		}
		if (!is_null(body_motion)) {
			const Dictionary mo = body_motion;
			const Array origin = mo["origin"];
			const Array dest = mo["dest"];
			const double f = mb::minf(1.0, (time - F(mo["start"])) / (F(mo["end"]) - F(mo["start"])));
			boss_pos = mb::pair(F(origin[0]) + (F(dest[0]) - F(origin[0])) * f, F(origin[1]) + (F(dest[1]) - F(origin[1])) * f);
			if (f >= 1.0) {
				body_motion = Variant();
			}
		}
		if (time + 1e-9 >= until) {
			if (state == "selecting") {
				if (!_select()) {
					until = time + 0.1;
				}
			} else if (state == "fighting") {
				_transition();
			} else if (state == "dying") {
				state = "done";
				_emit("victory");
			}
		}
		Array due, keep;
		for (int64_t n = 0; n < pending.size(); n++) {
			const Dictionary p = pending[n];
			if (F(p["at"]) <= time + 1e-9) {
				due.push_back(p);
			}
		}
		for (int64_t n = 0; n < pending.size(); n++) {
			const Dictionary p = pending[n];
			if (F(p["at"]) > time + 1e-9) {
				keep.push_back(p);
			}
		}
		pending = keep;
		for (int64_t n = 0; n < due.size(); n++) {
			const Dictionary p = due[n];
			_snake_segment(p["pos"], p["vel"]);
		}
		_turrets_step(STEP);
		_advance_actors(STEP);
	}
	return drain();
}

Dictionary ScPatriarchController::status() const {
	return kv({ { "state", state }, { "action", action }, { "time", time }, { "hp", hp }, { "selected", selected.stringify() },
			{ "actors", actors.size() } });
}

void ScPatriarchController::_bind_methods() {
	ClassDB::bind_static_method("ScPatriarchController", D_METHOD("sweep", "origin", "delta", "box", "size"), &ScPatriarchController::sweep);
	ClassDB::bind_method(D_METHOD("setup", "entities", "solids", "seed", "players_script"), &ScPatriarchController::setup);
	ClassDB::bind_method(D_METHOD("emit", "kind", "data"), &ScPatriarchController::emit, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("drain"), &ScPatriarchController::drain);
	ClassDB::bind_method(D_METHOD("set_players", "all"), &ScPatriarchController::set_players);
	ClassDB::bind_method(D_METHOD("start"), &ScPatriarchController::start);
	ClassDB::bind_method(D_METHOD("target"), &ScPatriarchController::target);
	ClassDB::bind_method(D_METHOD("add_damage", "value", "objid"), &ScPatriarchController::add_damage);
	ClassDB::bind_method(D_METHOD("native_destroy", "objid", "reason"), &ScPatriarchController::native_destroy);
	ClassDB::bind_method(D_METHOD("new_actor", "vid", "pos", "kind", "vel", "life", "fields"), &ScPatriarchController::new_actor,
			DEFVAL(mb::pair(0.0, 0.0)), DEFVAL(12.0), DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("remove", "oid", "reason"), &ScPatriarchController::remove, DEFVAL("LIFETIME"));
	ClassDB::bind_method(D_METHOD("animate", "slot", "duration"), &ScPatriarchController::animate);
	ClassDB::bind_method(D_METHOD("body_move", "pos", "duration"), &ScPatriarchController::body_move);
	ClassDB::bind_method(D_METHOD("choose_attack"), &ScPatriarchController::choose_attack);
	ClassDB::bind_method(D_METHOD("begin_attack", "kind"), &ScPatriarchController::begin_attack);
	ClassDB::bind_method(D_METHOD("splash", "pos"), &ScPatriarchController::splash);
	ClassDB::bind_method(D_METHOD("step", "dt"), &ScPatriarchController::step);
	ClassDB::bind_method(D_METHOD("status"), &ScPatriarchController::status);
	MB_BIND(ScPatriarchController, DICTIONARY, e)
	MB_BIND(ScPatriarchController, OBJECT, rng)
	MB_BIND(ScPatriarchController, FLOAT, time)
	MB_BIND(ScPatriarchController, FLOAT, remainder)
	MB_BIND(ScPatriarchController, STRING, state)
	MB_BIND(ScPatriarchController, STRING, action)
	MB_BIND(ScPatriarchController, FLOAT, until)
	MB_BIND(ScPatriarchController, DICTIONARY, players)
	MB_BIND_VAR(ScPatriarchController, selected)
	MB_BIND(ScPatriarchController, ARRAY, events)
	MB_BIND(ScPatriarchController, DICTIONARY, actors)
	MB_BIND(ScPatriarchController, INT, next_id)
	MB_BIND(ScPatriarchController, INT, hp)
	MB_BIND(ScPatriarchController, ARRAY, boss_pos)
	MB_BIND_VAR(ScPatriarchController, body_motion)
	MB_BIND(ScPatriarchController, INT, volley)
	MB_BIND(ScPatriarchController, ARRAY, pending)
	MB_BIND(ScPatriarchController, ARRAY, rock_queue)
	MB_BIND_VAR(ScPatriarchController, last_attack)
	MB_BIND(ScPatriarchController, DICTIONARY, turrets)
	MB_BIND(ScPatriarchController, BOOL, turrets_active)
}
