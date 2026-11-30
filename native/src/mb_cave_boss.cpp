// CaveBossMission.Controller (game/scripts/missions/cave_boss.gd) in native
// code: lane MB module MB5. See mb_cave_boss.h. Each function follows the
// script's of the same name, statement for statement (r4's units: client px
// and seconds); in-place writes stay in place, new arrays stay new, and
// shallow copies stay shallow.

#include "mb_cave_boss.h"

#include "gds_rules.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

namespace {

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline bool truthy(const Variant &v) { return v.booleanize(); }
inline bool is_null(const Variant &v) { return v.get_type() == Variant::NIL; }
inline bool text_is(const Variant &v, const char *s) { return v.get_type() == Variant::STRING && String(v) == s; }

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> list) {
	Dictionary d;
	for (const auto &p : list) {
		d[p.first] = p.second;
	}
	return d;
}
Array two(const Variant &a, const Variant &b) {
	Array out;
	out.push_back(a);
	out.push_back(b);
	return out;
}
Array three(const Variant &a, const Variant &b, const Variant &c) {
	Array out;
	out.push_back(a);
	out.push_back(b);
	out.push_back(c);
	return out;
}
Dictionary D(const Dictionary &d, const char *k) { return d[k]; }
void put(const Variant &arr, int64_t i, const Variant &v) {
	Array a = arr;
	a[i] = v;
}

} // namespace

CaveBossController::CaveBossController() {
	rng.instantiate();
	state = "waiting";
	deadline = mb::INF;
	_next_id = 2000;
	hives_due = 1.15;
	next_roller = mb::INF;
	stats = kv({ { "insects", (int64_t)0 }, { "rollers", (int64_t)0 }, { "sprays", (int64_t)0 }, { "pools", (int64_t)0 }, { "consumed", (int64_t)0 },
			{ "attacks", (int64_t)0 }, { "roars", (int64_t)0 }, { "roar_flies", (int64_t)0 }, { "claw_flies", (int64_t)0 } });
}

bool CaveBossController::overlap(const Array &a, const Array &b) {
	return F(a[0]) < F(b[0]) + F(b[2]) && F(a[0]) + F(a[2]) > F(b[0]) && F(a[1]) < F(b[1]) + F(b[3]) && F(a[1]) + F(a[3]) > F(b[1]);
}

double CaveBossController::sweep_box(const Array &start, const Array &end, const Array &size, const Array &wall) {
	double enter = 0.0;
	double leave = 1.0;
	for (int64_t j = 0; j < 2; j++) {
		const double a = start[j];
		const double b = end[j];
		const double c = wall[j];
		const double w = wall[j + 2];
		const double s = size[j];
		const double delta = b - a;
		const double lo = c - s;
		const double hi = c + w;
		if (std::fabs(delta) < 1e-12) {
			if (a <= lo || a >= hi) {
				return -1.0;
			}
			continue;
		}
		const double t0 = (lo - a) / delta;
		const double t1 = (hi - a) / delta;
		enter = mb::maxf(enter, mb::minf(t0, t1));
		leave = mb::minf(leave, mb::maxf(t0, t1));
		if (enter > leave) {
			return -1.0;
		}
	}
	return enter >= 0.0 && enter <= 1.0 && leave > 0.0 ? enter : -1.0;
}

Variant CaveBossController::roller_contact(const Array &start, const Array &end, const Array &size, const Array &rect, bool platform) {
	const double dx = F(end[0]) - F(start[0]);
	const double dy = F(end[1]) - F(start[1]);
	if (platform) {
		if (dy <= 0.0 || F(start[1]) + F(size[1]) > F(rect[1]) + 0.01) {
			return Variant();
		}
		const double t = (F(rect[1]) - F(start[1]) - F(size[1])) / dy;
		const double x = F(start[0]) + dx * t;
		if (t >= -0.000001 && t <= 1.0 && x < F(rect[0]) + F(rect[2]) && x + F(size[0]) > F(rect[0])) {
			return two(mb::maxf(0.0, t), two((int64_t)0, (int64_t)-1));
		}
		return Variant();
	}
	if (overlap(mb::quad(F(start[0]), F(start[1]), F(size[0]), F(size[1])), rect)) {
		return Variant();
	}
	double enter = 0.0;
	double leave = 1.0;
	int64_t normal[2] = { 0, 0 };
	for (int64_t axis = 0; axis < 2; axis++) {
		const double a = start[axis];
		const double b = end[axis];
		const double c = rect[axis];
		const double w = rect[axis + 2];
		const double s = size[axis];
		const double delta = b - a;
		const double lo = c - s;
		const double hi = c + w;
		if (std::fabs(delta) < 1e-12) {
			if (a <= lo || a >= hi) {
				return Variant();
			}
			continue;
		}
		const double t0 = (lo - a) / delta;
		const double t1 = (hi - a) / delta;
		const double nearv = mb::minf(t0, t1);
		const double farv = mb::maxf(t0, t1);
		const int64_t side = delta > 0.0 ? -1 : 1;
		if (nearv > enter + 1e-8) {
			enter = nearv;
			normal[0] = 0;
			normal[1] = 0;
			normal[axis] = side;
		} else if (std::fabs(nearv - enter) < 1e-8) {
			normal[axis] = side;
		}
		leave = mb::minf(leave, farv);
		if (enter > leave) {
			return Variant();
		}
	}
	if (enter >= 0.0 && enter <= 1.0 && leave > 0.0 && (normal[0] != 0 || normal[1] != 0)) {
		return two(enter, two(normal[0], normal[1]));
	}
	return Variant();
}

void CaveBossController::setup(const Dictionary &p_scene, const Dictionary &p_entities, const Dictionary &p_dynamic, const Array &p_solids,
		const Array &p_ledges, const Array &p_surfaces, int64_t p_seed, const Callable &p_players_script) {
	scene = p_scene;
	rules = p_entities;
	dynamic_templates = p_dynamic;
	solids = p_solids;
	ledges = p_ledges;
	surfaces = p_surfaces;
	players_script = p_players_script;
	rng->set_seed(p_seed);
	body_pos = Array(scene["body_start"]).duplicate();
}

void CaveBossController::_emit(const char *kind, const Dictionary &values) {
	Dictionary e;
	e["kind"] = kind;
	e["at"] = time;
	e.merge(values, true);
	events.push_back(e);
}

void CaveBossController::emit(const String &kind, const Dictionary &values) {
	Dictionary e;
	e["kind"] = kind;
	e["at"] = time;
	e.merge(values, true);
	events.push_back(e);
}

Array CaveBossController::drain() {
	Array out = events;
	events = Array();
	return out;
}

void CaveBossController::set_players(const Dictionary &all) {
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

void CaveBossController::start() {
	if (state == "waiting") {
		state = "intro";
		deadline = time + 0.1;
	}
}

double CaveBossController::_uniform(const Variant &pair) {
	const Array p = pair;
	return rng->randf_range(F(p[0]), F(p[1]));
}

Dictionary CaveBossController::_new(const String &kind, const String &vid, const Array &pos, Dictionary fields) {
	_next_id += 1;
	const Dictionary t = dynamic_templates.get(vid, Dictionary());
	const Array initial = fields.get("initial_velocity", mb::pair(0.0, 0.0));
	fields.erase("initial_velocity");
	Dictionary row;
	row["id"] = _next_id;
	row["kind"] = kind;
	row["vid"] = vid;
	row["pos"] = pos.duplicate();
	row["vel"] = initial.duplicate();
	row["size"] = mb::pair(double(I(t.get("wmp", (int64_t)0))) / 256.0, double(I(t.get("hmp", (int64_t)0))) / 256.0);
	row["hp"] = t.get("hitpoints", Variant());
	row["born"] = time;
	row["next_sync"] = time + 0.05;
	row["expiry"] = t.has("lifetime") ? time + F(t["lifetime"]) / 1000.0 : mb::INF;
	row["children"] = Dictionary();
	row.merge(fields, true);
	actors[row["id"]] = row;
	_emit("create", kv({ { "actor", row.duplicate() } }));
	return row;
}

void CaveBossController::_remove(Dictionary row, const String &reason, bool native) {
	const int64_t oid = row["id"];
	if (retired.has(oid)) {
		return;
	}
	retired[oid] = true;
	actors.erase(oid);
	const Variant parent = actors.get(row.get("parent", Variant()), Variant());
	if (!is_null(parent)) {
		Dictionary(Dictionary(parent)["children"]).erase(oid);
	}
	_emit("remove", kv({ { "id", oid }, { "reason", reason }, { "native", native }, { "actor", row.duplicate() } }));
}

void CaveBossController::_effect(const Array &pos) {
	_new("effect", "cave.bossx", pos);
}

void CaveBossController::_round(int64_t number) {
	weak_round = number;
	const Dictionary boss = rules["boss"];
	state = number <= I(boss["weak_rounds"]) ? "weak" : "final_wait";
	Dictionary chosen;
	const Array slots = scene["slots"];
	if (state == "weak") {
		int64_t left = 0;
		for (int64_t n = 0; n < slots.size(); n++) {
			if (I(Dictionary(slots[n])["side"]) == 1) {
				left += 1;
			}
		}
		const int64_t right = slots.size() - left;
		chosen[(int64_t)rng->randi_range(0, int32_t(left - 1))] = true;
		chosen[(int64_t)rng->randi_range(int32_t(left), int32_t(left + right - 1))] = true;
	}
	const bool first = number == 1;
	for (int64_t index = 0; index < slots.size(); index++) {
		const Dictionary slot = slots[index];
		const bool weak = chosen.has(index);
		const int64_t hp = I(boss[first ? "first_hp" : "later_hp"]);
		const int64_t armor = I(boss[first ? "first_armor" : "later_armor"]);
		const Array pos = mb::pair(F(slot["x"]) - F(slot["side"]) * 220.0, F(slot["y"]));
		const double duration = first || !weak ? rng->randf_range(0.5, 1.1) : rng->randf_range(1.7, 2.2);
		Dictionary mouth = slot.duplicate(true);
		Dictionary m;
		m["pos"] = pos;
		m["home"] = mb::pair(F(slot["x"]), F(slot["y"]));
		m["hp"] = hp;
		m["maxhp"] = hp;
		m["armor"] = armor;
		m["weak"] = weak;
		m["action"] = "enter";
		m["action_at"] = time;
		m["duration"] = duration;
		m["origin"] = pos.duplicate();
		m["next_sync"] = time + 0.05;
		m["amplitude"] = rng->randf_range(10.0, 110.0);
		m["next_attack"] = mb::INF;
		m["dead"] = false;
		m["visible"] = true;
		mouth.merge(m, true);
		mouths[I(slot["id"])] = mouth;
		_emit("mouth_round", kv({ { "mouth", mouth.duplicate(true) }, { "initial", first } }));
	}
	Array targets;
	const Array ms = mouths.values();
	for (int64_t n = 0; n < ms.size(); n++) {
		const Dictionary mo = ms[n];
		if (truthy(mo["weak"])) {
			targets.push_back(mo["slot"]);
		}
	}
	_emit("round", kv({ { "number", number }, { "targets", targets } }));
	if (state == "final_wait") {
		deadline = time + _uniform(boss["final_wait_s"]);
	}
}

void CaveBossController::_body() {
	body_number += 1;
	state = "body";
	body_at = time;
	const double leg = F(D(rules, "boss")[body_number <= 3 ? "slow_leg_s" : "fast_leg_s"]);
	body_leg = leg;
	deadline = time + leg * (body_number == 5 ? 1.0 : 2.0);
	if (body_number <= 3) {
		const Array ms = mouths.values();
		for (int64_t n = 0; n < ms.size(); n++) {
			Dictionary mouth = ms[n];
			mouth.merge(kv({ { "action", "hidden" }, { "hp", (int64_t)0 }, { "visible", false } }), true);
			_emit("mouth_hide", kv({ { "id", I(mouth["id"]) } }));
		}
	} else if (_native() != nullptr) {
		const Array ms = mouths.values();
		for (int64_t n = 0; n < ms.size(); n++) {
			const Dictionary mouth = ms[n];
			if (truthy(mouth["visible"]) && !text_is(mouth["action"], "hidden") && !text_is(mouth["action"], "hide")) {
				_schedule_claw(mouth, body_number == 5 ? "final" : "fast", body_number - 3);
			}
		}
	}
	_emit("body_move", kv({ { "number", body_number }, { "up_s", leg }, { "down_s", body_number == 5 ? Variant() : Variant(leg) } }));
}

void CaveBossController::_phase() {
	const Dictionary r = rules["boss"];
	if (state == "intro" && time >= deadline) {
		_round(1);
	} else if (state == "weak" && _weak_all_dead()) {
		state = "transition";
		transition_at = time;
		deadline = time + F(r["last_weak_delay_s"]);
		_emit("weak_pair_defeated", kv({ { "number", weak_round } }));
	} else if (state == "transition" && time >= deadline) {
		_body();
	} else if (state == "body") {
		const double t = time - body_at;
		const double leg = body_leg;
		const Array a = scene["body_start"];
		const Array b = scene["body_top"];
		const double factor = t <= leg ? mb::minf(1.0, t / leg) : mb::maxf(0.0, 1.0 - (t - leg) / leg);
		body_pos = mb::pair(F(a[0]) + (F(b[0]) - F(a[0])) * factor, F(a[1]) + (F(b[1]) - F(a[1])) * factor);
		if (time >= deadline - 1e-9) {
			if (body_number <= 3) {
				body_pos = a.duplicate();
				_emit("body_return", kv({ { "number", body_number }, { "roars", _schedule_sink(body_number) } }));
				_round(body_number + 1);
				if (body_number == 2) {
					roller_started = true;
					next_roller = time + _uniform(D(rules, "roller")["first_delay_s"]);
				}
			} else if (body_number == 4) {
				state = "final_wait_2";
				body_pos = a.duplicate();
				deadline = time + _uniform(r["final_wait_after_sweep_s"]);
				_emit("body_return", kv({ { "number", (int64_t)4 }, { "roars", _schedule_sink(4) } }));
			} else {
				state = "death";
				death_at = time;
				deadline = time + F(r["death_s"]);
				_emit("death_start");
			}
		}
	} else if ((state == "final_wait" || state == "final_wait_2") && time >= deadline) {
		_body();
	} else if (state == "death") {
		const double progress = mb::minf(1.0, (time - death_at) / F(r["death_s"]));
		const Array a2 = scene["body_top"];
		const Array b2 = scene["body_start"];
		body_pos = mb::pair(F(a2[0]) + mb::sin(progress * 180.0) * 5.0, F(a2[1]) + (F(b2[1]) - F(a2[1])) * progress);
		if (time >= next_explosion) {
			next_explosion = time + 0.2;
			for (int n = 0; n < 4; n++) {
				const double x = F(body_pos[0]) + rng->randf_range(0.0, 400.0);
				const double y = F(body_pos[1]) + rng->randf_range(0.0, 500.0);
				_effect(mb::pair(x, y));
			}
			const Array ms = mouths.values();
			for (int64_t n = 0; n < ms.size(); n++) {
				const Array mp = Dictionary(ms[n])["pos"];
				const double x = F(mp[0]) + rng->randf_range(0.0, 160.0);
				const double y = F(mp[1]) + rng->randf_range(0.0, 120.0);
				_effect(mb::pair(x, y));
			}
			_emit("death_move", kv({ { "pos", body_pos.duplicate() } }));
		}
		if (time >= deadline) {
			state = "done";
			releases.clear();
			const Array list = actors.values();
			for (int64_t n = 0; n < list.size(); n++) {
				_remove(list[n]);
			}
			_emit("victory");
		}
	}
}

bool CaveBossController::_weak_all_dead() const {
	const Array ms = mouths.values();
	for (int64_t n = 0; n < ms.size(); n++) {
		const Dictionary mo = ms[n];
		if (truthy(mo["weak"]) && !truthy(mo["dead"])) {
			return false;
		}
	}
	return true;
}

void CaveBossController::_mouths() {
	const Dictionary r = rules["mouth"];
	const Array ms = mouths.values();
	for (int64_t n = 0; n < ms.size(); n++) {
		Dictionary mouth = ms[n];
		String action = mouth["action"];
		double elapsed = time - F(mouth["action_at"]);
		const Array home = mouth["home"];
		const double side = F(mouth["side"]);
		const bool r4 = text_is(mouth["slot"], "R4");
		if (state == "transition" && time - transition_at >= 2.5 && action != "hidden" && action != "hide") {
			mouth.merge(kv({ { "action", "hide" }, { "action_at", time }, { "origin", Array(mouth["pos"]).duplicate() }, { "duration", 0.5 } }), true);
			action = "hide";
			elapsed = 0.0;
		}
		if (action == "hidden") {
			continue;
		}
		if (action == "dying") {
			Array home_at = home.duplicate();
			if (r4) {
				home_at[1] = mb::minf(F(home_at[1]), _corner_y(160.0));
			}
			const double back_factor = mb::minf(1.0, elapsed / mb::maxf(0.05, F(mouth["duration"])));
			const Array o3 = mouth["origin"];
			mouth["pos"] = mb::pair(F(o3[0]) + (F(home_at[0]) - F(o3[0])) * back_factor, F(o3[1]) + (F(home_at[1]) - F(o3[1])) * back_factor);
			if (time >= F(mouth.get("next_fx", 0.0))) {
				mouth["next_fx"] = time + 0.2;
				const Array mp = mouth["pos"];
				const double x = F(mp[0]) + rng->randf_range(0.0, 150.0);
				const double y = F(mp[1]) + rng->randf_range(0.0, 120.0);
				_effect(mb::pair(x, y));
			}
			if (elapsed >= 2.0) {
				mouth.merge(kv({ { "action", "hide" }, { "action_at", time }, { "origin", Array(mouth["pos"]).duplicate() }, { "duration", 0.5 } }),
						true);
			}
		} else if (action == "enter" || action == "return" || action == "hide" || action == "windup") {
			Array target;
			if (action == "hide") {
				target = two(F(home[0]) - side * 220.0, home[1]);
			} else if (action == "windup") {
				target = two(F(home[0]) - side * 200.0, F(mouth["windup_y"]));
			} else {
				target = home.duplicate();
				if (r4) {
					target[1] = mb::minf(F(target[1]), _corner_y(160.0));
				}
			}
			const double factor = mb::minf(1.0, elapsed / F(mouth["duration"]));
			const Array o = mouth["origin"];
			mouth["pos"] = mb::pair(F(o[0]) + (F(target[0]) - F(o[0])) * factor, F(o[1]) + (F(target[1]) - F(o[1])) * factor);
			if (factor == 1.0) {
				if (action == "hide") {
					mouth.merge(kv({ { "action", "hidden" }, { "visible", false } }), true);
					_emit("mouth_hide", kv({ { "id", I(mouth["id"]) } }));
				} else if (action == "windup") {
					mouth.merge(kv({ { "action", "attack" }, { "action_at", time }, { "origin", Array(mouth["pos"]).duplicate() },
										{ "next_attack", time + _uniform(r["cooldown_s"]) } }),
							true);
					stats["attacks"] = I(stats["attacks"]) + 1;
					_emit("mouth_attack", kv({ { "id", I(mouth["id"]) }, { "slot", mouth["slot"] }, { "angle", mouth["angle"] } }));
				} else {
					mouth.merge(kv({ { "action", "idle" }, { "action_at", time } }), true);
					if (action == "enter") {
						mouth["next_attack"] = time + rng->randf_range(2.5, 4.0);
						_emit("mouth_active", kv({ { "mouth", mouth.duplicate(true) } }));
						if (_native() != nullptr) {
							_schedule_claw(mouth, "entry", weak_round);
						} else if (weak_round > 1 && rng->randf() < 0.65) {
							const int64_t count = rng->randi_range(1, 3);
							for (int64_t k = 0; k < count; k++) {
								const Array mp = mouth["pos"];
								_insect(mb::pair(F(mp[0]) + 85.0, F(mp[1]) + 65.0), I(mouth["id"]), side == 1.0 ? 0 : 180);
							}
						}
					}
				}
			}
		} else if (action == "idle") {
			mouth["pos"] = two(home[0], F(home[1]) + F(mouth["amplitude"]) * mb::sin(elapsed * Math::PI / 1.5));
			if (r4) {
				put(mouth["pos"], 1, mb::minf(F(Array(mouth["pos"])[1]), _corner_y(160.0)));
			}
			if (time >= F(mouth["next_attack"]) && state != "transition" && state != "death" && state != "done") {
				const double limit = F(r["angle_limit_deg"]);
				double angle = rng->randf() < 0.65 ? rng->randf_range(-10.0, 10.0) : rng->randf_range(-limit, limit);
				if (r4) {
					angle = -std::fabs(angle);
				}
				const double py = Array(mouth["pos"])[1];
				const double wy = r4 ? mb::minf(py, F(home[1]) - 100.0) : py;
				mouth.merge(kv({ { "action", "windup" }, { "action_at", time }, { "origin", Array(mouth["pos"]).duplicate() },
									{ "duration", F(r["windup_s"]) }, { "angle", angle }, { "windup_y", wy } }),
						true);
			}
		} else if (action == "attack") {
			const double accel_s = r["acceleration_s"];
			const double brake_s = r["braking_s"];
			const double peak = mb::minf(F(r["speed_px_s"]), F(r["accel_px_s2"]) * accel_s);
			double distance;
			if (elapsed <= accel_s) {
				distance = 0.5 * peak / accel_s * elapsed * elapsed;
			} else {
				const double t = mb::minf(brake_s, elapsed - accel_s);
				distance = 0.5 * peak * accel_s + peak * t - 0.5 * peak / brake_s * t * t;
			}
			const double rad = Math::deg_to_rad(F(mouth["angle"]));
			const Array o2 = mouth["origin"];
			mouth["pos"] = mb::pair(F(o2[0]) + side * mb::cos(rad) * distance, F(o2[1]) + mb::sin(rad) * distance);
			if (elapsed >= accel_s + brake_s) {
				mouth.merge(kv({ { "action", "return" }, { "action_at", time }, { "origin", Array(mouth["pos"]).duplicate() },
									{ "duration", F(r["return_s"]) } }),
						true);
			}
		}
		if (r4 && !text_is(mouth["action"], "hidden") && !text_is(mouth["action"], "hide")) {
			const double x = Array(mouth["pos"])[0];
			const Dictionary safe = scene["right_corner"];
			if (x < F(safe["x"]) + F(safe["width"]) && x + 220.0 > F(safe["x"])) {
				put(mouth["pos"], 1, mb::minf(F(Array(mouth["pos"])[1]), _corner_y(160.0)));
			}
		}
		if (time >= F(mouth["next_sync"])) {
			mouth["next_sync"] = time + 0.05;
			_emit("mouth_move", kv({ { "id", I(mouth["id"]) }, { "pos", Array(mouth["pos"]).duplicate() } }));
		}
	}
}

double CaveBossController::_corner_y(double height) const {
	const Dictionary p = scene["right_corner"];
	return F(p["floor_y"]) - F(p["clearance"]) - height;
}

Array CaveBossController::chain_positions(const Dictionary &mouth) const {
	const Array home = mouth["home"];
	const Array target = mouth["pos"];
	Array rows;
	for (int64_t percentage : { 18, 36, 54, 72, 90 }) {
		const double k = double(percentage) / 100.0;
		const double x = F(home[0]) * (1.0 - k) + (F(target[0]) + 30.0) * k;
		double y = F(home[1]) * (1.0 - k) + F(target[1]) * k;
		if (text_is(mouth["slot"], "R4")) {
			y = mb::minf(y, _corner_y(160.0));
		}
		rows.push_back(mb::pair(x, y));
	}
	return rows;
}

CaveBossKernel *CaveBossController::_native() {
	if (!kernel_checked) {
		kernel_checked = true;
		kernel.instantiate();
		kernel->set_solids(solids);
		kernel->seed(rng->get_seed());
	}
	return kernel.ptr();
}

int64_t CaveBossController::_schedule_sink(int64_t rise) {
	CaveBossKernel *k = _native();
	const Array roars = k->sink_release(rise);
	for (int64_t n = 0; n < roars.size(); n++) {
		const Dictionary roar = roars[n];
		releases.push_back(three(time + F(roar["at"]), "roar", roar["flies"]));
	}
	return roars.size();
}

void CaveBossController::_schedule_claw(const Dictionary &mouth, const char *kind, int64_t number) {
	const double delay = _native()->claw_release(kind, number);
	if (delay >= 0.0) {
		releases.push_back(three(time + delay, "claw", I(mouth["id"])));
	}
}

void CaveBossController::_releases() {
	if (releases.is_empty()) {
		return;
	}
	Array due, keep;
	for (int64_t n = 0; n < releases.size(); n++) {
		const Array r = releases[n];
		if (time >= F(r[0])) {
			due.push_back(r);
		}
	}
	if (due.is_empty()) {
		return;
	}
	for (int64_t n = 0; n < releases.size(); n++) {
		const Array r = releases[n];
		if (time < F(r[0])) {
			keep.push_back(r);
		}
	}
	releases = keep;
	for (int64_t n = 0; n < due.size(); n++) {
		const Array r = due[n];
		if (text_is(r[1], "roar")) {
			stats["roars"] = I(stats["roars"]) + 1;
			_emit("body_roar");
			const Array flies = r[2];
			for (int64_t m = 0; m < flies.size(); m++) {
				const Array at = flies[m];
				if (!is_null(_insect(mb::pair(F(at[0]), F(at[1])), I(scene["boss_id"]), 270))) {
					stats["roar_flies"] = I(stats["roar_flies"]) + 1;
				}
			}
		} else {
			const Variant mv = mouths.get(r[2], Variant());
			if (is_null(mv)) {
				continue;
			}
			const Dictionary mouth = mv;
			if (!truthy(mouth["visible"]) || text_is(mouth["action"], "hidden") || text_is(mouth["action"], "hide")) {
				continue;
			}
			const double side = F(mouth["side"]);
			const Array mp = mouth["pos"];
			const Array tip = mb::pair(F(mp[0]) + (side == 1.0 ? 220.0 : 0.0), F(mp[1]) + 80.0);
			if (!is_null(_insect(tip, I(mouth["id"]), side == 1.0 ? 0 : 180))) {
				stats["claw_flies"] = I(stats["claw_flies"]) + 1;
			}
		}
	}
}

void CaveBossController::_spawn_hives() {
	const Dictionary r = rules["hive"];
	Array anchors = Array(scene["hive_anchors"]).duplicate();
	// CaveBossMission._shuffle
	for (int64_t i = anchors.size() - 1; i > 0; i--) {
		const int64_t j = rng->randi_range(0, int32_t(i));
		const Variant t = anchors[i];
		anchors[i] = anchors[j];
		anchors[j] = t;
	}
	const Variant cv = r["count"];
	const int64_t count = cv.get_type() == Variant::ARRAY ? (int64_t)rng->randi_range(int32_t(I(Array(cv)[0])), int32_t(I(Array(cv)[1]))) : I(cv);
	const Array chosen = anchors.slice(0, count);
	for (int64_t n = 0; n < chosen.size(); n++) {
		const Dictionary anchor = chosen[n];
		Dictionary row = _new("hive", String(anchor["vid"]), mb::pair(F(anchor["x"]), F(anchor["y"])), kv({ { "facing", I(anchor["facing"]) } }));
		row["next_spawn"] = time + _uniform(r["first_spawn_s"]);
	}
	hives_spawned = true;
}

Variant CaveBossController::_insect(const Array &pos, int64_t parent, int64_t facing) {
	const Dictionary r = rules["insect"];
	int64_t count = 0;
	const Array list = actors.values();
	for (int64_t n = 0; n < list.size(); n++) {
		if (text_is(Dictionary(list[n])["kind"], "insect")) {
			count += 1;
		}
	}
	if (count >= I(r["cap"])) {
		return Variant();
	}
	const double h0 = mb::cos(Math::deg_to_rad(double(facing))), h1 = mb::sin(Math::deg_to_rad(double(facing)));
	const Array heading = mb::pair(h0, h1);
	const Array origin = pos.duplicate();
	Variant at;
	for (int64_t distance = 0; distance < 260; distance += 4) {
		const double cx = F(origin[0]) + h0 * double(distance), cy = F(origin[1]) + h1 * double(distance);
		bool blocked = false;
		const Array box = mb::quad(cx, cy, 48.0, 30.0);
		for (int64_t m = 0; m < solids.size(); m++) {
			if (overlap(box, solids[m])) {
				blocked = true;
				break;
			}
		}
		if (!blocked) {
			at = mb::pair(cx, cy);
			break;
		}
	}
	if (is_null(at)) {
		return Variant();
	}
	Dictionary fields;
	fields["parent"] = parent;
	fields["facing"] = facing;
	fields["pulse"] = "launch";
	fields["pulse_at"] = time;
	fields["duration"] = 0.5;
	fields["target"] = Variant();
	fields["direction"] = rng->randi_range(0, 1) == 0 ? (int64_t)-1 : (int64_t)1;
	Dictionary row = _new("insect", "cave.lworm", at, fields);
	row["heading"] = heading;
	if (actors.has(parent)) {
		Dictionary(Dictionary(actors[parent])["children"])[row["id"]] = true;
	}
	stats["insects"] = I(stats["insects"]) + 1;
	return row;
}

void CaveBossController::_fly(Dictionary row, double dt) {
	CaveBossKernel *k = _native();
	if (k->fly(row, dt, time, players, rules["insect"])) {
		_emit("insect_dart", kv({ { "id", I(row["id"]) } }));
	}
}

void CaveBossController::_ball(Dictionary row, double dt) {
	if (text_is(row["kind"], "roller")) {
		_roller(row, dt);
		return;
	}
	const Dictionary r = rules["acid"];
	const Array pos = row["pos"];
	const Array size = row["size"];
	const Array vel = row["vel"];
	const double x = pos[0];
	const double y = pos[1];
	const double w = size[0];
	const double h = size[1];
	double vx = vel[0];
	double vy = vel[1];
	vy = mb::minf(F(r.get("terminal_px_s", 850.0)), vy + F(r.get("gravity_px_s2", 900.0)) * dt);
	double nx = x + vx * dt;
	double ny = y + vy * dt;
	for (int64_t n = 0; n < solids.size(); n++) {
		const Array s = solids[n];
		const double bx = s[0], by = s[1], bw = s[2], bh = s[3];
		if (!(y < by + bh && y + h > by)) {
			continue;
		}
		if (vx > 0.0 && x + w <= bx + 0.1 && nx + w >= bx) {
			nx = bx - w;
			vx = -std::fabs(vx);
		} else if (vx < 0.0 && x >= bx + bw - 0.1 && nx <= bx + bw) {
			nx = bx + bw;
			vx = std::fabs(vx);
		}
	}
	Variant surface;
	if (vy >= 0.0) {
		bool any = false;
		double b0 = 0, b1 = 0, b2 = 0;
		for (int64_t n = 0; n < surfaces.size(); n++) {
			const Array s2 = surfaces[n];
			const double s0 = s2[0], s1 = s2[1], sw = s2[2];
			if (nx < s0 + sw && nx + w > s0 && y + h <= s1 + 0.1 && ny + h >= s1) {
				if (!any || s1 < b0 || (s1 == b0 && s0 < b1)) {
					any = true;
					b0 = s1;
					b1 = s0;
					b2 = sw;
				}
			}
		}
		if (any) {
			ny = b0 - h;
			vy = 0.0;
			Array sf;
			sf.push_back(b1);
			sf.push_back(b0);
			sf.push_back(b2);
			surface = sf;
		}
	} else {
		double ceiling = -mb::INF;
		for (int64_t n = 0; n < solids.size(); n++) {
			const Array s3 = solids[n];
			const double s0 = s3[0], s1 = s3[1], sw = s3[2], sh = s3[3];
			if (nx < s0 + sw && nx + w > s0 && y >= s1 + sh - 0.1 && ny <= s1 + sh) {
				ceiling = mb::maxf(ceiling, s1 + sh);
			}
		}
		if (ceiling > -mb::INF) {
			ny = ceiling;
			vy = 0.0;
		}
	}
	row["pos"] = mb::pair(nx, ny);
	row["vel"] = mb::pair(vx, vy);
	if (!is_null(surface)) {
		_pools(row, surface);
		_remove(row);
	} else if (ny > 1750.0) {
		_remove(row);
	}
}

Dictionary CaveBossController::_spawn_roller(const Array &pos) {
	const Dictionary r = rules["roller"];
	const double speed = _uniform(r["horizontal_px_s_range"]);
	return _new("roller", "cave.rollersnake", mb::pair(F(pos[0]), F(pos[1])),
			kv({ { "roll_speed", speed }, { "roll_direction", (int64_t)-1 }, { "initial_velocity", mb::pair(-speed, F(r["terminal_px_s"])) } }));
}

void CaveBossController::_roller(Dictionary row, double dt) {
	const Dictionary r = rules["roller"];
	const Array vel0 = row["vel"];
	double vx = vel0[0];
	double vy = vel0[1];
	const double g = r["gravity_px_s2"];
	const double cap = r["terminal_px_s"];
	if (!row.has("roll_speed")) {
		row["roll_speed"] = vx != 0.0 ? std::fabs(vx) : F(r["roll_px_s"]);
	}
	const double speed = row["roll_speed"];
	const double direction = vx < 0.0 ? -1.0 : (vx > 0.0 ? 1.0 : F(row.get("roll_direction", (int64_t)-1)));
	vx = direction * speed;
	double remaining = dt;
	double elapsed = 0.0;
	for (int n = 0; n < 8; n++) {
		if (remaining < 1e-9) {
			break;
		}
		const Array start = Array(row["pos"]).duplicate();
		const Array size = row["size"];
		const double accel_time = mb::minf(remaining, mb::maxf(0.0, (cap - vy) / g));
		const double dy = vy * accel_time + 0.5 * g * accel_time * accel_time + cap * (remaining - accel_time);
		const Array end = mb::pair(F(start[0]) + vx * remaining, F(start[1]) + dy);
		Variant hit;
		const Array broad = mb::quad(mb::minf(F(start[0]), F(end[0])), mb::minf(F(start[1]), F(end[1])), std::fabs(F(end[0]) - F(start[0])) + F(size[0]),
				std::fabs(dy) + F(size[1]));
		for (int pass_i = 0; pass_i < 2; pass_i++) {
			const bool platform = pass_i == 1;
			const Array &list = platform ? ledges : solids;
			for (int64_t m = 0; m < list.size(); m++) {
				const Array rect = list[m];
				if (!overlap(broad, rect)) {
					continue;
				}
				const Variant result = roller_contact(start, end, size, rect, platform);
				if (!is_null(result) && (is_null(hit) || F(Array(result)[0]) < F(Array(hit)[0]))) {
					hit = three(Array(result)[0], Array(result)[1], platform);
				}
			}
		}
		if (is_null(hit)) {
			row["pos"] = end;
			vy = mb::minf(cap, vy + g * remaining);
			elapsed += remaining;
			remaining = 0.0;
			break;
		}
		const Array ha = hit;
		const double fraction = ha[0];
		const Array normal = ha[1];
		const double used = remaining * fraction;
		row["pos"] = mb::pair(F(start[0]) + (F(end[0]) - F(start[0])) * fraction + F(normal[0]) * 0.01,
				F(start[1]) + (F(end[1]) - F(start[1])) * fraction + F(normal[1]) * 0.01);
		vy = mb::minf(cap, vy + g * used);
		if (I(normal[0]) != 0) {
			vx = -vx;
		}
		if (I(normal[1]) < 0) {
			vy = -F(r["rebound_px_s"]);
		} else if (I(normal[1]) > 0) {
			vy = std::fabs(vy);
		}
		elapsed += used;
		remaining -= used;
		row["vel"] = mb::pair(vx, vy);
		const double contact_time = time - dt + elapsed;
		{
			Dictionary e;
			e["kind"] = "roller_contact";
			e["at"] = contact_time;
			e["id"] = I(row["id"]);
			e["normal"] = normal.duplicate();
			e["surface"] = truthy(ha[2]) ? "platform" : "wall";
			e["speed"] = speed;
			e["actor"] = row.duplicate();
			events.push_back(e);
		}
		{
			Dictionary e;
			e["kind"] = "actor_move";
			e["at"] = contact_time;
			e["actor"] = row.duplicate();
			events.push_back(e);
		}
		if (contact_time >= F(row.get("next_roll_sound", 0.0))) {
			row["next_roll_sound"] = contact_time + F(r["roll_sound_period_s"]);
			Dictionary e;
			e["kind"] = "roller_roll";
			e["at"] = contact_time;
			e["id"] = I(row["id"]);
			events.push_back(e);
		}
	}
	row["vel"] = mb::pair(vx, vy);
	row["roll_direction"] = vx < 0.0 ? (int64_t)-1 : (int64_t)1;
	const Array mouth = mb::quad(F(body_pos[0]) + 40.0, F(body_pos[1]) + 10.0, 396.0, 115.0);
	const Array pos = row["pos"];
	const Array size = row["size"];
	if (vy > 0.0 && overlap(mb::quad(F(pos[0]), F(pos[1]), F(size[0]), F(size[1])), mouth)) {
		_consume_roller(row);
	} else if (F(pos[1]) > 1750.0) {
		_remove(row);
	}
}

void CaveBossController::_consume_roller(Dictionary row) {
	if (retired.has(row["id"])) {
		return;
	}
	stats["consumed"] = I(stats["consumed"]) + 1;
	const Array origin = mb::pair(F(Array(row["pos"])[0]) + 3.0, F(body_pos[1]) + 22.0);
	_remove(row);
	_emit("roller_consumed", kv({ { "id", I(row["id"]) }, { "pos", origin } }));
	const Array counts = D(rules, "acid")["spray_count"];
	const int64_t count = rng->randi_range(int32_t(I(counts[0])), int32_t(I(counts[1])));
	for (int64_t n = 0; n < count; n++) {
		Dictionary spray = _new("spray", "cave.acidspray", origin);
		const double vx = rng->randf_range(-260.0, 260.0);
		const double vy = rng->randf_range(-740.0, -530.0);
		spray["vel"] = mb::pair(vx, vy);
		stats["sprays"] = I(stats["sprays"]) + 1;
	}
}

void CaveBossController::_pools(Dictionary row, const Variant &surface) {
	const Array pos = row["pos"];
	const Array s = !is_null(surface) ? Array(surface) : three(F(pos[0]) - 80.0, F(pos[1]) + F(Array(row["size"])[1]), 180.0);
	const double bx = s[0];
	const double top = s[1];
	const double bw = s[2];
	const Array counts = D(rules, "acid")["pool_count"];
	const int64_t count = rng->randi_range(int32_t(I(counts[0])), int32_t(I(counts[1])));
	for (int64_t i = 0; i < count; i++) {
		const double x = mb::minf(bx + bw - 16.0, mb::maxf(bx, F(pos[0]) + (double(i) - double(count - 1) / 2.0) * 18.0));
		_new("pool", "cave.acidpool", mb::pair(x, top - 16.0));
		stats["pools"] = I(stats["pools"]) + 1;
	}
}

void CaveBossController::_actors(double dt) {
	if (!hives_spawned && time >= hives_due) {
		_spawn_hives();
	}
	if (time >= next_roller) {
		next_roller = time + _uniform(D(rules, "roller")["spawn_interval_s"]);
		int64_t rollers = 0;
		const Array list = actors.values();
		for (int64_t n = 0; n < list.size(); n++) {
			if (text_is(Dictionary(list[n])["kind"], "roller")) {
				rollers += 1;
			}
		}
		if (rollers < I(D(rules, "roller")["cap"])) {
			const Array spawns = scene["roller_spawns"];
			_spawn_roller(spawns[rng->randi_range(0, int32_t(spawns.size() - 1))]);
			stats["rollers"] = I(stats["rollers"]) + 1;
		}
	}
	const Array list = actors.values();
	for (int64_t n = 0; n < list.size(); n++) {
		Dictionary row = list[n];
		if (!actors.has(row["id"])) {
			continue;
		}
		if (time >= F(row["expiry"])) {
			_remove(row, "LIFETIME");
			continue;
		}
		const String kind = row["kind"];
		if (kind == "hive") {
			if (time >= F(row["next_spawn"])) {
				row["next_spawn"] = time + _uniform(D(rules, "hive")["spawn_interval_s"]);
				if (Dictionary(row["children"]).size() < I(D(rules, "hive")["cap"])) {
					const double angle = Math::deg_to_rad(F(row["facing"]));
					const Array rp = row["pos"];
					_insect(mb::pair(F(rp[0]) + 8.0 + mb::cos(angle) * 28.0, F(rp[1]) + 17.0 + mb::sin(angle) * 28.0), I(row["id"]),
							I(row["facing"]));
				}
			}
		} else if (kind == "insect") {
			_fly(row, dt);
		} else if (kind == "roller" || kind == "spray") {
			_ball(row, dt);
		}
		if (actors.has(row["id"]) && (kind == "insect" || kind == "roller" || kind == "spray") && time >= F(row["next_sync"])) {
			row["next_sync"] = time + 0.05;
			_emit("actor_move", kv({ { "actor", row.duplicate() } }));
		}
	}
}

Array CaveBossController::add_damage(double value, int64_t objid, const Variant &) {
	if (value <= 0.0 || state == "death" || state == "done" || state == "waiting") {
		return Array();
	}
	const Variant mv = mouths.get(objid, Variant());
	if (!is_null(mv)) {
		Dictionary mouth = mv;
		if (state != "weak" || !truthy(mouth["weak"]) || truthy(mouth["dead"]) || text_is(mouth["action"], "enter")) {
			return Array();
		}
		mouth["hp"] = mb::maxi(0, I(mouth["hp"]) - int64_t(value));
		_emit("mouth_hp", kv({ { "id", objid }, { "hp", mouth["hp"] } }));
		if (I(mouth["hp"]) == 0) {
			double back = F(D(rules, "mouth")["return_s"]);
			if (text_is(mouth["action"], "return")) {
				back = mb::maxf(0.05, F(mouth["duration"]) - (time - F(mouth["action_at"])));
			}
			mouth.merge(kv({ { "dead", true }, { "action", "dying" }, { "action_at", time }, { "next_fx", time },
								{ "origin", Array(mouth["pos"]).duplicate() }, { "duration", back } }),
					true);
			_emit("mouth_defeated", kv({ { "id", objid }, { "slot", mouth["slot"] } }));
		}
		return drain();
	}
	const Variant rv = actors.get(objid, Variant());
	if (!is_null(rv)) {
		Dictionary row = rv;
		if (!is_null(row.get("hp", Variant()))) {
			row["hp"] = mb::maxi(0, I(row["hp"]) - int64_t(value));
			_emit("actor_hp", kv({ { "id", objid }, { "hp", row["hp"] } }));
			if (I(row["hp"]) == 0) {
				_remove(row, "HITPOINTS");
			}
		}
	}
	return drain();
}

Array CaveBossController::native_destroy(int64_t objid, int64_t reason) {
	const Variant rv = actors.get(objid, Variant());
	if (is_null(rv)) {
		return Array();
	}
	Dictionary row = rv;
	if (text_is(row["kind"], "roller") && reason == 5) {
		_remove(row, "INTERNAL", true);
		const Array vel = row["vel"];
		const Variant roll_speed = row.get("roll_speed", std::fabs(F(vel[0])));
		const Variant roll_direction = row.get("roll_direction", (int64_t)-1);
		Dictionary fresh = _new("roller", String(row["vid"]), row["pos"],
				kv({ { "initial_velocity", row["vel"] }, { "roll_speed", roll_speed }, { "roll_direction", roll_direction } }));
		fresh["hp"] = row["hp"];
		_emit("actor_hp", kv({ { "id", I(fresh["id"]) }, { "hp", fresh["hp"] } }));
	} else if (text_is(row["kind"], "spray") && reason == 5) {
		_pools(row);
		_remove(row, "INTERNAL", true);
	} else if (!text_is(row["kind"], "hive") || reason == 2) {
		_remove(row, reason == 2 ? "HITPOINTS" : "INTERNAL", true);
	}
	return drain();
}

Array CaveBossController::step(double dt) {
	if (state == "waiting") {
		return drain();
	}
	const double end = time + dt;
	while (time < end - 1e-9) {
		const double sub = mb::minf(1.0 / 60.0, end - time);
		time += sub;
		if (state != "done") {
			_phase();
			if (state != "done") {
				_mouths();
				_releases();
				_actors(sub);
			}
		}
	}
	return drain();
}

Dictionary CaveBossController::status() const {
	Dictionary counts;
	const Array list = actors.values();
	for (int64_t n = 0; n < list.size(); n++) {
		const Variant kind = Dictionary(list[n])["kind"];
		counts[kind] = I(counts.get(kind, (int64_t)0)) + 1;
	}
	Dictionary hp;
	Array targets;
	const Array keys = mouths.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Dictionary mo = mouths[keys[n]];
		hp[keys[n]] = mo["hp"];
		if (truthy(mo["weak"])) {
			targets.push_back(keys[n]);
		}
	}
	return kv({ { "time", time }, { "state", state }, { "weak_round", weak_round }, { "body_number", body_number }, { "body_pos", body_pos.duplicate() },
			{ "mouth_hp", hp }, { "targets", targets }, { "actors", counts }, { "stats", stats.duplicate() } });
}

void CaveBossController::_bind_methods() {
	ClassDB::bind_static_method("CaveBossController", D_METHOD("overlap", "a", "b"), &CaveBossController::overlap);
	ClassDB::bind_static_method("CaveBossController", D_METHOD("sweep_box", "start", "end", "size", "wall"), &CaveBossController::sweep_box);
	ClassDB::bind_static_method("CaveBossController", D_METHOD("roller_contact", "start", "end", "size", "rect", "platform"),
			&CaveBossController::roller_contact, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("setup", "scene", "entities", "dynamic_templates", "solids", "ledges", "surfaces", "seed", "players_script"),
			&CaveBossController::setup);
	ClassDB::bind_method(D_METHOD("emit", "kind", "values"), &CaveBossController::emit, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("drain"), &CaveBossController::drain);
	ClassDB::bind_method(D_METHOD("set_players", "all"), &CaveBossController::set_players);
	ClassDB::bind_method(D_METHOD("start"), &CaveBossController::start);
	ClassDB::bind_method(D_METHOD("chain_positions", "mouth"), &CaveBossController::chain_positions);
	ClassDB::bind_method(D_METHOD("add_damage", "value", "objid", "player_id"), &CaveBossController::add_damage, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("native_destroy", "objid", "reason"), &CaveBossController::native_destroy);
	ClassDB::bind_method(D_METHOD("step", "dt"), &CaveBossController::step);
	ClassDB::bind_method(D_METHOD("status"), &CaveBossController::status);
	MB_BIND(CaveBossController, DICTIONARY, scene)
	MB_BIND(CaveBossController, DICTIONARY, rules)
	MB_BIND(CaveBossController, OBJECT, rng)
	MB_BIND(CaveBossController, FLOAT, time)
	MB_BIND(CaveBossController, STRING, state)
	MB_BIND(CaveBossController, DICTIONARY, players)
	MB_BIND(CaveBossController, ARRAY, events)
	MB_BIND(CaveBossController, INT, weak_round)
	MB_BIND(CaveBossController, INT, body_number)
	MB_BIND(CaveBossController, FLOAT, deadline)
	MB_BIND(CaveBossController, ARRAY, body_pos)
	MB_BIND(CaveBossController, FLOAT, body_at)
	MB_BIND(CaveBossController, FLOAT, body_leg)
	MB_BIND(CaveBossController, FLOAT, transition_at)
	MB_BIND(CaveBossController, FLOAT, death_at)
	MB_BIND(CaveBossController, DICTIONARY, mouths)
	MB_BIND(CaveBossController, DICTIONARY, actors)
	MB_BIND(CaveBossController, DICTIONARY, retired)
	MB_BIND(CaveBossController, INT, _next_id)
	MB_BIND(CaveBossController, FLOAT, hives_due)
	MB_BIND(CaveBossController, BOOL, hives_spawned)
	MB_BIND(CaveBossController, FLOAT, next_roller)
	MB_BIND(CaveBossController, FLOAT, next_explosion)
	MB_BIND(CaveBossController, BOOL, roller_started)
	MB_BIND(CaveBossController, DICTIONARY, stats)
	MB_BIND(CaveBossController, ARRAY, releases)
}
