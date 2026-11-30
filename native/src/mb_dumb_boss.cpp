// DumbBossMission.Controller (game/scripts/missions/dumb_boss.gd) in native
// code: lane MB module MB10. See mb_dumb_boss.h. Each function follows the
// script's of the same name, statement for statement (r4's units: mPixel
// and seconds); the script's emit merges without a copy, so events share
// what the script's share.

#include "mb_dumb_boss.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

namespace {

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline bool is_null(const Variant &v) { return v.get_type() == Variant::NIL; }
inline bool truthy(const Variant &v) { return v.booleanize(); }
inline int64_t roundi(double v) { return int64_t(std::round(v)); }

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
Dictionary gd(const Dictionary &d, const char *k) { return d.get(k, Dictionary()); }
Array A(const Dictionary &d, const char *k) { return d[k]; }

} // namespace

DumbBossController::DumbBossController() {
	rng.instantiate();
	state = "waiting";
	stage = 1;
	spawn_interval = 1.0;
	cycle_stage = 1;
	next_eye_plan_at = mb::INF;
}

Array DumbBossController::motion_position(const Array &start, const Dictionary &move, double elapsed) {
	if (move.is_empty()) {
		return start.duplicate();
	}
	Array fallback;
	if (move.has("to")) {
		fallback.push_back(move["to"]);
	}
	const Array points = gd(move, "waypoint").get("points", fallback);
	Array position = start.duplicate();
	double remaining = mb::maxf(0.0, elapsed);
	for (int64_t n = 0; n < points.size(); n++) {
		const Dictionary point = points[n];
		const Array end = mb::pair(F(point.get("xmp", position[0])), F(point.get("ymp", position[1])));
		const double seconds = mb::maxf(0.0, F(point.get("dt", (int64_t)0)) / 1000.0);
		if (seconds > 0.0 && remaining < seconds) {
			const double f = remaining / seconds;
			return mb::pair(F(position[0]) + (F(end[0]) - F(position[0])) * f, F(position[1]) + (F(end[1]) - F(position[1])) * f);
		}
		position = end;
		remaining -= seconds;
	}
	return position;
}

Variant DumbBossController::boss_eye_frame(const Dictionary &b, double dx, double dy) {
	if (dx == 0.0 && dy == 0.0) {
		return Variant();
	}
	const double ang = Math::fposmod(Math::rad_to_deg(std::atan2(dy, dx)), 360.0);
	const Array sectors = b["BOSS_EYE_SECTORS"];
	const Dictionary frames = b["BOSS_EYE_FRAMES"];
	for (int64_t n = 0; n < sectors.size(); n++) {
		const Array row = sectors[n];
		if (ang < F(row[0])) {
			return frames[row[1]];
		}
	}
	return frames["E"];
}

Array DumbBossController::list_of(const Variant &value, const Array &fallback) {
	Array rows;
	if (value.get_type() == Variant::ARRAY) {
		const Array v = value;
		for (int64_t n = 0; n < v.size(); n++) {
			rows.push_back(F(v[n]));
		}
	}
	while (rows.size() < fallback.size()) {
		rows.push_back(F(fallback[rows.size()]));
	}
	return rows;
}

void DumbBossController::setup(const Dictionary &p_b, const Dictionary &behaviour, const Dictionary &wave_timing, const Dictionary &p_programs,
		const Dictionary &p_animations, int64_t p_boss_id, int64_t p_seed, const Callable &p_weighted_pick) {
	B = p_b;
	programs = p_programs;
	animations = p_animations;
	boss_id = p_boss_id;
	weighted_pick = p_weighted_pick;
	rng->set_seed(p_seed);
	const Dictionary boss = gd(behaviour, "boss");
	const Array stages = boss.get("stages", Array());
	for (int64_t n = 0; n < stages.size(); n++) {
		gates.push_back(I(A(B, "STAGE_GATES")[0]));
	}
	if (gates.is_empty()) {
		gates = A(B, "STAGE_GATES").duplicate();
	}
	attack_windows = A(B, "ATTACK_WINDOW_S").duplicate();
	wave_windows = list_of(wave_timing.get("nominal_rear_hold_s", Variant()), B["WAVE_WINDOW_S"]).slice(0, 4);
	wave_spawns = list_of(boss.get("wave_spawns_by_stage", Variant()), B["WAVE_SPAWNS"]);
	const Dictionary spawns = gd(gd(behaviour, "wave"), "spawns_per_region");
	const Array names = Dictionary(B["REGIONS"]).keys();
	for (int64_t n = 0; n < names.size(); n++) {
		double w = F(spawns.get(names[n], 1.0));
		if (w == 0.0) {
			w = 1.0;
		}
		regions.push_back(kv({ { "name", names[n] }, { "weight", w } }));
	}
	const Array top = B["ARENA_TOP"];
	motion_start = Array();
	for (int64_t n = 0; n < top.size(); n++) {
		motion_start.push_back(F(top[n]));
	}
}

Array DumbBossController::begin() {
	if (state != "waiting") {
		return Array();
	}
	_enter("intro");
	_emit("heavy_create");
	return _drain();
}

void DumbBossController::_emit(const char *kind, const Dictionary &values) {
	Dictionary e;
	e["kind"] = kind;
	e["at"] = time;
	e.merge(values, true);
	pending.push_back(e);
}

void DumbBossController::emit(const String &kind, const Dictionary &values) {
	Dictionary e;
	e["kind"] = kind;
	e["at"] = time;
	e.merge(values, true);
	pending.push_back(e);
}

void DumbBossController::npc_died(int64_t objid) {
	if (state == "intro" && !is_null(heavy_id) && objid == I(heavy_id)) {
		_emit("heavy_down", kv({ { "objid", objid } }));
		_enter("opening");
	}
}

bool DumbBossController::add_damage(double value, int64_t objid) {
	if (objid != boss_id || !vulnerable()) {
		return false;
	}
	if (!std::isfinite(value) || value <= 0.0) {
		return false;
	}
	stage_damage += value;
	total_damage += value;
	return true;
}

bool DumbBossController::vulnerable() const {
	return (state == "descend" || state == "attack" || state == "recall_pause" || state == "recall") && boss_spawned;
}

bool DumbBossController::armored() const {
	return stage <= 2;
}

double DumbBossController::gate() const {
	return F(gates[mb::mini(stage, gates.size()) - 1]);
}

Array DumbBossController::position() const {
	return motion_position(motion_start, motion, time - motion_epoch);
}

void DumbBossController::_enter(const String &s) {
	state = s;
	state_at = time;
	state_until = mb::INF;
	if (s == "opening") {
		state_until = time + 0.45;
	} else if (s == "birth") {
		_emit("boss_create");
		boss_spawned = true;
		state_until = time + 0.45;
	} else if (s == "descend") {
		stage_damage = 0.0;
		_emit("boss_show");
		const double duration = F(A(B, "TRANSIT_BY_STAGE")[cycle_stage - 1]);
		_emit_move(B["ARENA_CENTER"], duration);
		state_until = time + duration;
	} else if (s == "attack") {
		slow_reveal_move = pending_stage && stage == 3;
		planned_grid_point = Variant();
		next_eye_plan_at = mb::INF;
		if (pending_stage) {
			_emit("stage", kv({ { "index", stage }, { "armor", armored() } }));
			pending_stage = false;
		}
		cycle_stage = stage;
		state_until = time + F(attack_windows[stage - 1]);
		next_move_at = time + (slow_reveal_move ? 0.57 : 1.2);
		volleys = Dictionary();
		const Dictionary first = B["CHANNEL_FIRST_S"];
		next_volley = kv({ { "laser", time + F(first["laser"]) } });
		if (stage >= 3) {
			next_volley["drop"] = time + F(first["drop"]);
			next_volley["lob"] = time + F(first["lob"]);
		}
	} else if (s == "recall_pause") {
		next_eye_plan_at = mb::INF;
		planned_grid_point = Variant();
		motion_start = position();
		motion = Dictionary();
		motion_epoch = time;
		volleys = Dictionary();
		_emit("boss_move", kv({ { "move", Dictionary() }, { "to", Dictionary() } }));
		state_until = time + (stage == 5 ? 1.32 : 1.8);
	} else if (s == "recall") {
		const Array target = B["ARENA_RECALL"];
		const Array current = position();
		const double distance = mb::vlength(F(target[0]) - F(current[0]), F(target[1]) - F(current[1]));
		const double duration2 = mb::maxf(0.05, distance / F(A(B, "GRID_CRUISE_SPEED")[cycle_stage - 1]));
		_emit_move(target, duration2);
		state_until = time + duration2;
	} else if (s == "ascend" || s == "wave_ascend") {
		const double duration3 = F(A(B, "TRANSIT_BY_STAGE")[cycle_stage - 1]);
		_emit_move(B["ARENA_TOP"], duration3);
		state_until = time + duration3;
	} else if (s == "wave_descend") {
		_emit("boss_hide");
		const double duration4 = F(A(B, "TRANSIT_BY_STAGE")[cycle_stage - 1]);
		_emit_move(B["ARENA_CENTER"], duration4);
		state_until = time + duration4;
	} else if (s == "wave") {
		waves += 1;
		const int64_t slot = mb::mini(cycle_stage - 1, 3);
		const double window = F(wave_windows[slot]);
		spawn_interval = F(A(B, "WAVE_INTERVALS_S")[slot]);
		wave_heavies = 0;
		spawns_left = mb::maxi(1, I(wave_spawns[slot]));
		next_spawn_at = time + F(B["WAVE_FIRST_FLASH_S"]);
		state_until = time + window;
	} else if (s == "death") {
		_emit("boss_defeated");
		const Dictionary death = gd(gd(programs, "programs"), "death");
		state_until = time + F(death.get("duration_s", 6.0));
	} else if (s == "done") {
		state_until = time;
		finished = true;
	}
}

void DumbBossController::_emit_move(const Array &point, double duration, bool eased, bool eye, double cruise_speed) {
	const Array start = position();
	move_target = two(I(point[0]), I(point[1]));
	Dictionary to = kv({ { "xmp", I(point[0]) }, { "ymp", I(point[1]) }, { "dt", roundi(duration * 1000.0) } });
	Dictionary move = kv({ { "to", to } });
	if (eased) {
		const double speed = cruise_speed > 0.0 ? cruise_speed : F(A(B, "GRID_CRUISE_SPEED")[stage - 1]);
		const double distance = mb::vlength(F(point[0]) - F(start[0]), F(point[1]) - F(start[1]));
		const Dictionary first = kv({ { "xmp", roundi(F(start[0]) + (F(point[0]) - F(start[0])) / 8.0) },
				{ "ymp", roundi(F(start[1]) + (F(point[1]) - F(start[1])) / 8.0) }, { "dt", int64_t(distance * 0.5 / speed * 1000.0) } });
		const Dictionary last = kv({ { "xmp", to["xmp"] }, { "ymp", to["ymp"] }, { "dt", int64_t(distance * 0.875 / speed * 1000.0) } });
		move = kv({ { "waypoint", kv({ { "points", two(first, last) } }) } });
	}
	motion_start = start;
	motion = move;
	motion_epoch = time;
	_emit("boss_move", kv({ { "to", to }, { "move", move }, { "eye", eye } }));
}

void DumbBossController::_leave_attack() {
	if (stage_damage >= gate() - 1e-9) {
		if (stage >= gates.size()) {
			final_stage_cleared = true;
		} else {
			stage += 1;
			stage_damage = 0.0;
			pending_stage = true;
		}
	} else {
		stage_damage = 0.0;
	}
	_emit("stage_end");
	_enter("recall_pause");
}

void DumbBossController::_leave_state() {
	if (state == "opening") {
		_emit("curtain_open");
		state = "birth_wait";
		state_until = time + 0.45;
	} else if (state == "birth_wait") {
		_enter("birth");
	} else if (state == "birth") {
		_enter("descend");
	} else if (state == "descend") {
		_enter("attack");
	} else if (state == "attack") {
		_leave_attack();
	} else if (state == "recall_pause") {
		volleys = Dictionary();
		_enter("recall");
	} else if (state == "recall") {
		_enter(final_stage_cleared ? "death" : "ascend");
	} else if (state == "ascend") {
		_enter("wave_descend");
	} else if (state == "wave_descend") {
		_enter("wave");
	} else if (state == "wave") {
		_enter("wave_ascend");
	} else if (state == "wave_ascend") {
		_enter("descend");
	} else if (state == "death") {
		_enter("done");
	}
}

Array DumbBossController::_grid_point() {
	Array options;
	const Array gx = B["BOSS_GRID_X"];
	const Array gy = B["BOSS_GRID_Y"];
	for (int64_t i = 0; i < gx.size(); i++) {
		for (int64_t j = 0; j < gy.size(); j++) {
			const Array point = two(I(gx[i]), I(gy[j]));
			if (Variant(point) != move_target) {
				options.push_back(point);
			}
		}
	}
	return options[rng->randi_range(0, int32_t(options.size() - 1))];
}

void DumbBossController::_attack_tick() {
	if (stage >= 3 && time + 1e-9 >= next_eye_plan_at) {
		planned_grid_point = _grid_point();
		const Array current = !is_null(move_target) ? Array(move_target) : Array(B["ARENA_CENTER"]);
		const Array pg = planned_grid_point;
		const Variant frame = boss_eye_frame(B, F(pg[0]) - F(current[0]), F(pg[1]) - F(current[1]));
		if (!is_null(frame)) {
			_emit("boss_eye_show", kv({ { "frame", frame } }));
		}
		next_eye_plan_at = mb::INF;
	}
	while (next_move_at <= time + 1e-9) {
		const Array point = !is_null(planned_grid_point) ? Array(planned_grid_point) : _grid_point();
		planned_grid_point = Variant();
		const Array current2 = !is_null(move_target) ? Array(move_target) : Array(B["ARENA_CENTER"]);
		const double dx = F(point[0]) - F(current2[0]);
		const double dy = F(point[1]) - F(current2[1]);
		const bool slow = slow_reveal_move;
		const double speed = slow ? F(A(B, "GRID_CRUISE_SPEED")[1]) : F(A(B, "GRID_CRUISE_SPEED")[stage - 1]);
		const double duration = std::sqrt(dx * dx + dy * dy) * 1.375 / speed;
		next_move_at = time + duration + F(A(B, "GRID_DWELL_BY_STAGE")[stage - 1]);
		if (stage >= 3) {
			next_eye_plan_at = next_move_at - F(B["BOSS_EYE_LEAD_S"]);
		}
		_emit_move(point, duration, true, !slow, speed);
		slow_reveal_move = false;
	}
	const Array channels = _channels();
	for (int64_t n = 0; n < channels.size(); n++) {
		const String kind = channels[n];
		const Variant volley = volleys.get(kind, Variant());
		if (is_null(volley)) {
			if (time + 1e-9 >= F(next_volley.get(kind, time))) {
				_start_volley(kind);
			}
		} else {
			_volley_tick(kind);
			_volley_done(kind);
		}
	}
}

Array DumbBossController::_channels() const {
	Array out;
	out.push_back("laser");
	if (stage >= 3) {
		out.push_back("drop");
		out.push_back("lob");
	}
	return out;
}

double DumbBossController::_next_channel_event() const {
	double t = mb::minf(next_move_at, mb::minf(state_until, next_eye_plan_at));
	const Array channels = _channels();
	for (int64_t n = 0; n < channels.size(); n++) {
		const Variant volley = volleys.get(channels[n], Variant());
		t = mb::minf(t, is_null(volley) ? F(next_volley.get(channels[n], time)) : F(Dictionary(volley)["fire_at"]));
	}
	return t;
}

void DumbBossController::_start_volley(const String &kind) {
	const bool arm = stage <= 2;
	int64_t slot, charge_slot, shots;
	double charge, tick;
	Variant sound;
	if (kind == "laser") {
		const Array opts = arm ? A(B, "LASER_VOLLEYS_ARMORED") : A(B, "LASER_VOLLEYS_EXPOSED");
		const Array pick = opts[rng->randi_range(0, int32_t(opts.size() - 1))];
		slot = pick[0];
		charge_slot = pick[1];
		charge = F(B["LASER_CHARGE_S"]);
		shots = I(arm ? B["LASER_SHOTS_ARMORED"] : B["LASER_SHOTS_EXPOSED"]);
		tick = F(B["LASER_TICK_S"]);
		sound = "dumb.bosslasercharge";
	} else if (kind == "drop") {
		slot = 3;
		charge = F(B["DROP_CHARGE_S"]);
		charge_slot = 3;
		shots = I(B["DROP_SHOTS"]);
		tick = F(B["DROP_TICK_S"]);
	} else {
		slot = 0;
		charge = 0.0;
		charge_slot = 0;
		shots = I(B["LOB_SHOTS"]);
		tick = F(B["LOB_TICK_S"]);
	}
	volleys[kind] = kv({ { "kind", kind }, { "shots", shots }, { "left", shots }, { "tick", tick }, { "slot", slot }, { "fire_at", time + charge },
			{ "started", time } });
	int64_t time_ms = int64_t(charge * 1000.0);
	if (kind == "laser") {
		const Array table = animations.get(arm ? "dumb.bossshield" : "dumb.boss", Array());
		if (charge_slot >= 0 && charge_slot < table.size()) {
			time_ms = I(Dictionary(table[charge_slot]).get("length", time_ms));
		}
	}
	_emit("boss_charge", kv({ { "attack", kind }, { "anim", charge_slot }, { "slot", charge_slot }, { "time_ms", time_ms }, { "sound", sound } }));
	if (charge <= 0.0) {
		_volley_tick(kind);
		_volley_done(kind);
	}
}

void DumbBossController::_volley_tick(const String &kind) {
	const Variant vv = volleys.get(kind, Variant());
	if (is_null(vv)) {
		return;
	}
	Dictionary volley = vv;
	if (time + 1e-9 >= F(volley["fire_at"]) && I(volley["left"]) > 0) {
		volley["left"] = I(volley["left"]) - 1;
		volley["fire_at"] = F(volley["fire_at"]) + F(volley["tick"]);
		_emit("boss_attack", kv({ { "attack", kind }, { "stage", stage }, { "slot", volley["slot"] } }));
	}
}

void DumbBossController::_volley_done(const String &kind) {
	const Variant vv = volleys.get(kind, Variant());
	if (is_null(vv)) {
		return;
	}
	const Dictionary volley = vv;
	if (I(volley["left"]) <= 0 && time + 1e-9 >= F(volley["fire_at"])) {
		volleys.erase(kind);
		const Variant interval = Dictionary(B["CHANNEL_INTERVAL_S"]).get(kind, Variant());
		const Array cooldown = B["BOSS_COOLDOWN_S"];
		next_volley[kind] = F(volley["started"]) + (!is_null(interval) ? F(interval) : rng->randf_range(F(cooldown[0]), F(cooldown[1])));
	}
}

void DumbBossController::_wave_tick() {
	while (next_spawn_at <= time + 1e-9 && next_spawn_at < state_until) {
		next_spawn_at += spawn_interval;
		// (B is the script's const Dictionary, read-only: its operator[] hands
		// back one shared slot, so each value is copied out before the next
		// lookup)
		const Variant sizes = B.get("WAVE_BATCH_SIZES", Variant());
		const Variant weights = B.get("WAVE_BATCH_WEIGHTS", Variant());
		const int64_t batch = I(weighted_pick.call(sizes, weights));
		for (int64_t n = 0; n < batch; n++) {
			const String region = _pick_region();
			_emit("wave_spawn", kv({ { "region", region }, { "stage", cycle_stage } }));
			spawned += 1;
		}
	}
}

String DumbBossController::_pick_region() {
	Array names, weights;
	for (int64_t n = 0; n < regions.size(); n++) {
		const Dictionary row = regions[n];
		if (wave_heavies >= I(B["WAVE_HEAVY_LIMIT"]) && String(row["name"]) == "center_heavy") {
			continue;
		}
		names.push_back(row["name"]);
		weights.push_back(row["weight"]);
	}
	const String region = String(weighted_pick.call(names, weights));
	if (region == "center_heavy") {
		wave_heavies += 1;
	}
	return region;
}

Array DumbBossController::step(double dt) {
	const double end = time + dt;
	int64_t guard = 0;
	while (time < end - 1e-9 && !finished) {
		guard += 1;
		if (guard > 10000) {
			break;
		}
		double limit = end;
		if (state == "attack") {
			_attack_tick();
			limit = mb::minf(limit, _next_channel_event());
		} else if (state == "wave") {
			_wave_tick();
			limit = mb::minf(limit, mb::minf(next_spawn_at, state_until));
		} else if (state == "intro") {
			break;
		} else {
			limit = mb::minf(limit, state_until);
		}
		if (state == "waiting") {
			break;
		}
		time = mb::maxf(time, mb::minf(limit, end));
		if (time >= state_until - 1e-9 && std::isfinite(state_until)) {
			_leave_state();
		} else if (time >= end - 1e-9) {
			break;
		}
	}
	time = mb::maxf(time, end);
	return _drain();
}

Array DumbBossController::_drain() {
	Array out = pending;
	pending = Array();
	return out;
}

Dictionary DumbBossController::status() const {
	return kv({ { "state", state }, { "time", time }, { "stage", stage }, { "stage_damage", stage_damage }, { "gate", gate() },
			{ "total_damage", total_damage }, { "waves", waves }, { "spawned", spawned }, { "finished", finished } });
}

void DumbBossController::_bind_methods() {
	ClassDB::bind_static_method("DumbBossController", D_METHOD("motion_position", "start", "move", "elapsed"), &DumbBossController::motion_position);
	ClassDB::bind_static_method("DumbBossController", D_METHOD("boss_eye_frame", "b", "dx", "dy"), &DumbBossController::boss_eye_frame);
	ClassDB::bind_static_method("DumbBossController", D_METHOD("list_of", "value", "fallback"), &DumbBossController::list_of);
	ClassDB::bind_method(D_METHOD("setup", "b", "behaviour", "wave_timing", "programs", "animations", "boss_id", "seed", "weighted_pick"),
			&DumbBossController::setup);
	ClassDB::bind_method(D_METHOD("begin"), &DumbBossController::begin);
	ClassDB::bind_method(D_METHOD("emit", "kind", "values"), &DumbBossController::emit, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("npc_died", "objid"), &DumbBossController::npc_died);
	ClassDB::bind_method(D_METHOD("add_damage", "value", "objid"), &DumbBossController::add_damage);
	ClassDB::bind_method(D_METHOD("vulnerable"), &DumbBossController::vulnerable);
	ClassDB::bind_method(D_METHOD("armored"), &DumbBossController::armored);
	ClassDB::bind_method(D_METHOD("gate"), &DumbBossController::gate);
	ClassDB::bind_method(D_METHOD("position"), &DumbBossController::position);
	ClassDB::bind_method(D_METHOD("step", "dt"), &DumbBossController::step);
	ClassDB::bind_method(D_METHOD("_drain"), &DumbBossController::_drain);
	ClassDB::bind_method(D_METHOD("status"), &DumbBossController::status);
	MB_BIND(DumbBossController, OBJECT, rng)
	MB_BIND(DumbBossController, ARRAY, gates)
	MB_BIND(DumbBossController, ARRAY, attack_windows)
	MB_BIND(DumbBossController, ARRAY, wave_windows)
	MB_BIND(DumbBossController, ARRAY, wave_spawns)
	MB_BIND(DumbBossController, ARRAY, regions)
	MB_BIND(DumbBossController, FLOAT, time)
	MB_BIND(DumbBossController, STRING, state)
	MB_BIND(DumbBossController, FLOAT, state_at)
	MB_BIND(DumbBossController, FLOAT, state_until)
	MB_BIND(DumbBossController, INT, stage)
	MB_BIND(DumbBossController, FLOAT, stage_damage)
	MB_BIND(DumbBossController, FLOAT, total_damage)
	MB_BIND(DumbBossController, ARRAY, pending)
	MB_BIND_VAR(DumbBossController, heavy_id)
	MB_BIND(DumbBossController, BOOL, boss_spawned)
	MB_BIND(DumbBossController, BOOL, finished)
	MB_BIND(DumbBossController, BOOL, final_stage_cleared)
	MB_BIND(DumbBossController, INT, waves)
	MB_BIND(DumbBossController, INT, spawned)
	MB_BIND(DumbBossController, FLOAT, next_move_at)
	MB_BIND(DumbBossController, FLOAT, next_spawn_at)
	MB_BIND(DumbBossController, FLOAT, spawn_interval)
	MB_BIND(DumbBossController, INT, spawns_left)
	MB_BIND(DumbBossController, INT, wave_heavies)
	MB_BIND(DumbBossController, DICTIONARY, volleys)
	MB_BIND(DumbBossController, DICTIONARY, next_volley)
	MB_BIND_VAR(DumbBossController, move_target)
	MB_BIND(DumbBossController, ARRAY, motion_start)
	MB_BIND(DumbBossController, DICTIONARY, motion)
	MB_BIND(DumbBossController, FLOAT, motion_epoch)
	MB_BIND(DumbBossController, BOOL, pending_stage)
	MB_BIND(DumbBossController, INT, cycle_stage)
	MB_BIND(DumbBossController, BOOL, slow_reveal_move)
	MB_BIND_VAR(DumbBossController, planned_grid_point)
	MB_BIND(DumbBossController, FLOAT, next_eye_plan_at)
}
