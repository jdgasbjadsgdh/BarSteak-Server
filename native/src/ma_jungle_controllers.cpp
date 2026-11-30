#include "ma_jungle_controllers.h"
#include "ma_fields.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

using namespace godot;

// jungle_mid.gd's and jungle_boss.gd's Controller classes, statement for
// statement.

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();

inline double maxf(double a, double b) { return a > b ? a : b; }
inline double minf(double a, double b) { return a < b ? a : b; }
inline Dictionary DI(const Variant &v) { return v; }
inline Array AR(const Variant &v) { return v; }
// JungleBossMission.phase_index
inline int64_t phase_index(int64_t ph) {
	int64_t v = ph - 1;
	return v < 0 ? 0 : (v > 3 ? 3 : v);
}
inline double at_index(const Variant &table, int64_t i) { return (double)AR(table)[i]; }

} // namespace

// ================================================================ the mid

void JungleMidController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "mission", "seed_value"), &JungleMidController::setup);
	ClassDB::bind_method(D_METHOD("begin"), &JungleMidController::begin);
	ClassDB::bind_method(D_METHOD("add_damage", "value"), &JungleMidController::add_damage);
	ClassDB::bind_method(D_METHOD("step", "dt"), &JungleMidController::step);
	ClassDB::bind_method(D_METHOD("status"), &JungleMidController::status);
	ClassDB::bind_method(D_METHOD("internals"), &JungleMidController::internals);
	ClassDB::bind_method(D_METHOD("get_broken"), &JungleMidController::get_broken);
	ClassDB::bind_method(D_METHOD("get_hp"), &JungleMidController::get_hp);
	ClassDB::bind_method(D_METHOD("get_state"), &JungleMidController::get_state);
	ClassDB::bind_method(D_METHOD("get_time"), &JungleMidController::get_time);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "broken", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_broken");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "hp", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_hp");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "state", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_state");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_time");
}

void JungleMidController::setup(const Variant &mission, int64_t seed_value) {
	if (!ma::holder_ok(mission)) return;
	entities = ma::field(mission, "entities");
	rng.instantiate();
	rng->set_seed(seed_value);
	hp = (double)DI(entities["mouth"])["hp_per_bar"];
}

Array JungleMidController::begin() {
	if (started) return Array();
	started = true;
	Dictionary e;
	e["kind"] = "wave";
	e["at"] = time;
	e["ring"] = (int64_t)0;
	Array out;
	out.push_back(e);
	return out;
}

void JungleMidController::schedule(double at, const char *kind, const Dictionary &values) {
	sequence += 1;
	Dictionary e;
	e["kind"] = String(kind);
	e["at"] = at;
	e.merge(values, true);
	Array item;
	item.push_back(at);
	item.push_back(sequence);
	item.push_back(e);
	queue.push_back(item);
	// (at, sequence) orders every item apart: any sort gives sort_custom's order
	std::vector<Array> items;
	for (int64_t i = 0; i < queue.size(); i++) items.push_back(queue[i]);
	std::stable_sort(items.begin(), items.end(), [](const Array &a, const Array &b) {
		double a0 = a[0], b0 = b[0];
		return a0 < b0 || (a0 == b0 && (int64_t)a[1] < (int64_t)b[1]);
	});
	for (size_t i = 0; i < items.size(); i++) queue[(int64_t)i] = items[i];
}

Array JungleMidController::add_damage(double value) {
	if (!std::isfinite(value) || value <= 0.0 || !started || !(state == "idle" || state == "sweep")) return Array();
	double taken = minf(value, hp);
	hp -= taken;
	damage_total += taken;
	if (hp > 0.0) return Array();
	broken += 1;
	Dictionary config = entities["mouth"];
	state = broken == (int64_t)config["bars"] ? "finishing" : "recovering";
	hp = config["hp_per_bar"];
	Dictionary ring;
	ring["ring"] = broken;
	schedule(time + (double)config["wave_delay_s"], "wave", ring);
	schedule(time + (double)DI(entities["movement"])["reaction_s"], "motion", Dictionary());
	Dictionary c = entities["cocoons"];
	if (broken >= (int64_t)c["unlock_bars"] && !cocoons) {
		cocoons = true;
		Array first = c["first_cast_delay_s"];
		schedule(time + rng->randf_range((double)first[0], (double)first[1]), "egg_cast", Dictionary());
	}
	if (state == "finishing") {
		schedule(time + (double)config["finish_delay_s"], "victory", Dictionary());
	} else {
		schedule(time + (double)config["recovery_s"], "recover", Dictionary());
	}
	Dictionary e;
	e["kind"] = "bar_break";
	e["at"] = time;
	e["bar"] = broken;
	Array out;
	out.push_back(e);
	return out;
}

Array JungleMidController::step(double dt) {
	double end = time + dt;
	Array events;
	while (!queue.is_empty() && (double)AR(queue[0])[0] <= end + 1e-9) {
		Array item = queue.pop_front();
		double at = item[0];
		Dictionary event = item[2];
		if (state == "defeated") continue;
		String kind = event["kind"];
		if (kind == "recover") {
			hp = DI(entities["mouth"])["hp_per_bar"];
			state = broken >= 2 ? "sweep" : "idle";
		} else if (kind == "victory") {
			state = "defeated";
		} else if (kind == "egg_cast") {
			if (state == "finishing") continue;
			Dictionary c = entities["cocoons"];
			schedule(at + (double)c["cast_windup_s"], "egg", Dictionary());
			schedule(at + (double)DI(entities["movement"])["reaction_s"], "motion", Dictionary());
			Array interval = c["interval_s"];
			schedule(at + rng->randf_range((double)interval[0], (double)interval[1]), "egg_cast", Dictionary());
		}
		events.push_back(event);
	}
	time = end;
	return events;
}

Dictionary JungleMidController::status() const {
	int64_t bars = DI(entities["mouth"])["bars"];
	Dictionary out;
	out["state"] = state;
	out["time"] = time;
	out["broken_bars"] = broken;
	out["bars_left"] = bars - broken;
	out["bar_hp"] = hp;
	out["damage_total"] = damage_total;
	return out;
}

Dictionary JungleMidController::internals() const {
	Dictionary out = status();
	out["started"] = started;
	out["queue"] = queue;
	out["sequence"] = sequence;
	out["cocoons"] = cocoons;
	return out;
}

// ================================================================ the boss

void JungleBossController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "mission", "seed_value"), &JungleBossController::setup);
	ClassDB::bind_method(D_METHOD("add_damage", "value"), &JungleBossController::add_damage);
	ClassDB::bind_method(D_METHOD("defeated"), &JungleBossController::defeated);
	ClassDB::bind_method(D_METHOD("remaining_hp"), &JungleBossController::remaining_hp);
	ClassDB::bind_method(D_METHOD("gate_open"), &JungleBossController::gate_open);
	ClassDB::bind_method(D_METHOD("npc_died", "objid"), &JungleBossController::npc_died);
	ClassDB::bind_method(D_METHOD("activate"), &JungleBossController::activate);
	ClassDB::bind_method(D_METHOD("choose_lane", "player_ys"), &JungleBossController::choose_lane);
	ClassDB::bind_method(D_METHOD("step", "dt", "player_ys"), &JungleBossController::step);
	ClassDB::bind_method(D_METHOD("status"), &JungleBossController::status);
	ClassDB::bind_method(D_METHOD("internals"), &JungleBossController::internals);
	ClassDB::bind_method(D_METHOD("get_state"), &JungleBossController::get_state);
	ClassDB::bind_method(D_METHOD("set_state", "state"), &JungleBossController::set_state);
	ClassDB::bind_method(D_METHOD("get_phase"), &JungleBossController::get_phase);
	ClassDB::bind_method(D_METHOD("get_worms"), &JungleBossController::get_worms);
	ClassDB::bind_method(D_METHOD("set_worms", "worms"), &JungleBossController::set_worms);
	ClassDB::bind_method(D_METHOD("get_kill_unlocked"), &JungleBossController::get_kill_unlocked);
	ClassDB::bind_method(D_METHOD("get_phase_damage"), &JungleBossController::get_phase_damage);
	ClassDB::bind_method(D_METHOD("get_time"), &JungleBossController::get_time);
	ClassDB::bind_method(D_METHOD("get_hp"), &JungleBossController::get_hp);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "state", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_state",
			"get_state");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "phase", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_phase");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "worms", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_worms",
			"get_worms");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "kill_unlocked", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "",
			"get_kill_unlocked");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "phase_damage", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "",
			"get_phase_damage");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_time");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "hp", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_hp");
}

void JungleBossController::setup(const Variant &mission, int64_t seed_value) {
	if (!ma::holder_ok(mission)) return;
	P = ma::field(mission, "P");
	Dictionary scene = ma::field(mission, "scene");
	rng.instantiate();
	rng->set_seed(seed_value);
	lane = scene.get("first_lane_mp", P["FIRST_LANE_Y_MP"]);
	Array s = scene.get("sweep_mp", P["SWEEP_X_MP"]);
	span[0] = s[0];
	span[1] = s[1];
	x = span[1];
	pass_dur = pass_duration();
	hp = (double)P["SOLO_HP"] * (double)P["COOP_HP_MULTIPLIER"];
	next_snake = INF;
	next_skitter = INF;
	next_fireshot = draw_fireshot();
}

double JungleBossController::draw(const Variant &table) {
	double rate = at_index(table, phase_index(phase));
	if (rate <= 0.0) return INF;
	return time + (-std::log(1.0 - rng->randf()) / rate);
}

double JungleBossController::draw_fireshot() {
	return time + rng->randf_range(0.0, (double)P["FIRESHOT_COOLDOWN_S"]);
}

double JungleBossController::pass_duration() const {
	return std::abs(span[1] - span[0]) / at_index(P["PHASE_SPEED_MP_S"], phase_index(phase));
}

double JungleBossController::add_damage(double value) {
	value = maxf(0.0, value);
	damage_total += value;
	phase_damage += value;
	if (value > 0.0 && phase == 4 && kill_unlocked && phase_damage >= at_index(P["PHASE_POOLS"], 3)) kill_armed = true;
	return damage_total;
}

bool JungleBossController::defeated() const {
	return phase == 4 && kill_unlocked && kill_armed && phase_damage >= at_index(P["PHASE_POOLS"], 3);
}

double JungleBossController::remaining_hp() const {
	Array pools = P["PHASE_POOLS"];
	int64_t index = phase_index(phase);
	double total = 0.0;
	for (int64_t i = index + 1; i < pools.size(); i++) total += (double)pools[i];
	return total + maxf(0.0, (double)pools[index] - phase_damage);
}

bool JungleBossController::gate_open() const {
	int64_t index = phase_index(phase);
	Variant need_t = AR(P["PHASE_TIME_S"])[index];
	Variant need_d = AR(P["PHASE_POOLS"])[index];
	if (need_t.get_type() == Variant::NIL || need_d.get_type() == Variant::NIL) return false;
	return time - phase_started >= (double)need_t && phase_damage >= (double)need_d;
}

Array JungleBossController::npc_died(int64_t objid) {
	if (worms.has(objid)) {
		worms.erase(objid);
		if (worms.is_empty() && state == "dormant") return activate();
	}
	return Array();
}

Array JungleBossController::activate() {
	state = "sweep";
	kill_unlocked = false;
	kill_armed = false;
	damage_total = 0.0;
	phase_damage = 0.0;
	phase_started = time;
	next_snake = draw(P["SNAKE_WAVE_RATE"]) + (double)P["SNAKE_OPENING_DELAY_S"];
	next_skitter = INF;
	next_fireshot = draw_fireshot();
	x = span[1];
	dir = -1;
	pass_t = 0.0;
	pass_dur = pass_duration();
	passes += 1;
	pass_index = passes;
	Dictionary a;
	a["kind"] = "boss_activate";
	a["lane"] = lane;
	Array out;
	out.push_back(a);
	out.push_back(pass_event());
	return out;
}

Dictionary JungleBossController::pass_event() const {
	double end_x = dir < 0 ? span[0] : span[1];
	Dictionary e;
	e["kind"] = "boss_pass";
	Array start;
	start.push_back(x);
	start.push_back(lane);
	Array end;
	end.push_back(end_x);
	end.push_back(lane);
	e["start"] = start;
	e["end"] = end;
	e["duration_s"] = pass_dur;
	e["dir"] = (int64_t)(dir < 0 ? -1 : 1);
	return e;
}

double JungleBossController::choose_lane(const Array &player_ys) {
	Array range = P["LANE_RANGE_MP"];
	double lo = range[0];
	double hi = range[1];
	std::vector<std::pair<double, double>> intervals;
	if (pass_index < 2) {
		intervals.push_back({ lo, hi });
	} else {
		double gap = P["MIN_LANE_GAP_MP"];
		const std::pair<double, double> pairs[2] = { { lo, minf(hi, lane - gap) }, { maxf(lo, lane + gap), hi } };
		for (const auto &pair : pairs) {
			if (std::ceil(pair.first) <= std::floor(pair.second)) intervals.push_back({ std::ceil(pair.first), std::floor(pair.second) });
		}
	}
	if (intervals.empty()) return lane;
	std::vector<double> heights;
	for (int64_t i = 0; i < player_ys.size(); i++) {
		const Variant &v = player_ys[i];
		if (v.get_type() == Variant::NIL) continue;
		double f = v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME ? String(v).to_float() : (double)v;
		if (std::isfinite(f)) heights.push_back(f);
	}
	if (!heights.empty() && rng->randf() < (double)P["LANE_PLAYER_CHANCE"]) {
		Dictionary candidates;
		for (double height : heights) {
			std::vector<double> projected;
			for (const auto &iv : intervals) projected.push_back(minf(maxf(height, iv.first), iv.second));
			double distance = INF;
			for (double y : projected) distance = minf(distance, std::abs(y - height));
			for (double y2 : projected) {
				if (std::abs(y2 - height) == distance) candidates[y2] = true;
			}
		}
		Array best;
		int64_t best_group = -1;
		double best_near = -INF;
		double group_mp = P["LANE_PLAYER_GROUP_MP"];
		Array keys = candidates.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			double y3 = keys[i];
			int64_t group = 0;
			double nearest = INF;
			for (double height2 : heights) {
				if (std::abs(height2 - y3) <= group_mp) group += 1;
				nearest = minf(nearest, std::abs(height2 - y3));
			}
			double score1 = -nearest;
			if (group > best_group || (group == best_group && score1 > best_near)) {
				best_group = group;
				best_near = score1;
				best = Array();
				best.push_back(y3);
			} else if (group == best_group && score1 == best_near) {
				best.push_back(y3);
			}
		}
		best.sort();
		lane = (double)best[rng->randi_range(0, best.size() - 1)];
	} else {
		double total = 0.0;
		for (const auto &iv : intervals) total += iv.second - iv.first;
		double d = rng->randf() * total;
		lane = intervals.back().second;
		for (const auto &iv2 : intervals) {
			if (d <= iv2.second - iv2.first) {
				lane = iv2.first + d;
				break;
			}
			d -= iv2.second - iv2.first;
		}
	}
	lane = std::floor(lane);
	return lane;
}

Array JungleBossController::step(double dt, const Array &player_ys) {
	if (state == "defeated" || dt <= 0.0) return Array();
	time += dt;
	Array events;
	if (state == "dormant") return events;
	if (state == "sweep") {
		pass_t += dt;
		double fraction = minf(1.0, pass_t / pass_dur);
		x = dir < 0 ? (span[1] + (span[0] - span[1]) * fraction) : (span[0] + (span[1] - span[0]) * fraction);
		if (pass_t >= pass_dur) {
			x = dir < 0 ? span[0] : span[1];
			state = "dwell";
			dwell_t = 0.0;
			hold_phase = phase;
			Dictionary e;
			e["kind"] = "boss_hold";
			e["lane"] = lane;
			events.push_back(e);
		}
		events.append_array(spawn_events(true));
	} else if (state == "dwell") {
		dwell_t += dt;
		if (dwell_t >= at_index(P["PHASE_DWELL_S"], phase_index(hold_phase))) {
			if (phase == 4 && gate_open()) kill_unlocked = true;
			if (phase < 4 && gate_open()) {
				phase += 1;
				phase_damage = 0.0;
				kill_armed = false;
				phase_started = time;
				next_snake = draw(P["SNAKE_WAVE_RATE"]);
				next_skitter = INF;
				Dictionary e;
				e["kind"] = "phase";
				e["phase"] = phase;
				events.push_back(e);
			}
			choose_lane(player_ys);
			dir = dir < 0 ? 1 : -1;
			pass_t = 0.0;
			pass_dur = pass_duration();
			state = "sweep";
			passes += 1;
			pass_index = passes;
			events.push_back(pass_event());
		}
		events.append_array(spawn_events(false));
	}
	if (defeated() && state != "defeated") {
		state = "defeated";
		Dictionary e;
		e["kind"] = "boss_defeated";
		events.push_back(e);
	}
	return events;
}

Array JungleBossController::spawn_events(bool skitter) {
	Array events;
	while (skitter && time >= next_skitter) {
		Dictionary e;
		e["kind"] = "skitter_wave";
		events.push_back(e);
		next_skitter = INF;
	}
	while (time >= next_snake) {
		Dictionary e;
		e["kind"] = "snake_wave";
		e["count"] = (int64_t)AR(P["SNAKE_WAVE_SIZE"])[phase_index(phase)];
		events.push_back(e);
		next_snake = draw(P["SNAKE_WAVE_RATE"]);
	}
	while (time >= next_fireshot) {
		int64_t index = phase_index(phase);
		bool aimed = rng->randf() < at_index(P["FIRESHOT_AIM_CHANCE"], index);
		Array burst = AR(P["FIRESHOT_BURST_SIZE"])[index];
		int64_t n = aimed ? 1 : rng->randi_range((int64_t)burst[0], (int64_t)burst[1]);
		Dictionary e;
		e["kind"] = "fireshot_volley";
		e["aimed"] = aimed;
		e["count"] = n;
		events.push_back(e);
		next_fireshot += (double)P["FIRESHOT_COOLDOWN_S"] + (aimed ? 0.0 : (double)n * (double)P["FIRESHOT_RUN_GAP_S"]);
	}
	return events;
}

Dictionary JungleBossController::status() const {
	Dictionary out;
	out["state"] = state;
	out["phase"] = phase;
	out["time"] = time;
	out["lane_px"] = lane / 256.0;
	out["x_px"] = x / 256.0;
	out["pass_index"] = pass_index;
	out["damage"] = damage_total;
	out["remaining_hp"] = remaining_hp();
	out["phase_damage"] = phase_damage;
	out["gate_open"] = gate_open();
	out["worms_left"] = worms.size();
	return out;
}

Dictionary JungleBossController::internals() const {
	Dictionary out = status();
	out["phase_started"] = phase_started;
	out["lane"] = lane;
	out["dir"] = dir;
	out["x"] = x;
	out["pass_t"] = pass_t;
	out["pass_dur"] = pass_dur;
	out["dwell_t"] = dwell_t;
	out["hold_phase"] = hold_phase;
	out["kill_unlocked"] = kill_unlocked;
	out["kill_armed"] = kill_armed;
	out["hp"] = hp;
	out["worms"] = worms;
	out["passes"] = passes;
	out["_next_snake"] = next_snake;
	out["_next_skitter"] = next_skitter;
	out["_next_fireshot"] = next_fireshot;
	return out;
}
