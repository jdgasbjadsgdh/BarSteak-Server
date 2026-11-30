// DumbWaveMission.Controller (game/scripts/missions/dumb_wave.gd) in native
// code: lane MB module MB9. See mb_dumb_wave.h. Each function follows the
// script's of the same name, statement for statement.

#include "mb_dumb_wave.h"

#include <godot_cpp/core/class_db.hpp>

#include <cmath>

using namespace godot;

namespace {

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline int64_t ceili(double v) { return int64_t(std::ceil(v)); }

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> list) {
	Dictionary d;
	for (const auto &p : list) {
		d[p.first] = p.second;
	}
	return d;
}

// GDScript's arr[i] for an index that may be -1 (the last element)
Variant at(const Array &a, int64_t i) { return a[i < 0 ? a.size() + i : i]; }

} // namespace

DumbWaveController::DumbWaveController() {
	rng.instantiate();
	spawn_rate = 1.0;
	state = "waiting";
	next_spawn = mb::INF;
	until = mb::INF;
}

void DumbWaveController::setup(const Dictionary &p_config, int64_t p_seed) {
	config = p_config;
	rng->set_seed(p_seed);
}

void DumbWaveController::_emit(const char *kind, const Dictionary &values) {
	Dictionary e;
	e["kind"] = kind;
	e["at"] = time;
	e.merge(values, true);
	events.push_back(e);
}

void DumbWaveController::emit(const String &kind, const Dictionary &values) {
	Dictionary e;
	e["kind"] = kind;
	e["at"] = time;
	e.merge(values, true);
	events.push_back(e);
}

Array DumbWaveController::take_events() {
	Array out = events;
	events = Array();
	return out;
}

Array DumbWaveController::begin() {
	_countdown(1, F(Dictionary(Array(config["waves"])[0])["countdown_s"]));
	return take_events();
}

int64_t DumbWaveController::pattern_wave(int64_t w) const {
	return mb::mini(w < 0 ? wave : w, I(config["wave_count"]));
}

double DumbWaveController::interval(int64_t w) const {
	w = w < 0 ? wave : w;
	const Dictionary r = at(config["waves"], pattern_wave(w) - 1);
	if (I(r["batch_count"]) == 1) {
		return 0.0;
	}
	const int64_t extra = mb::maxi(0, w - I(config["wave_count"]));
	const Dictionary loop = config["loop"];
	return mb::maxf(F(loop["min_interval_s"]), F(r["batch_interval_s"]) - double(extra) * F(loop["interval_decrement_s"])) / spawn_rate;
}

int64_t DumbWaveController::quota(int64_t w) const {
	w = w < 0 ? wave : w;
	if (w == 0) {
		return 0;
	}
	const int64_t base = I(Dictionary(at(config["waves"], pattern_wave(w) - 1))["spawn_total"]);
	const Dictionary loop = config["loop"];
	if (bool(loop["enabled"])) {
		return base + mb::maxi(0, w - I(config["wave_count"])) * I(loop.get("spawn_increment_per_wave", (int64_t)0));
	}
	return base;
}

void DumbWaveController::_countdown(int64_t w, double seconds) {
	wave = w;
	cycle = (w - 1) / I(config["wave_count"]);
	state = "countdown";
	until = time + seconds;
	last_number = Variant();
	_title_tick();
}

void DumbWaveController::_title_tick() {
	const int64_t number = mb::maxi(1, ceili(until - time - 1e-8));
	if (Variant(number) != last_number) {
		last_number = number;
		_emit("title", kv({ { "text", String::num_int64(number) } }));
	}
}

void DumbWaveController::_start_wave() {
	cycle = (wave - 1) / I(config["wave_count"]);
	state = "wave";
	row = at(config["waves"], pattern_wave(-1) - 1);
	alive = Dictionary();
	pending = 0;
	issued = 0;
	created = 0;
	const int64_t count = quota(-1);
	const int64_t n = I(row["batch_count"]);
	groups = Array();
	for (int64_t i = 0; i < n; i++) {
		groups.push_back((int64_t)1);
	}
	if (wave > I(config["wave_count"])) {
		const Array pool = row["batch_sizes"];
		groups = pool.duplicate();
		int64_t remaining = count;
		for (int64_t i = 0; i < groups.size(); i++) {
			remaining -= I(groups[i]);
		}
		while (remaining > 0) {
			const int64_t size = mb::mini(remaining, I(pool[rng->randi_range(0, int32_t(pool.size() - 1))]));
			groups.push_back(size);
			remaining -= size;
		}
		_shuffle(groups);
	} else if (row.has("batch_sizes") && count == I(row["spawn_total"])) {
		groups = Array(row["batch_sizes"]).duplicate();
		_shuffle(groups);
	} else {
		for (int64_t j = 0; j < count - n; j++) {
			const int64_t k = rng->randi_range(0, int32_t(n - 1));
			groups[k] = I(groups[k]) + 1;
		}
	}
	group_index = 0;
	next_spawn = time + F(config["first_flash_delay_s"]);
	const String title = String(config.get("title_format", "Wave {wave}")).replace("{wave}", String::num_int64(wave));
	_emit("title", kv({ { "text", title } }));
	_emit("wave_start", kv({ { "wave", wave }, { "pattern_wave", pattern_wave(-1) }, { "cycle", cycle }, { "total", count } }));
}

void DumbWaveController::_shuffle(Array list) {
	for (int64_t i = list.size() - 1; i > 0; i--) {
		const int64_t j = rng->randi_range(0, int32_t(i));
		const Variant t = list[i];
		list[i] = list[j];
		list[j] = t;
	}
}

void DumbWaveController::npc_created(int64_t identity) {
	pending = mb::maxi(0, pending - 1);
	created += 1;
	alive[identity] = true;
}

void DumbWaveController::npc_died(int64_t identity) {
	alive.erase(identity);
}

Array DumbWaveController::step(double dt) {
	const double end = time + dt;
	while (time < end - 1e-9) {
		if (state == "countdown") {
			_title_tick();
			const int64_t number = mb::maxi(1, ceili(until - time - 1e-8));
			const double boundary = mb::minf(end, mb::minf(until, until - double(number) + 1.0));
			time = mb::maxf(time + mb::minf(1e-8, end - time), boundary);
			if (time >= until - 1e-8) {
				time = until;
				_start_wave();
			}
		} else if (state == "wave") {
			while (group_index < groups.size() && next_spawn <= time + 1e-8) {
				const int64_t amount = I(groups[group_index]);
				group_index += 1;
				pending += amount;
				issued += amount;
				_emit("spawn_batch", kv({ { "wave", wave }, { "pattern_wave", pattern_wave(-1) }, { "cycle", cycle }, { "count", amount } }));
				next_spawn += interval(-1);
			}
			if (issued == quota(-1) && pending == 0 && alive.is_empty()) {
				_emit("wave_clear", kv({ { "wave", wave } }));
				if (wave >= I(config["wave_count"])) {
					if (!bool(Dictionary(config["loop"])["enabled"])) {
						state = "done";
						_emit("complete");
						time = end;
						break;
					}
					_countdown(wave + 1, F(Dictionary(config["loop"])["countdown_s"]));
				} else {
					_countdown(wave + 1, F(Dictionary(Array(config["waves"])[wave])["countdown_s"]));
				}
				continue;
			}
			time = group_index < groups.size() ? mb::minf(end, next_spawn) : end;
		} else {
			time = end;
		}
	}
	return take_events();
}

Dictionary DumbWaveController::status() const {
	return kv({ { "state", state }, { "wave", wave }, { "pattern_wave", pattern_wave(-1) }, { "cycle", cycle + 1 }, { "spawned", created },
			{ "pending", pending }, { "alive", alive.size() }, { "quota", quota(-1) } });
}

void DumbWaveController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "config", "seed"), &DumbWaveController::setup);
	ClassDB::bind_method(D_METHOD("emit", "kind", "values"), &DumbWaveController::emit, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("take_events"), &DumbWaveController::take_events);
	ClassDB::bind_method(D_METHOD("begin"), &DumbWaveController::begin);
	ClassDB::bind_method(D_METHOD("pattern_wave", "w"), &DumbWaveController::pattern_wave, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("interval", "w"), &DumbWaveController::interval, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("quota", "w"), &DumbWaveController::quota, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("npc_created", "identity"), &DumbWaveController::npc_created);
	ClassDB::bind_method(D_METHOD("npc_died", "identity"), &DumbWaveController::npc_died);
	ClassDB::bind_method(D_METHOD("step", "dt"), &DumbWaveController::step);
	ClassDB::bind_method(D_METHOD("status"), &DumbWaveController::status);
	MB_BIND(DumbWaveController, DICTIONARY, config)
	MB_BIND(DumbWaveController, OBJECT, rng)
	MB_BIND(DumbWaveController, FLOAT, spawn_rate)
	MB_BIND(DumbWaveController, FLOAT, time)
	MB_BIND(DumbWaveController, INT, wave)
	MB_BIND(DumbWaveController, INT, cycle)
	MB_BIND(DumbWaveController, STRING, state)
	MB_BIND(DumbWaveController, ARRAY, events)
	MB_BIND(DumbWaveController, DICTIONARY, alive)
	MB_BIND(DumbWaveController, INT, pending)
	MB_BIND(DumbWaveController, INT, issued)
	MB_BIND(DumbWaveController, INT, created)
	MB_BIND(DumbWaveController, FLOAT, next_spawn)
	MB_BIND(DumbWaveController, FLOAT, until)
	MB_BIND_VAR(DumbWaveController, last_number)
	MB_BIND(DumbWaveController, ARRAY, groups)
	MB_BIND(DumbWaveController, INT, group_index)
	MB_BIND(DumbWaveController, DICTIONARY, row)
}
