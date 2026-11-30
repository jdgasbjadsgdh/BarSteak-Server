#include "ma_hulk_controller.h"
#include "ma_fields.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <limits>

using namespace godot;

// Each function below is the GDScript function of the same name in
// hulk_mid.gd's Controller, statement for statement.

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();

inline double maxf(double a, double b) { return a > b ? a : b; }
inline double minf(double a, double b) { return a < b ? a : b; }
inline bool is_nil(const Variant &v) { return v.get_type() == Variant::NIL; }
inline double el(const Variant &array, int64_t i) { return (double)Array(array)[i]; }
inline Array arr2(const Variant &a, const Variant &b) {
	Array r;
	r.push_back(a);
	r.push_back(b);
	return r;
}
// Vector2(a, b).distance_to(Vector2(c, d)) and .length(): real_t
inline double vdist(double ax, double ay, double bx, double by) {
	return Vector2((real_t)ax, (real_t)ay).distance_to(Vector2((real_t)bx, (real_t)by));
}
inline double vlength(double x, double y) { return Vector2((real_t)x, (real_t)y).length(); }

} // namespace

HulkController::Keys::Keys() {
#define MA_HULK_INIT(name) name = String(#name);
	MA_HULK_KEYS(MA_HULK_INIT)
#undef MA_HULK_INIT
}

void HulkController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "pack", "seed_value"), &HulkController::setup);
	ClassDB::bind_method(D_METHOD("set_players", "all"), &HulkController::set_players);
	ClassDB::bind_method(D_METHOD("add_damage", "value", "objid", "player_id"), &HulkController::add_damage,
			DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("step", "dt"), &HulkController::step);
	ClassDB::bind_method(D_METHOD("status"), &HulkController::status);
	ClassDB::bind_method(D_METHOD("get_bosses"), &HulkController::get_bosses);
	ClassDB::bind_method(D_METHOD("get_rule"), &HulkController::get_rule);
	ClassDB::bind_method(D_METHOD("get_players"), &HulkController::get_players);
	ClassDB::bind_method(D_METHOD("get_state"), &HulkController::get_state);
	ClassDB::bind_method(D_METHOD("get_time"), &HulkController::get_time);
	ClassDB::bind_method(D_METHOD("get_events"), &HulkController::get_events);
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "bosses", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "",
			"get_bosses");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "rule", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_rule");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "players", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "",
			"get_players");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "state", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_state");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_time");
}

void HulkController::setup(const Variant &pack, int64_t seed_value) {
	if (!ma::holder_ok(pack)) return;
	Dictionary entities = ma::field(pack, "entities");
	Dictionary scene = ma::field(pack, "scene");
	rule = entities[K.boss];
	rng.instantiate();
	rng->set_seed(seed_value);
	Array spawns = scene[K.boss_spawns];
	for (int64_t i = 0; i < spawns.size(); i++) {
		Dictionary s = spawns[i];
		int64_t id = s[K.id];
		Dictionary b;
		b[K.id] = id;
		b[K.pos] = arr2((double)s[K.xmp], (double)s[K.ymp]);
		b[K.vel] = arr2(0.0, 0.0);
		b[K.activated] = false;
		b[K.activator] = Variant();
		b[K.target] = Variant();
		b[K.damage_by_player] = Dictionary();
		b[K.first_hit] = Variant();
		b[K.phase] = (int64_t)1;
		b[K.damage] = 0.0;
		b[K.late_damage] = 0.0;
		b[K.action] = "idle";
		b[K.summons] = (int64_t)0;
		b[K.dead] = false;
		b[K.next_fan] = INF;
		b[K.fan_release] = Variant();
		b[K.next_summon] = INF;
		b[K.summon_start] = Variant();
		b[K.mini_index] = (int64_t)0;
		b[K.next_mini] = INF;
		b[K.next_trail] = 0.82;
		b[K.cycle_origin] = 0.0;
		bosses[id] = b;
	}
}

Variant HulkController::set_players(const Dictionary &all) {
	players = Dictionary();
	Array keys = all.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Variant value = all[keys[i]];
		// all[k].get("alive", true): a Dictionary only; bool(): bool, int, float
		if (value.get_type() != Variant::DICTIONARY) return Variant();
		Variant alive = Dictionary(value).get(K.alive, true);
		Variant::Type t = alive.get_type();
		if (t != Variant::BOOL && t != Variant::INT && t != Variant::FLOAT) return Variant();
		if ((bool)alive) players[keys[i]] = value;
	}
	return true;
}

void HulkController::emit(const char *kind, const Dictionary &values) {
	Dictionary e = values.duplicate(true);
	e[K.kind] = String(kind);
	e[K.at] = time;
	events.push_back(e);
}

Array HulkController::drain() {
	Array out = events;
	events = Array();
	return out;
}

Variant HulkController::target_of(Dictionary b) {
	Variant best;
	double best_damage = -1.0;
	Dictionary by_player = b[K.damage_by_player];
	Array keys = by_player.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Variant k = keys[i];
		if (!players.has(k)) continue;
		double dmg = by_player[k];
		if (dmg > best_damage || (dmg == best_damage && k == b[K.target])) {
			best_damage = dmg;
			best = k;
		}
	}
	if (!is_nil(best)) {
		b[K.target] = best;
	} else if (!is_nil(b[K.activator]) && players.has(b[K.activator])) {
		b[K.target] = b[K.activator];
	} else {
		Variant nearest;
		double nd = INF;
		Array pk = players.keys();
		double bx = el(b[K.pos], 0) + 16384.0, by = el(b[K.pos], 1) + 16384.0;
		for (int64_t i = 0; i < pk.size(); i++) {
			Array c = Dictionary(players[pk[i]])[K.center];
			double d = vdist(c[0], c[1], bx, by);
			if (d < nd) {
				nd = d;
				nearest = pk[i];
			}
		}
		b[K.target] = nearest;
	}
	return !is_nil(b[K.target]) ? players.get(b[K.target], Variant()) : Variant();
}

Array HulkController::add_damage(double value, int64_t objid, const Variant &player_id_in) {
	Variant found = bosses.get(objid, Variant());
	if (is_nil(found) || (bool)Dictionary(found)[K.dead] || value <= 0.0) return Array();
	Dictionary b = found;
	Variant player_id = player_id_in;
	if (is_nil(player_id) || !players.has(player_id)) {
		player_id = !players.is_empty() ? players.keys()[0] : Variant((int64_t)0);
	}
	Dictionary by_player = b[K.damage_by_player];
	by_player[player_id] = (double)by_player.get(player_id, 0.0) + value;
	if (is_nil(b[K.first_hit])) b[K.first_hit] = time;
	if (!(bool)b[K.activated]) activate(b, player_id);
	if ((int64_t)b[K.phase] == 1) {
		b[K.damage] = minf((double)rule[K.first_damage], (double)b[K.damage] + value);
	} else {
		b[K.late_damage] = minf((double)rule[K.remaining_damage], (double)b[K.late_damage] + value);
	}
	return drain();
}

void HulkController::activate(Dictionary b, const Variant &player_id) {
	b[K.activated] = true;
	b[K.activator] = player_id;
	b[K.target] = player_id;
	b[K.action] = K.chase;
	b[K.cycle_origin] = time;
	b[K.next_fan] = time + (double)rule[K.fan_period_s];
	Dictionary d;
	d[K.id] = b[K.id];
	d[K.player] = player_id;
	emit("activate", d);
}

void HulkController::summon(Dictionary b) {
	if (el(b[K.vel], 0) == 0.0 && el(b[K.vel], 1) == 0.0) {
		Array lv = b.get(K.last_velocity, arr2(0.0, 0.0));
		b[K.vel] = arr2(lv[0], lv[1]);
	}
	double v0 = el(b[K.vel], 0), v1 = el(b[K.vel], 1);
	double speed = vlength(v0, v1);
	Array heading = speed > 0.0 ? arr2(v0 / speed, v1 / speed) : arr2(0.0, 0.0);
	double start = minf(speed / 256.0, (double)rule[K.late_slow_px_s]);
	b[K.action] = K.summon;
	b[K.summon_start] = time;
	b[K.mini_index] = (int64_t)0;
	b[K.summon_heading] = heading;
	b[K.summon_initial_speed] = start;
	b[K.next_mini] = time + (double)rule[K.summon_animation_s];
	b[K.fan_release] = Variant();
	b[K.next_fan] = time + (double)rule[K.summon_period_s] / 2.0;
	b[K.next_summon] = time + (double)rule[K.summon_period_s];
	b[K.summons] = (int64_t)b[K.summons] + 1;
	Dictionary d;
	d[K.id] = b[K.id];
	d[K.round] = b[K.summons];
	emit("summon", d);
}

Array HulkController::step(double dt) {
	time += dt;
	state = "fighting";
	const Dictionary &r = rule;
	Array list = bosses.values();
	for (int64_t i = 0; i < list.size(); i++) {
		Dictionary b = list[i];
		if ((bool)b[K.dead]) continue;
		double cx = el(b[K.pos], 0) + 16384.0, cy = el(b[K.pos], 1) + 16384.0;
		if (!(bool)b[K.activated]) {
			Variant near_k;
			double near_d = INF;
			Array pk = players.keys();
			double reach = (double)r[K.activation_px] * 256.0;
			for (int64_t j = 0; j < pk.size(); j++) {
				Array c = Dictionary(players[pk[j]])[K.center];
				double c0 = c[0], c1 = c[1];
				if (maxf(std::abs(c0 - cx), std::abs(c1 - cy)) <= reach) {
					double d = vdist(c0, c1, cx, cy);
					if (d < near_d) {
						near_d = d;
						near_k = pk[j];
					}
				}
			}
			if (!is_nil(near_k)) activate(b, near_k);
		}
		if (time >= (double)b[K.next_trail]) {
			double jitter = r.get(K.trail_jitter, 0.0);
			b[K.next_trail] = (double)b[K.next_trail] + (double)r[K.trail_period_s] * rng->randf_range(1.0 - jitter, 1.0 + jitter);
			Dictionary d;
			d[K.id] = b[K.id];
			d[K.pos] = arr2(Array(b[K.pos])[0], Array(b[K.pos])[1]);
			emit("trail", d);
		}
		Variant target = target_of(b);
		if (!(bool)b[K.activated] || is_nil(target)) {
			b[K.vel] = arr2(0.0, 0.0);
			continue;
		}
		double elapsed = !is_nil(b[K.first_hit]) ? time - (double)b[K.first_hit] : 0.0;
		int64_t phase = b[K.phase];
		if (phase == 2 && (double)b[K.late_damage] >= (double)r[K.remaining_damage] && elapsed >= (double)r[K.death_time_s]) {
			b[K.dead] = true;
			b[K.action] = "dead";
			b[K.fan_release] = Variant();
			b[K.next_mini] = INF;
			Dictionary d;
			d[K.id] = b[K.id];
			emit("boss_dead", d);
			continue;
		}
		bool gated = phase == 1 && (double)b[K.damage] >= (double)r[K.first_damage] && elapsed >= (double)r[K.first_time_s];
		if (b[K.action] == K.chase && is_nil(b[K.fan_release]) &&
				(gated || (phase == 2 && time >= (double)b[K.next_summon]))) {
			b[K.phase] = (int64_t)2;
			summon(b);
		}
		if (b[K.action] == K.summon) {
			double initial = b[K.summon_initial_speed];
			double target_speed = minf(initial, (double)r[K.summon_drift_px_s]);
			double progress = minf(1.0, (time - (double)b[K.summon_start]) / (double)r[K.summon_brake_s]);
			double speed = initial + (target_speed - initial) * progress;
			Array heading = b[K.summon_heading];
			b[K.vel] = arr2((double)heading[0] * speed * 256.0, (double)heading[1] * speed * 256.0);
			if (time >= (double)b[K.next_mini] && (int64_t)b[K.mini_index] < 4) {
				int64_t n = b[K.mini_index];
				b[K.mini_index] = n + 1;
				b[K.next_mini] = (double)b[K.next_mini] + (double)r[K.mini_spacing_s];
				Dictionary d;
				d[K.id] = b[K.id];
				d[K.index] = n;
				d[K.pos] = arr2(el(b[K.pos], 0) + 8192.0, el(b[K.pos], 1) + 8192.0);
				d[K.angle] = (double)n * 90.0;
				emit("mini", d);
			}
			if ((int64_t)b[K.mini_index] == 4 && time >= (double)b[K.next_mini]) {
				b[K.action] = K.chase;
				b[K.cycle_origin] = time;
			}
		} else {
			double cycle = std::fmod(time - (double)b[K.cycle_origin], (double)r[K.motion_period_s]);
			double speed2 = 0.0;
			int64_t ph = b[K.phase];
			if (cycle >= (double)r[K.pause_s]) {
				if (cycle < (double)r[K.pause_s] + (double)r[K.dash_s]) {
					speed2 = ph == 2 ? (double)r[K.late_fast_px_s] : (double)r[K.fast_px_s];
				} else {
					speed2 = ph == 2 ? (double)r[K.late_slow_px_s] : (double)r[K.slow_px_s];
				}
			}
			Array tc = Dictionary(target)[K.center];
			double dx = (double)tc[0] - cx;
			double dy = (double)tc[1] - cy;
			double norm = std::sqrt(dx * dx + dy * dy);
			b[K.vel] = norm > 0.0 ? arr2(speed2 * 256.0 * dx / norm, speed2 * 256.0 * dy / norm) : arr2(0.0, 0.0);
			if (speed2 != 0.0) b[K.last_velocity] = arr2(Array(b[K.vel])[0], Array(b[K.vel])[1]);
			if (time >= (double)b[K.next_fan]) {
				b[K.next_fan] = time + (double)r[K.fan_period_s];
				if (norm <= (double)r[K.fan_range_px] * 256.0) {
					b[K.fan_release] = time + (double)r[K.fan_windup_s];
					b[K.fan_angle] = Math::rad_to_deg(std::atan2(dy, dx));
					Dictionary d;
					d[K.id] = b[K.id];
					d[K.angle] = b[K.fan_angle];
					d[K.pos] = arr2(Array(b[K.pos])[0], Array(b[K.pos])[1]);
					emit("fan_prepare", d);
				}
			}
			if (!is_nil(b[K.fan_release]) && time >= (double)b[K.fan_release]) {
				Dictionary d;
				d[K.id] = b[K.id];
				emit("fan_release", d);
				b[K.fan_release] = Variant();
			}
		}
		Dictionary d;
		d[K.id] = b[K.id];
		d[K.velocity] = arr2(Array(b[K.vel])[0], Array(b[K.vel])[1]);
		d[K.dt] = dt;
		emit("move", d);
	}
	bool all_dead = true;
	Array list2 = bosses.values();
	for (int64_t i = 0; i < list2.size(); i++) {
		if (!(bool)Dictionary(list2[i])[K.dead]) all_dead = false;
	}
	if (all_dead) state = "done";
	return drain();
}

Dictionary HulkController::status() const {
	Dictionary out;
	out[K.time] = time;
	out[K.state] = state;
	Array keys = bosses.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary b = bosses[keys[i]];
		Dictionary row;
		row[K.phase] = b[K.phase];
		row[K.damage] = b[K.damage];
		row[K.late] = b[K.late_damage];
		row[K.action] = b[K.action];
		row[K.summons] = b[K.summons];
		row[K.dead] = b[K.dead];
		out[UtilityFunctions::str(keys[i])] = row;
	}
	return out;
}
