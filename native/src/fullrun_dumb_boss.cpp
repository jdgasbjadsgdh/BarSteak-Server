// The Undercity boss (Zomputer) in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/dumb_boss/controller.py DumbBossController and session.py
// DumbBossLiveSession over Dumb's actor host, bound to the run's boss room
// (eub_run/encounters.py create, route.EubPlannedPack.encounter_pack: the
// room's objects as templates, its bounds, doors and lifts in the scene).
// dumb_boss/params.py is read as literals over dumb_common's (its tail
// re-binds those names to dumb_common's params).

#include "fullrun_dumb_encounters.h"
#include "fullrun_boss_guard.h"

#include "fullrun_dumb.h"
#include "fullrun_gen.h"
#include "fullrun_pylit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>

using namespace godot;

namespace fullrun {
namespace dumb {

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
double num(const Variant &v) { return gen::num(v); }
Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
double pmax(double a, double b) { return b > a ? b : a; }
double pmin(double a, double b) { return b < a ? b : a; }
// round(x, n) as CPython formats it
double round_to(double x, int digits) {
	char buffer[64];
	std::snprintf(buffer, sizeof buffer, "%.*f", digits, x);
	return std::strtod(buffer, nullptr);
}
Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}
String source_text(Archive &archive, const std::string &path) {
	PackedByteArray bytes = archive.read(path);
	return String::utf8((const char *)bytes.ptr(), bytes.size());
}
std::array<double, 2> point_of(const Dictionary &P, const char *name) {
	Array a = P[name];
	return { num(a[0]), num(a[1]) };
}

// params.boss_eye_frame: the direction sprite for a grid move
Variant boss_eye_frame(const Dictionary &P, double dx, double dy) {
	if (dx == 0 && dy == 0) {
		return Variant();
	}
	double ang = py::mod(degrees(std::atan2(dy, dx)), 360.0);
	Array sectors = P["BOSS_EYE_SECTORS"];
	Dictionary frames = P["BOSS_EYE_FRAMES"];
	for (int64_t i = 0; i < sectors.size(); i++) {
		Array s = sectors[i];
		if (ang < num(s[0])) {
			return frames[s[1]];
		}
	}
	return frames["E"];
}

// dumb_boss/controller.py DumbBossController (the pack has no
// rules/behaviour.json or wave-timing.json: every table is params')
class BossController {
public:
	BossController(const Dictionary &p_params, const Dictionary &p_programs, const Dictionary &p_animations, int64_t p_boss_id, int64_t seed) :
			P(p_params), programs(p_programs), animations(p_animations), boss_id(p_boss_id), rng(seed) {
		Array g = P["STAGE_GATES"];
		for (int64_t i = 0; i < g.size(); i++) {
			gates.push_back(py::to_int(g[i]));
		}
		Array aw = P["ATTACK_WINDOW_S"];
		for (int64_t i = 0; i < aw.size(); i++) {
			attack_windows.push_back(num(aw[i]));
		}
		Array ww = P["WAVE_WINDOW_S"];
		for (int64_t i = 0; i < ww.size() && i < 4; i++) {
			wave_windows.push_back(num(ww[i]));
		}
		Array ws = P["WAVE_SPAWNS"];
		for (int64_t i = 0; i < ws.size(); i++) {
			wave_spawns.push_back(num(ws[i]));
		}
		// params.region_choices({}): every region at weight 1.0
		Dictionary regions = P["REGIONS"];
		Array names = regions.keys();
		for (int64_t i = 0; i < names.size(); i++) {
			region_names.push_back(names[i]);
		}
		motion_start = point_of(P, "ARENA_TOP");
	}
	Dictionary P, programs, animations;
	int64_t boss_id;
	PyRandom rng;
	std::vector<int64_t> gates;
	std::vector<double> attack_windows, wave_windows, wave_spawns;
	std::vector<String> region_names;

	double time = 0.0;
	std::string state = "waiting";
	double state_at = 0, state_until = 0;
	int64_t stage = 1;
	double stage_damage = 0., total_damage = 0.;
	Array pending;
	int64_t event_count = 0;
	bool has_heavy = false;
	int64_t heavy_id = 0;
	bool boss_spawned = false, finished = false, final_stage_cleared = false;
	int64_t waves = 0, spawned = 0;
	double next_move_at = 0, next_spawn_at = 0;
	struct Volley {
		int64_t left;
		double tick;
		int64_t slot;
		double fire_at, started;
	};
	std::map<std::string, Volley> volleys;
	std::map<std::string, double> next_volley;
	bool has_move_target = false;
	std::array<int64_t, 2> move_target{ 0, 0 };
	std::array<double, 2> motion_start;
	Dictionary motion;
	double motion_epoch = 0.;
	bool pending_stage = false;
	bool has_cycle_stage = false;
	int64_t cycle_stage = 1;
	bool slow_reveal_move = false;
	bool has_planned = false;
	std::array<int64_t, 2> planned{ 0, 0 };
	double next_eye_plan_at = INF;
	double spawn_interval = 0;
	int64_t wave_heavies = 0, spawns_left = 0;

	void emit(Dictionary e) {
		Dictionary out;
		out["kind"] = e["kind"];
		out["at"] = round_to(time, 6);
		Array keys = e.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (keys[i] != Variant("kind")) {
				out[keys[i]] = e[keys[i]];
			}
		}
		pending.push_back(out);
		event_count += 1;
	}
	Array drain() {
		Array out = pending;
		pending = Array();
		return out;
	}
	// getattr(self, 'cycle_stage', self.stage)
	int64_t current_cycle_stage() const { return has_cycle_stage ? cycle_stage : stage; }
	bool vulnerable() const { return (state == "descend" || state == "attack" || state == "recall_pause" || state == "recall") && boss_spawned; }
	bool armored() const { return stage <= 2; }
	int64_t gate() const { return gates[(size_t)(std::min(stage, (int64_t)gates.size()) - 1)]; }
	std::array<double, 2> arena(const char *name) const { return point_of(P, name); }
	double table(const char *name, int64_t index) const { return num(((Array)P[name])[index]); }

	Array begin() {
		if (state != "waiting") {
			return Array();
		}
		has_heavy = false;
		enter("intro");
		emit(dict({ { "kind", "heavy_create" }, { "objid", Variant() } }));
		return drain();
	}

	void npc_died(int64_t objid) {
		if (state == "intro" && has_heavy && objid == heavy_id) {
			emit(dict({ { "kind", "heavy_down" }, { "objid", objid } }));
			enter("opening");
		}
	}

	bool add_damage(int64_t value, int64_t objid) {
		if (objid != boss_id || !vulnerable() || value <= 0) {
			return false;
		}
		stage_damage += (double)value;
		total_damage += (double)value;
		return true;
	}

	std::array<double, 2> position() { return motion_position(motion_start.data(), motion, time - motion_epoch); }

	void emit_move(std::array<double, 2> point, double duration, bool eased = false, bool eye = false, double cruise_speed = 0) {
		auto start = position();
		has_move_target = true;
		move_target = { (int64_t)point[0], (int64_t)point[1] };
		Dictionary to = dict({ { "xmp", move_target[0] }, { "ymp", move_target[1] }, { "dt", py::round(duration * 1000) } });
		Dictionary move = dict({ { "to", to } });
		if (eased) {
			double speed = cruise_speed ? cruise_speed : table("GRID_CRUISE_SPEED", stage - 1);
			double distance = py::hypot(start[0] - point[0], start[1] - point[1]);
			Dictionary first = dict({ { "xmp", py::round(start[0] + (point[0] - start[0]) / 8) }, { "ymp", py::round(start[1] + (point[1] - start[1]) / 8) },
					{ "dt", (int64_t)(distance * .5 / speed * 1000) } });
			Dictionary last = dict({ { "xmp", to["xmp"] }, { "ymp", to["ymp"] }, { "dt", (int64_t)(distance * .875 / speed * 1000) } });
			Array points;
			points.push_back(first);
			points.push_back(last);
			move = dict({ { "waypoint", dict({ { "points", points } }) } });
		}
		motion_start = start;
		motion = move;
		motion_epoch = time;
		emit(dict({ { "kind", "boss_move" }, { "to", to }, { "move", move }, { "eye", eye } }));
	}

	void enter(const std::string &s) {
		state = s;
		state_at = time;
		state_until = INF;
		if (s == "opening") {
			state_until = time + .45;
		} else if (s == "birth") {
			emit(dict({ { "kind", "boss_create" } }));
			boss_spawned = true;
			state_until = time + .45;
		} else if (s == "descend") {
			// each appearance counts its own damage from here (USER-STATED
			// 2026-11-11; MEASURED, eub-boss-live.md: live, damage short of a
			// stage did not carry over): what hit the boss on its way out of
			// the last one (recall) does not count toward this one
			stage_damage = 0.0;
			emit(dict({ { "kind", "boss_show" } }));
			double duration = table("TRANSIT_BY_STAGE", current_cycle_stage() - 1);
			emit_move(arena("ARENA_CENTER"), duration);
			state_until = time + duration;
		} else if (s == "attack") {
			slow_reveal_move = pending_stage && stage == 3;
			has_planned = false;
			next_eye_plan_at = INF;
			if (pending_stage) {
				emit(dict({ { "kind", "stage" }, { "index", stage }, { "armor", armored() } }));
				pending_stage = false;
			}
			cycle_stage = stage;
			has_cycle_stage = true;
			state_until = time + attack_windows[(size_t)stage - 1];
			next_move_at = time + (slow_reveal_move ? .57 : 1.2);
			volleys.clear();
			next_volley.clear();
			Dictionary first = P["CHANNEL_FIRST_S"];
			next_volley["laser"] = time + num(first["laser"]);
			if (stage >= 3) {
				next_volley["drop"] = time + num(first["drop"]);
				next_volley["lob"] = time + num(first["lob"]);
			}
		} else if (s == "recall_pause") {
			next_eye_plan_at = INF;
			has_planned = false;
			motion_start = position();
			motion = Dictionary();
			motion_epoch = time;
			volleys.clear();
			emit(dict({ { "kind", "boss_move" }, { "move", Dictionary() }, { "to", Dictionary() } }));
			state_until = time + (stage == 5 ? 1.32 : 1.8);
		} else if (s == "recall") {
			auto target = arena("ARENA_RECALL");
			auto current = position();
			double distance = py::hypot(target[0] - current[0], target[1] - current[1]);
			double duration = pmax(0.05, distance / table("GRID_CRUISE_SPEED", cycle_stage - 1));
			emit_move(target, duration);
			state_until = time + duration;
		} else if (s == "ascend" || s == "wave_ascend") {
			double duration = table("TRANSIT_BY_STAGE", cycle_stage - 1);
			emit_move(arena("ARENA_TOP"), duration);
			state_until = time + duration;
		} else if (s == "wave_descend") {
			emit(dict({ { "kind", "boss_hide" } }));
			double duration = table("TRANSIT_BY_STAGE", cycle_stage - 1);
			emit_move(arena("ARENA_CENTER"), duration);
			state_until = time + duration;
		} else if (s == "wave") {
			waves += 1;
			int64_t st = current_cycle_stage();
			int64_t slot = std::min(st - 1, (int64_t)3);
			double window = wave_windows[(size_t)slot];
			int64_t count = std::max((int64_t)1, (int64_t)wave_spawns[(size_t)slot]);
			spawn_interval = table("WAVE_INTERVALS_S", slot);
			wave_heavies = 0;
			spawns_left = count;
			next_spawn_at = time + num(P["WAVE_FIRST_FLASH_S"]);
			state_until = time + window;
			emit(dict({ { "kind", "wave_begin" }, { "stage", st }, { "window", round_to(window, 2) }, { "mobs", count } }));
		} else if (s == "death") {
			emit(dict({ { "kind", "boss_defeated" } }));
			Variant pv = programs.get("programs", Variant());
			Dictionary progs = py::truthy(pv) ? (Dictionary)pv : Dictionary();
			Variant dv = progs.get("death", Variant());
			Dictionary death = py::truthy(dv) ? (Dictionary)dv : Dictionary();
			Variant d = death.get("duration_s", Variant());
			state_until = time + (py::truthy(d) ? num(d) : 6.0);
		} else if (s == "done") {
			state_until = time;
			finished = true;
		}
	}

	void leave_attack() {
		bool cleared = stage_damage >= (double)gate() - 1e-9;
		if (cleared) {
			emit(dict({ { "kind", "stage_cleared" }, { "stage", stage }, { "damage", round_to(stage_damage, 1) } }));
			if (stage >= (int64_t)gates.size()) {
				final_stage_cleared = true;
			} else {
				stage += 1;
				stage_damage = 0.0;
				pending_stage = true;
			}
		} else {
			emit(dict({ { "kind", "stage_incomplete" }, { "stage", stage }, { "damage", round_to(stage_damage, 1) }, { "gate", gate() } }));
			// USER-STATED 2026-11-11: an appearance short of its gate does not
			// progress, and the next appearance needs the whole gate again
			stage_damage = 0.0;
		}
		enter("recall_pause");
	}

	void leave_state() {
		std::string s = state;
		if (s == "opening") {
			emit(dict({ { "kind", "curtain_open" } }));
			state = "birth_wait";
			state_until = time + .45;
		} else if (s == "birth_wait") {
			enter("birth");
		} else if (s == "birth") {
			enter("descend");
		} else if (s == "descend") {
			enter("attack");
		} else if (s == "attack") {
			leave_attack();
		} else if (s == "recall_pause") {
			volleys.clear();
			enter("recall");
		} else if (s == "recall") {
			enter(final_stage_cleared ? "death" : "ascend");
		} else if (s == "ascend") {
			enter("wave_descend");
		} else if (s == "wave_descend") {
			enter("wave");
		} else if (s == "wave") {
			enter("wave_ascend");
		} else if (s == "wave_ascend") {
			enter("descend");
		} else if (s == "death") {
			enter("done");
		}
	}

	std::array<int64_t, 2> grid_point() {
		std::vector<std::array<int64_t, 2>> options;
		Array gx = P["BOSS_GRID_X"], gy = P["BOSS_GRID_Y"];
		for (int64_t i = 0; i < gx.size(); i++) {
			for (int64_t j = 0; j < gy.size(); j++) {
				std::array<int64_t, 2> p{ py::to_int(gx[i]), py::to_int(gy[j]) };
				if (!(has_move_target && p == move_target)) {
					options.push_back(p);
				}
			}
		}
		return options[(size_t)rng.choice_index((int64_t)options.size())];
	}

	std::vector<std::string> channels() const {
		if (stage >= 3) {
			return { "laser", "drop", "lob" };
		}
		return { "laser" };
	}

	double next_channel_event() {
		double m = pmin(pmin(next_move_at, state_until), next_eye_plan_at);
		for (auto &k : channels()) {
			auto v = volleys.find(k);
			if (v == volleys.end()) {
				auto n = next_volley.find(k);
				m = pmin(m, n == next_volley.end() ? time : n->second);
			} else {
				m = pmin(m, v->second.fire_at);
			}
		}
		return m;
	}

	void start_volley(const std::string &kind) {
		bool arm = stage <= 2;
		int64_t slot, charge_slot, shots;
		double charge, tick;
		Variant sound;
		if (kind == "laser") {
			Array choices = P[arm ? "LASER_VOLLEYS_ARMORED" : "LASER_VOLLEYS_EXPOSED"];
			Array pick = choices[rng.choice_index(choices.size())];
			slot = py::to_int(pick[0]);
			charge_slot = py::to_int(pick[1]);
			charge = num(P["LASER_CHARGE_S"]);
			shots = py::to_int(P[arm ? "LASER_SHOTS_ARMORED" : "LASER_SHOTS_EXPOSED"]);
			tick = num(P["LASER_TICK_S"]);
			sound = "dumb.bosslasercharge";
		} else if (kind == "drop") {
			slot = 3;
			charge = num(P["DROP_CHARGE_S"]);
			charge_slot = 3;
			shots = py::to_int(P["DROP_SHOTS"]);
			tick = num(P["DROP_TICK_S"]);
		} else {
			slot = 0;
			charge = 0.0;
			charge_slot = 0;
			shots = py::to_int(P["LOB_SHOTS"]);
			tick = num(P["LOB_TICK_S"]);
		}
		volleys[kind] = { shots, tick, slot, time + charge, time };
		int64_t time_ms = (int64_t)(charge * 1000);
		if (kind == "laser") {
			Variant tv = animations.get(arm ? "dumb.bossshield" : "dumb.boss", Variant());
			Array anims = py::truthy(tv) ? (Array)tv : Array();
			if (0 <= charge_slot && charge_slot < anims.size()) {
				Variant length = ((Dictionary)anims[charge_slot]).get("length", Variant());
				time_ms = py::truthy(length) ? py::to_int(length) : time_ms;
			}
		}
		emit(dict({ { "kind", "boss_charge" }, { "attack", py::str(kind) }, { "anim", charge_slot }, { "slot", charge_slot }, { "time_ms", time_ms },
				{ "sound", sound } }));
		if (charge <= 0) {
			volley_tick(kind);
			volley_done(kind);
		}
	}

	void volley_tick(const std::string &kind) {
		auto v = volleys.find(kind);
		if (v == volleys.end()) {
			return;
		}
		if (time + 1e-9 >= v->second.fire_at && v->second.left > 0) {
			v->second.left -= 1;
			v->second.fire_at += v->second.tick;
			emit(dict({ { "kind", "boss_attack" }, { "attack", py::str(kind) }, { "stage", stage }, { "slot", v->second.slot } }));
		}
	}

	void volley_done(const std::string &kind) {
		auto v = volleys.find(kind);
		if (v == volleys.end()) {
			return;
		}
		if (v->second.left <= 0 && time + 1e-9 >= v->second.fire_at) {
			double started = v->second.started;
			volleys.erase(v);
			Dictionary intervals = P["CHANNEL_INTERVAL_S"];
			Variant interval = intervals.get(py::str(kind), Variant());
			if (interval.get_type() != Variant::NIL) {
				next_volley[kind] = started + num(interval);
			} else {
				Array cd = P["BOSS_COOLDOWN_S"];
				next_volley[kind] = started + rng.uniform(num(cd[0]), num(cd[1]));
			}
		}
	}

	// self.move_target or params.ARENA_CENTER
	std::array<double, 2> current_target() const {
		if (has_move_target) {
			return { (double)move_target[0], (double)move_target[1] };
		}
		return arena("ARENA_CENTER");
	}

	void attack_tick() {
		if (stage >= 3 && time + 1e-9 >= next_eye_plan_at) {
			planned = grid_point();
			has_planned = true;
			auto current = current_target();
			Variant frame = boss_eye_frame(P, (double)planned[0] - current[0], (double)planned[1] - current[1]);
			if (py::truthy(frame)) {
				emit(dict({ { "kind", "boss_eye_show" }, { "frame", frame } }));
			}
			next_eye_plan_at = INF;
		}
		while (next_move_at <= time + 1e-9) {
			std::array<int64_t, 2> point = has_planned ? planned : grid_point();
			has_planned = false;
			auto current = current_target();
			double dx = (double)point[0] - current[0], dy = (double)point[1] - current[1];
			bool slow = slow_reveal_move;
			double speed = slow ? table("GRID_CRUISE_SPEED", 1) : table("GRID_CRUISE_SPEED", stage - 1);
			double duration = py::hypot(dx, dy) * 1.375 / speed;
			next_move_at = time + duration + table("GRID_DWELL_BY_STAGE", stage - 1);
			if (stage >= 3) {
				next_eye_plan_at = next_move_at - num(P["BOSS_EYE_LEAD_S"]);
			}
			emit_move({ (double)point[0], (double)point[1] }, duration, true, !slow, speed);
			slow_reveal_move = false;
		}
		for (auto &kind : channels()) {
			if (!volleys.count(kind)) {
				auto n = next_volley.find(kind);
				if (time + 1e-9 >= (n == next_volley.end() ? time : n->second)) {
					start_volley(kind);
				}
			} else {
				volley_tick(kind);
				volley_done(kind);
			}
		}
	}

	String pick_region() {
		std::vector<String> names;
		std::vector<double> weights;
		bool capped = wave_heavies >= py::to_int(P["WAVE_HEAVY_LIMIT"]);
		for (auto &n : region_names) {
			if (!capped || n != "center_heavy") {
				names.push_back(n);
				weights.push_back(1.0);
			}
		}
		String region = names[(size_t)rng.choices_weighted(weights, 1)[0]];
		if (region == "center_heavy") {
			wave_heavies += 1;
		}
		return region;
	}

	void wave_tick() {
		Array sizes = P["WAVE_BATCH_SIZES"], bw = P["WAVE_BATCH_WEIGHTS"];
		std::vector<double> weights;
		for (int64_t i = 0; i < bw.size(); i++) {
			weights.push_back(num(bw[i]));
		}
		while (next_spawn_at <= time + 1e-9 && next_spawn_at < state_until) {
			next_spawn_at += spawn_interval;
			int64_t batch = py::to_int(sizes[rng.choices_weighted(weights, 1)[0]]);
			for (int64_t i = 0; i < batch; i++) {
				String region = pick_region();
				emit(dict({ { "kind", "wave_spawn" }, { "region", region }, { "stage", current_cycle_stage() } }));
				spawned += 1;
			}
		}
	}

	Array step(double dt) {
		double end = time + dt;
		int64_t guard = 0;
		while (time < end - 1e-9 && !finished) {
			guard += 1;
			if (guard > 10000) {
				break; // Python raises: the controller did not converge
			}
			double limit = end;
			if (state == "attack") {
				attack_tick();
				limit = pmin(limit, next_channel_event());
			} else if (state == "wave") {
				wave_tick();
				limit = pmin(pmin(limit, next_spawn_at), state_until);
			} else if (state == "intro") {
				break;
			} else {
				limit = pmin(limit, state_until);
			}
			if (state == "waiting") {
				break;
			}
			time = pmax(time, pmin(limit, end));
			if (time >= state_until - 1e-9 && std::isfinite(state_until)) {
				leave_state();
			} else if (time >= end - 1e-9) {
				break;
			}
		}
		time = pmax(time, end);
		return drain();
	}

	Dictionary status() {
		return dict({ { "map", "dumb_boss" }, { "state", py::str(state) }, { "time", round_to(time, 3) }, { "stage", stage }, { "stages", (int64_t)gates.size() },
				{ "armor", armored() }, { "stage_damage", round_to(stage_damage, 1) }, { "gate", gate() }, { "total_damage", round_to(total_damage, 1) },
				{ "waves", waves }, { "spawned", spawned }, { "boss_spawned", boss_spawned }, { "finished", finished }, { "events", event_count },
				{ "evidence", "stages: player-reported gates; windows: calibrated recordings" } });
	}
};

// dumb_boss/session.py DumbBossLiveSession
class BossSession : public Runtime, public DumbHost {
public:
	static constexpr int64_t NATIVE_BOSS_HP = 90000;

	Transport *server;
	Bridge *live_bridge;
	DeltaBatch own_batch;
	OrderedMap<int64_t, Actor> own_actors;
	std::set<int64_t> own_retired;
	PyRandom own_rng;
	std::unique_ptr<SupplyDrops> own_supplies;
	Dictionary bp; // dumb_boss/params.py
	Dictionary scene, entities;
	int64_t seed, boss_id;
	double room_time_ = 0., frame_start_ = 0.;
	int64_t next_id_ = 0;
	std::string phase = "waiting";
	std::unique_ptr<BossController> controller;
	double wire_ms = 0.;
	int64_t sent_ms = 0, frames = 0, sequence = 0;
	struct Queued {
		double at;
		int64_t seq;
		Dictionary action;
		bool operator>(const Queued &o) const { return at > o.at || (at == o.at && seq > o.seq); }
	};
	std::vector<Queued> queue; // heapq of (at, seq, action)
	std::map<int64_t, Dictionary> lifts;
	bool has_eye = false;
	int64_t boss_eye = 0;

	BossSession(Transport *p_server, Bridge *p_bridge, Archive &archive, const std::string &root, const Dictionary &room, int64_t p_seed) :
			server(p_server), live_bridge(p_bridge), own_batch(p_server->layouts, 1), own_rng(p_seed), seed(p_seed) {
		layouts = p_server->layouts;
		actors = &own_actors;
		retired = &own_retired;
		batch = &own_batch;
		rng = &own_rng;
		bridge = live_bridge;
		own_supplies = std::make_unique<SupplyDrops>(server, &error, "dumb_boss", SupplyDrops::os_random());
		supplies = own_supplies.get();
		params = py_literals(py::utf8(source_text(archive, "localserver/maps/dumb_common/params.py")));
		tick_params = params;
		bp = params.duplicate(false);
		Dictionary own = py_literals(py::utf8(source_text(archive, "localserver/maps/dumb_boss/params.py")));
		Array ok = own.keys();
		for (int64_t i = 0; i < ok.size(); i++) {
			bp[ok[i]] = own[ok[i]];
		}
		// MEASURED 2026-11-11 (SBPE live captures, 6 Elite Underground Base fights: side-session-notes eub-boss-live.md) and USER-STATED ("eub is 15k dmg per stage, as in every time the boss comes out u need to do 15k damage"): every stage's gate is 15000. r4's [15000, 15000, 20000, 20000, 20000] does not fit them: stage 5 passed with 17,394 dealt in its window.
		Array gates;
		for (int64_t i = 0; i < 5; i++) {
			gates.push_back((int64_t)15000);
		}
		bp["STAGE_GATES"] = gates;
		{
			// (ub_run's archive: the normal values, fullrun_ub.cpp; the
			// common params first, then the boss's own over them)
			Variant common = params, own_params = bp;
			archive.apply(common, "localserver/maps/dumb_common/params.py");
			archive.apply(own_params, "localserver/maps/dumb_boss/params.py");
		}
		npc_regions = bp["REGIONS"];
		scene = py::deepcopy(archive.json(root + "scene.json"));
		entities = py::deepcopy(archive.json(root + "entities.json"));
		pack.programs = py::deepcopy(archive.json(root + "programs.json"));
		pack.archetypes = archive.has(root + "archetypes.json") ? (Dictionary)py::deepcopy(archive.json(root + "archetypes.json")) : Dictionary();
		pack.animations = archive.has(root + "animation-points.json") ? (Dictionary)((Dictionary)archive.json(root + "animation-points.json"))["vids"] : Dictionary();
		boss_id = py::to_int(scene["boss_id"]);
		// encounter_pack: the room's objects are the templates
		Dictionary metadata = room["metadata"];
		scene["bounds_mp"] = py::deepcopy(metadata["bounds_mp"]);
		Dictionary objects = room["objects"];
		Array ids = objects.keys(), doors;
		for (int64_t i = 0; i < ids.size(); i++) {
			if (((Dictionary)objects[ids[i]]).get("vid", Variant()) == Variant("dumb.closedDoor")) {
				doors.push_back(ids[i]);
			}
		}
		scene["doors"] = doors;
		scene["elevators"] = ((Dictionary)room["mechanics"])["elevators"];
		for (const char *k : { "spawns", "npcs", "shots", "native_damage", "native_destroy", "splits", "cap_skips", "wall_hits", "lifetime" }) {
			counts.set(k, 0);
		}
		next_id_ = gen::max_key(objects) + 1000;
		for (int64_t i = 0; i < ids.size(); i++) {
			Dictionary p = objects[ids[i]];
			if (py::eq(p.get("terraintype", Variant()), (int64_t)1)) {
				walls.push_back({ num(pget(p, "xmp")), num(pget(p, "ymp")), num(pget(p, "wmp")), num(pget(p, "hmp")), 1 });
			}
		}
		Array b = scene["bounds_mp"];
		for (int i = 0; i < 4; i++) {
			bounds[i] = num(b[i]);
		}
		own_batch.clear();
		for (int64_t i = 0; i < ids.size(); i++) {
			base_add_actor(py::to_int(ids[i]), objects[ids[i]], 0., "static");
		}
	}

	double room_time() const override { return room_time_; }
	double frame_start() const override { return frame_start_; }
	int64_t &next_id() override { return next_id_; }
	DeltaBatch *delta_batch() override { return &own_batch; }
	void set_bridge(Bridge *p) override {
		live_bridge = p;
		bridge = p;
	}

	void enqueue(double at, const Dictionary &action) {
		sequence += 1;
		queue.push_back({ at, sequence, action });
		std::push_heap(queue.begin(), queue.end(), std::greater<Queued>());
	}

	void npc_died(int64_t objid, Actor &row, double at, const Variant &reason) override {
		DumbHost::npc_died(objid, row, at, reason);
		if (controller) {
			controller->npc_died(objid);
		}
	}

	// DumbActorHost._command
	void command(int64_t objid, const Dictionary &cmd, double at) {
		Actor *row = actor(objid);
		if (row == nullptr) {
			return;
		}
		int64_t off = offset(at);
		Variant change_v = cmd.get("modifyprops", Variant());
		if (py::truthy(change_v)) {
			Dictionary change = change_v;
			int64_t prop = py::to_int(change["property"]);
			if (prop == 19 || prop == 20) {
				return;
			}
			Variant intval = change.get("intval", Variant()), boolval = change.get("boolval", Variant()), stringval = change.get("stringval", Variant());
			String type;
			Variant message;
			if ((prop == 41 || prop == 49) && change.has("decoded")) {
				type = prop == 41 ? "Properties_Move" : "AnimationProperties";
				Dictionary decoded = change["decoded"];
				if (prop == 41) {
					move_row(objid, decoded, at);
				}
				message = dumb_normalize(*layouts, type, decoded, &error);
			}
			batch_modify(objid, prop, intval, boolval, stringval, type, message, off);
			if (prop == 43) {
				row->vid = change.get("stringval", "");
			}
		}
		Variant sound = cmd.get("playsound", Variant());
		if (py::truthy(sound)) {
			own_batch.sound(objid, ((Dictionary)sound)["soundname"], off);
		}
		if (cmd.has("movetoxmp") || cmd.has("movetoymp")) {
			auto p = position(objid, at);
			Variant tx = cmd.has("movetoxmp") ? cmd["movetoxmp"] : Variant(p[0]);
			Variant ty = cmd.has("movetoymp") ? cmd["movetoymp"] : Variant(p[1]);
			Variant mdt = cmd.get("movetodt", Variant());
			int64_t duration = std::max((int64_t)1, py::truthy(mdt) ? py::to_int(mdt) : (int64_t)50);
			own_batch.move_to(objid, (int64_t)num(tx), (int64_t)num(ty), duration, off);
			move_row(objid, dict({ { "to", dict({ { "xmp", tx }, { "ymp", ty }, { "dt", duration } }) } }), at);
		}
	}

	void command_vid(int64_t objid, const String &vid, double at) {
		command(objid, dict({ { "modifyprops", dict({ { "property", (int64_t)43 }, { "stringval", vid } }) } }), at);
	}

	// _nearest_pad: the telepad graphic closest to a player point
	std::optional<int64_t> nearest_pad(double x, double y) {
		std::optional<int64_t> best;
		double best_d = 0;
		for (int64_t objid : actors->order) {
			Actor *row = actor(objid);
			if (row->props.get("vid", Variant()) != Variant("dumb.telepad")) {
				continue;
			}
			auto p = position(objid, room_time_);
			double dd = py::hypot(p[0] + num(pget(row->props, "wmp")) / 2 - x, p[1] + num(pget(row->props, "hmp")) / 2 - y);
			if (!best || dd < best_d) {
				best = objid;
				best_d = dd;
			}
		}
		return best;
	}

	// _teleport_fx: runtime dumb.teleportfx, 70x150 px at z -5 for 594 ms
	void teleport_fx(double x, double y, double at) {
		auto pad = nearest_pad(x, y);
		if (pad) {
			Actor *row = actor(*pad);
			auto p = position(*pad, at);
			double off = (num(pget(row->props, "wmp")) - 17920) / 2;
			x = p[0] + off;
			y = p[1] + off;
			own_batch.sound(*pad, "dumb.teleportenemy", offset(at));
		}
		next_id_ += 1;
		int64_t objid = next_id_;
		Dictionary props = dict({ { "xmp", x }, { "ymp", y }, { "wmp", (int64_t)17920 }, { "hmp", (int64_t)38400 }, { "z", (int64_t)-5 },
				{ "lifetime", (int64_t)594 }, { "vid", "dumb.teleportfx" } });
		Actor &row = base_add_actor(objid, props, at, "fx");
		d(row).has_expire = true;
		d(row).expire = at + 0.594;
		own_batch.create(objid, wire_props(props), 0, offset(at));
	}

	// _spawn_heavy: the room's own heavy wakes (never a second copy)
	void spawn_heavy(double at) {
		std::optional<int64_t> found;
		for (int64_t i : actors->order) {
			Actor *r = actor(i);
			if (r->props.get("vid", Variant()) == Variant("dumb.heavy") && d(*r).kind == "static") {
				found = i;
				break;
			}
		}
		if (!found) {
			return;
		}
		int64_t objid = *found;
		Actor &row = *actor(objid);
		DumbRow &r = d(row);
		r.kind = "npc";
		r.npc = true;
		row.hp = row.props.get("hitpoints", Variant());
		Array target = bp["ARENA_CENTER_HEAVY"];
		int64_t tx = py::to_int(target[0]), ty = py::to_int(target[1]);
		if (py::to_int(row.props.get("xmp", tx)) != tx) {
			row.props["xmp"] = tx;
			row.pos[0] = (double)tx;
			row.pos[1] = (double)ty;
			r.start[0] = (double)tx;
			r.start[1] = (double)ty;
			r.sent[0] = (double)tx;
			r.sent[1] = (double)ty;
			own_batch.move_to(objid, tx, ty, (int64_t)1, offset(at));
		}
		double x = num(pget(row.props, "xmp"));
		r.ai = dict({ { "species", "heavy" }, { "dir", (int64_t)-1 }, { "next_shot_at", at + 1.2 }, { "min_x", x - 24576 }, { "max_x", x + 24576 } });
		if (controller) {
			controller->has_heavy = true;
			controller->heavy_id = objid;
		}
	}

	void create_boss(double at) {
		Variant iv = pack.programs.get("intro", Variant());
		Array pattern = py::truthy(iv) ? (Array)iv : Array();
		Array parts;
		for (int64_t i = 0; i < pattern.size(); i++) {
			Dictionary item = pattern[i];
			Dictionary props = py::deepcopy(item["props"]);
			int64_t oid = py::to_int(item["objid"]);
			if (oid == boss_id) {
				props["hitpoints"] = boss_hitpoints();
				props["maxhitpoints"] = boss_max();
			}
			base_add_actor(oid, props, at, oid == boss_id ? "boss" : "part");
			own_batch.create(oid, wire_props(props), 0, offset(at));
			if (oid != boss_id) {
				parts.push_back(oid);
			}
		}
		scene["boss_parts"] = parts;
		has_eye = false;
		for (int64_t i = 0; i < parts.size(); i++) {
			Actor *r = actor(py::to_int(parts[i]));
			if (py::eq(r->props.get("wmp", Variant()), (int64_t)37120) && !py::truthy(r->props.get("vid", Variant()))) {
				has_eye = true;
				boss_eye = py::to_int(parts[i]);
				break;
			}
		}
	}

	void wave_spawn(const String &region, double at) {
		Dictionary regions = bp["REGIONS"];
		if (!regions.has(region)) {
			return;
		}
		Dictionary spec = regions[region];
		Array allowed = spec["allowed"];
		// params.species_weights({}, region, allowed): each 1.0 / len
		double total = 0;
		for (int64_t i = 0; i < allowed.size(); i++) {
			total += 1.0;
		}
		std::vector<double> weights((size_t)allowed.size(), 1.0 / (total ? total : 1.0));
		String species = allowed[rng->choices_weighted(weights, 1)[0]];
		Variant pv = species_props(species);
		Dictionary props = py::truthy(pv) ? (Dictionary)pv : Dictionary();
		Array rect = spec["rect"];
		// the rects, bounds and sizes are ints: Python keeps x an int
		int64_t pw = py::to_int(pget(props, "wmp")), ph = py::to_int(pget(props, "hmp"));
		int64_t r0 = py::to_int(rect[0]), r1 = py::to_int(rect[1]), r2 = py::to_int(rect[2]);
		int64_t b0 = (int64_t)bounds[0], b2 = (int64_t)bounds[2];
		int64_t lo = std::max(b0 + 8192, r0 + 2048);
		int64_t hi = std::min(b2 - 8192 - pw, r0 + r2 - pw);
		int64_t width = std::max((int64_t)0, hi - lo);
		int64_t x = lo + (int64_t)(rng->random() * (double)std::max((int64_t)1, width));
		int64_t surface = r1;
		int64_t npc_y = surface - ph;
		Dictionary fx = bp["TELEPORT_FX"];
		bool large = species == "heavy";
		int64_t fx_w = large ? pw : py::to_int(fx["wmp"]), fx_h = large ? ph : py::to_int(fx["hmp"]);
		Dictionary fx_props = dict({ { "xmp", x + py::floordiv(pw - fx_w, (int64_t)2) }, { "ymp", surface - fx_h }, { "wmp", fx_w }, { "hmp", fx_h },
				{ "z", (int64_t)-5 }, { "lifetime", fx["lifetime_ms"] }, { "vid", large ? Variant("dumb.largeteleportfxenemy") : fx["vid"] } });
		next_id_ += 1;
		int64_t fxid = next_id_;
		Actor &row = base_add_actor(fxid, fx_props, at, "fx");
		d(row).has_expire = true;
		d(row).expire = at + num(fx["lifetime_ms"]) / 1000.;
		own_batch.create(fxid, wire_props(fx_props), 0, offset(at));
		own_batch.sound(fxid, "dumb.teleportenemy", offset(at));
		enqueue(at + num(fx["delay_s"]), dict({ { "kind", "npc_spawn" }, { "species", species }, { "x", x }, { "y", npc_y } }));
	}

	void apply_stage(int64_t stage, bool armor, double at) {
		Actor *boss = actor(boss_id);
		if (boss == nullptr) {
			return;
		}
		int64_t armor_value = armor ? py::to_int(bp["BOSS_ARMOR"]) : 0;
		own_batch.modify(boss_id, "ARMOR", armor_value, Variant(), Variant(), String(), Variant(), offset(at));
		boss->props["armor"] = armor_value;
		String vid = armor ? "dumb.bossshield" : "dumb.boss";
		if (boss->vid != vid) {
			command_vid(boss_id, vid, at);
		}
		if (!armor && stage == 3) {
			own_batch.sound(boss_id, "dumb.bossreveal", offset(at));
			anim(boss_id, 9, 396, at);
		}
	}

	void eye_show(const Variant &frame, double at) {
		Actor *row = has_eye ? actor(boss_eye) : nullptr;
		if (row == nullptr) {
			return;
		}
		if (Variant(row->vid) != frame) {
			command_vid(boss_eye, frame, at);
		}
		own_batch.modify(boss_eye, "DRAW", Variant(), true, Variant(), String(), Variant(), offset(at));
		row->props["draw"] = true;
	}

	void eye_hide(double at) {
		Actor *row = has_eye ? actor(boss_eye) : nullptr;
		if (row == nullptr || !py::truthy(row->props.get("draw", Variant()))) {
			return;
		}
		own_batch.modify(boss_eye, "DRAW", Variant(), false, Variant(), String(), Variant(), offset(at));
		row->props["draw"] = false;
	}

	// _boss_pose: the wave/attack transition (back sprite, hidden hardware)
	void boss_pose(bool hidden, double at) {
		Actor *boss = actor(boss_id);
		if (boss == nullptr) {
			return;
		}
		int64_t stage = controller ? controller->stage : 1;
		if (controller && controller->pending_stage && controller->state == "descend") {
			stage = controller->current_cycle_stage();
		}
		String vid;
		int64_t prop11;
		bool draw;
		if (hidden) {
			bool arm = (controller ? controller->current_cycle_stage() : stage) <= 2;
			vid = arm ? "dumb.bossshieldback" : "dumb.bossback";
			prop11 = py::to_int(bp["BOSS_PROP11_HIDDEN"]);
			draw = false;
		} else {
			vid = stage >= 3 ? "dumb.boss" : "dumb.bossshield";
			prop11 = py::to_int(bp["BOSS_PROP11_ACTIVE"]);
			draw = true;
		}
		if (boss->vid != vid) {
			command_vid(boss_id, vid, at);
		}
		own_batch.modify(boss_id, (int64_t)11, prop11, Variant(), Variant(), String(), Variant(), offset(at));
		if (hidden) {
			eye_hide(at);
		}
		for (int64_t part : { 86, 87, 88, 89, 90 }) {
			Actor *p = actor(part);
			if (p != nullptr) {
				p->props["draw"] = draw;
				own_batch.modify(part, "DRAW", Variant(), draw, Variant(), String(), Variant(), offset(at));
			}
		}
	}

	// _boss_eye_plan: the frame BOSS_EYE_LEAD_S before the hop, hidden
	// BOSS_EYE_HOLD_S after it lands
	void eye_plan(const Dictionary &decoded, double at) {
		if (!has_eye || actor(boss_eye) == nullptr) {
			return;
		}
		int64_t stage = controller ? controller->stage : 1;
		if (stage < 3) {
			return;
		}
		Variant wp = decoded.get("waypoint", Variant());
		Dictionary waypoint = py::truthy(wp) ? (Dictionary)wp : Dictionary();
		Variant pv = waypoint.get("points", Variant());
		Array points = py::truthy(pv) ? (Array)pv : Array();
		Variant tv = decoded.get("to", Variant());
		Dictionary to = py::truthy(tv) ? (Dictionary)tv : Dictionary();
		double dx, dy, duration = 0;
		auto sum_dt = [&]() {
			double s = 0;
			for (int64_t i = 0; i < points.size(); i++) {
				Variant v = ((Dictionary)points[i]).get("dt", Variant());
				s += py::truthy(v) ? num(v) : 0.;
			}
			return s / 1000.;
		};
		if (points.size() >= 2) {
			Dictionary a = points[points.size() - 1], b = points[points.size() - 2];
			dx = num(pget(a, "xmp")) - num(pget(b, "xmp"));
			dy = num(pget(a, "ymp")) - num(pget(b, "ymp"));
			duration = sum_dt();
		} else if (points.size() == 1) {
			auto bpos = position(boss_id, at);
			Dictionary a = points[0];
			dx = num(pget(a, "xmp", bpos[0])) - bpos[0];
			dy = num(pget(a, "ymp", bpos[1])) - bpos[1];
			duration = sum_dt();
		} else if (to.has("xmp")) {
			auto bpos = position(boss_id, at);
			dx = num(to["xmp"]) - bpos[0];
			dy = num(to["ymp"]) - bpos[1];
			Variant v = to.get("dt", Variant());
			duration = (py::truthy(v) ? num(v) : 0.) / 1000.;
		} else {
			return;
		}
		Variant frame = boss_eye_frame(bp, dx, dy);
		if (frame.get_type() == Variant::NIL) {
			return;
		}
		double show_at = pmax(room_time_, at - num(bp["BOSS_EYE_LEAD_S"]));
		if (show_at <= at + 1e-9) {
			eye_show(frame, at);
		} else {
			enqueue(show_at, dict({ { "kind", "boss_eye" }, { "frame", frame } }));
		}
		enqueue(at + duration + num(bp["BOSS_EYE_HOLD_S"]), dict({ { "kind", "boss_eye_hide" } }));
	}

	std::vector<int64_t> parts_of(const String &vid) {
		std::vector<int64_t> out;
		for (int64_t i : actors->order) {
			Actor *r = actor(i);
			if (d(*r).kind == "part" && r->props.get("vid", Variant()) == Variant(vid)) {
				out.push_back(i);
			}
		}
		return out;
	}

	void boss_charge(const Dictionary &event, double at) {
		Variant attack = event.get("attack", Variant());
		Variant av = event.get("anim", Variant()), tv = event.get("time_ms", Variant());
		int64_t animid = py::truthy(av) ? py::to_int(av) : 0;
		int64_t time_ms = py::truthy(tv) ? py::to_int(tv) : 0;
		Variant slot = event.get("slot", Variant());
		if (attack == Variant("laser")) {
			if (py::truthy(event.get("sound", Variant()))) {
				own_batch.sound(boss_id, event["sound"], offset(at));
			}
			if (animid) {
				anim(boss_id, slot.get_type() != Variant::NIL ? py::to_int(slot) : animid, time_ms, at);
			}
		} else if (attack == Variant("drop")) {
			for (int64_t part : parts_of("dumb.launcher")) {
				anim(part, animid ? animid : 3, time_ms ? time_ms : 1980, at);
			}
		}
	}

	void boss_attack(const String &attack, double at, const Variant &slot_in) {
		Actor *boss = actor(boss_id);
		if (boss == nullptr) {
			return;
		}
		auto bpos = position(boss_id, at);
		double bx = bpos[0], by = bpos[1];
		double bw = num(pget(boss->props, "wmp", (int64_t)98304)), bh = num(pget(boss->props, "hmp", (int64_t)81920));
		Dictionary projectiles = params["PROJECTILES"];
		if (attack == "laser") {
			Dictionary t = projectiles["laserbullet"];
			String vid = boss->vid;
			int64_t slot = slot_in.get_type() == Variant::NIL ? (vid == "dumb.bossshield" ? 1 : 6) : py::to_int(slot_in);
			struct Point {
				double x, y;
				int64_t angle;
			};
			// pack.emit_points(vid, slot, (bx, by), (bw, bh)), facing 0
			std::vector<Point> points;
			Array anims = pack.animations.get(vid, Array());
			if (0 <= slot && slot < anims.size()) {
				Array pts = ((Dictionary)anims[slot])["points"];
				for (int64_t i = 0; i < pts.size(); i++) {
					Dictionary p = pts[i];
					Variant angle = p.get("angle", Variant());
					points.push_back({ bx + bw / 2 + num(p["x"]) * 256, by + bh + num(p["y"]) * 256, py::truthy(angle) ? py::to_int(angle) : 0 });
				}
			}
			if (points.empty()) {
				points = { { bx + bw / 2 - 214 * 256, by + bh - 239 * 256, 180 }, { bx + bw / 2 - 212 * 256, by + bh - 123 * 256, 180 },
					{ bx + bw / 2 + 197 * 256, by + bh - 239 * 256, 0 }, { bx + bw / 2 + 196 * 256, by + bh - 123 * 256, 0 } };
			}
			anim(boss_id, slot, vid == "dumb.bossshield" ? 100 : 75, at);
			double sped = num(bp["LASER_SPED_MP_S"]);
			for (auto &p : points) {
				int64_t facing = p.angle;
				ShotArgs a;
				a.has_position = true;
				a.position[0] = p.x - num(t["wmp"]) / 2;
				a.position[1] = p.y - num(t["hmp"]) / 2;
				a.has_vel = true;
				a.vel[0] = facing == 0 ? sped : -sped;
				a.vel[1] = 0.;
				auto oid = spawn_shot("laserbullet", boss_id, at, a);
				if (oid) {
					own_batch.sound(*oid, "dumb.lasergen", offset(at));
					own_batch.modify(*oid, "POSE", (int64_t)2, Variant(), Variant(), String(), Variant(), offset(at));
					own_batch.modify(*oid, "FACING", facing, Variant(), Variant(), String(), Variant(), offset(at));
				}
			}
		} else if (attack == "drop") {
			Array mouths = bp["DROP_MOUTHS_MP"];
			for (int64_t part : parts_of("dumb.launcher")) {
				Actor *row = actor(part);
				if (row == nullptr) {
					continue;
				}
				auto p = position(part, at);
				double pw = num(pget(row->props, "wmp")), ph = num(pget(row->props, "hmp"));
				anim(part, 0, 594, at);
				for (int64_t m = 0; m < mouths.size(); m++) {
					ShotArgs a;
					a.has_position = true;
					a.position[0] = p[0] + pw / 2 + num(mouths[m]) - 8192. / 2;
					a.position[1] = p[1] + ph / 2 - 8192. / 2;
					a.has_vel = true;
					a.vel[0] = 0.;
					a.vel[1] = num(bp["MUNITIONS_DROP_SPED"]);
					auto shot = spawn_shot("munitions", part, at, a);
					if (shot && actor(*shot) != nullptr) {
						d(*actor(*shot)).bounce = true;
					}
				}
			}
		} else if (attack == "lob") {
			Dictionary t = projectiles["tankmunitions"];
			Array vxu = bp["LOB_VX_UNITS"], vyu = bp["LOB_VY_UNITS"], au = bp["LOB_ACCEL_UNITS"];
			for (int64_t part : parts_of("dumb.lobber")) {
				Actor *row = actor(part);
				if (row == nullptr) {
					continue;
				}
				auto p = position(part, at);
				double pw = num(pget(row->props, "wmp")), ph = num(pget(row->props, "hmp"));
				anim(part, 0, 462, at);
				double vx = rng->uniform(num(vxu[0]), num(vxu[1]));
				if (rng->random() < 0.5) {
					vx = -vx;
				}
				double vy = -rng->uniform(num(vyu[0]), num(vyu[1]));
				double accel = rng->uniform(num(au[0]), num(au[1]));
				ShotArgs a;
				a.has_position = true;
				a.position[0] = p[0] + pw / 2 - num(t["wmp"]) / 2;
				a.position[1] = p[1] + ph / 2 - num(t["hmp"]) / 2;
				a.has_vel = true;
				a.vel[0] = vx * num(bp["LOB_VELOCITY_MP"]);
				a.vel[1] = vy * num(bp["LOB_VELOCITY_MP"]);
				a.has_accel = true;
				a.accel[0] = 0.;
				a.accel[1] = accel * num(bp["LOB_ACCEL_MP"]);
				spawn_shot("tankmunitions", part, at, a);
			}
		}
	}

	// _boss_hitpoints (dumb_boss.gd): the gates still to clear, the current
	// one less the damage it has accepted (at most the gate). Counting all
	// damage let early overflow pin the HP at 1 with later gates owed, and the
	// original client reports at most an object's HP per hit.
	// USER-STATED 2026-11-11: "eub is 15k dmg per stage, as in every time the
	// boss comes out u need to do 15k damage or else teh boss doesn't
	// progeress." Each appearance needs its stage's whole gate: damage short of
	// it does not carry over (leave_attack), and the boss shows that
	// appearance's damage to go (HITPOINTS gate - damage, MAXHITPOINTS the gate)
	// from the moment it comes out. The original client predicts the hits, so
	// they show; once the gate is dealt the boss refuses damage for the rest of
	// the window (sync_boss_guard, retail_game.gd _refusing), and the next
	// appearance shows its gate again.
	int64_t boss_hitpoints() {
		if (!controller) {
			return boss_max();
		}
		if (controller->final_stage_cleared) {
			return 0;
		}
		double gate = (double)controller->gate();
		return std::max((int64_t)1, py::round(gate - std::min(controller->stage_damage, gate)));
	}
	int64_t boss_max() { return controller ? controller->gate() : (int64_t)num(((Array)bp["STAGE_GATES"])[0]); }

	// The Dumbacon takes damage only in its windows (vulnerable()) and up to
	// the current gate (a stage advances at the window's end). The rule and
	// what a refusal does: fullrun_boss_guard.h.
	BossGuard guard;
	void sync_boss_guard(double) {
		bool active = controller && controller->boss_spawned && !controller->final_stage_cleared && actor(boss_id) != nullptr;
		guard.sync(active, active && controller->vulnerable(),
				active && BossGuard::spent(controller->stage_damage, (double)controller->gate()));
	}

	void boss_defeated(double at) {
		own_batch.modify(boss_id, "HITPOINTS", (int64_t)0, Variant(), Variant(), String(), Variant(), offset(at));
		// (no INVULNERABLE: MEASURED 2026-11-11 (6 live Elite Underground Base fights, side-session-notes eub-boss-live.md): the live boss is never INVULNERABLE (property 31 never sent); its only hit-point update is HITPOINTS 0 at its death. USER-DECIDED: "Just do it like the real game".)
		eye_hide(at);
		Dictionary programs = pack.programs.get("programs", Dictionary());
		Dictionary program = programs.get("death", Dictionary());
		Array events = program.get("events", Array());
		for (int64_t i = 0; i < events.size(); i++) {
			Dictionary e = events[i];
			enqueue(at + num(e["t"]), dict({ { "kind", "death_script" }, { "event", e } }));
		}
	}

	void controller_event(const Dictionary &event) {
		String kind = event["kind"];
		double at = num(event["at"]);
		if (kind == "heavy_create") {
			spawn_heavy(at);
		} else if (kind == "boss_create") {
			create_boss(at);
		} else if (kind == "boss_move") {
			Dictionary decoded = event.has("move") ? (Dictionary)event["move"] : dict({ { "to", event["to"] } });
			command(boss_id, dict({ { "modifyprops", dict({ { "property", (int64_t)41 }, { "decoded", decoded } }) } }), at);
			if (py::truthy(event.get("eye", Variant()))) {
				eye_plan(decoded, at);
			}
		} else if (kind == "boss_attack") {
			boss_attack(event["attack"], at, event.get("slot", Variant()));
		} else if (kind == "boss_charge") {
			boss_charge(event, at);
		} else if (kind == "boss_hide") {
			boss_pose(true, at);
		} else if (kind == "stage_cleared" || kind == "stage_incomplete") {
			// the next appearance's whole gate, set while the boss is away (its
			// HP is held then: retail_game.gd _refusing), so it comes out with it
			own_batch.modify(boss_id, "HITPOINTS", boss_hitpoints(), Variant(), Variant(), String(), Variant(), offset(at));
			own_batch.modify(boss_id, "MAXHITPOINTS", boss_max(), Variant(), Variant(), String(), Variant(), offset(at));
		} else if (kind == "boss_show") {
			boss_pose(false, at);
			// each appearance shows its whole gate (boss_hitpoints)
			own_batch.modify(boss_id, "HITPOINTS", boss_hitpoints(), Variant(), Variant(), String(), Variant(), offset(at));
			own_batch.modify(boss_id, "MAXHITPOINTS", boss_max(), Variant(), Variant(), String(), Variant(), offset(at));
		} else if (kind == "boss_eye_show") {
			eye_show(event["frame"], at);
		} else if (kind == "wave_spawn") {
			wave_spawn(event["region"], at);
		} else if (kind == "stage") {
			apply_stage(py::to_int(event["index"]), py::truthy(event["armor"]), at);
		} else if (kind == "boss_defeated") {
			boss_defeated(at);
		} else if (kind == "curtain_open") {
			Array opening = pack.programs.get("opening", Array());
			double origin = 0.;
			for (int64_t i = 0; i < opening.size(); i++) {
				double t = num(((Dictionary)opening[i])["t"]);
				origin = i == 0 ? t : pmin(origin, t);
			}
			for (int64_t i = 0; i < opening.size(); i++) {
				Dictionary c = opening[i];
				enqueue(at + num(c["t"]) - origin, dict({ { "kind", "script_command" }, { "command", c } }));
			}
		}
	}

	void feedback(const Dictionary &event) {
		if (event.has("ownerid")) {
			Variant o = event["ownerid"];
			if ((py::truthy(o) ? py::to_int(o) : 0) != worldid) {
				return;
			}
		}
		if (event.get("kind", Variant()) == Variant("teleport")) {
			Variant source = event.get("from", Variant()), landing = event.get("to", Variant());
			if (source.get_type() == Variant::ARRAY && landing.get_type() == Variant::ARRAY && ((Array)source).size() >= 2 &&
					((Array)landing).size() >= 2) {
				teleport_fx(num(((Array)source)[0]), num(((Array)source)[1]), room_time_);
				teleport_fx(num(((Array)landing)[0]), num(((Array)landing)[1]), room_time_);
			}
			return;
		}
		Variant victim_v = event.get("victim", Variant());
		int64_t victim = py::truthy(victim_v) ? py::to_int(victim_v) : 0;
		Actor *row = actor(victim);
		if (row == nullptr) {
			return;
		}
		Variant kind = event.get("kind", Variant());
		if (kind == Variant("damage")) {
			Variant v = event.get("value", Variant());
			int64_t value = py::truthy(v) ? py::to_int(v) : 0;
			if (value <= 0) {
				return;
			}
			count("native_damage");
			if (victim == boss_id && controller) {
				controller->add_damage(value, victim);
				own_batch.modify(victim, "HITPOINTS", boss_hitpoints());
				sync_boss_guard(room_time_);
			} else if (row->hp.get_type() != Variant::NIL) {
				note_npc_damage(*row, room_time_);
				int64_t hp = py::to_int(row->hp) - value;
				row->hp = hp;
				if (hp <= 0) {
					retire(victim, (int64_t)2, room_time_);
				} else {
					own_batch.modify(victim, "HITPOINTS", hp);
				}
			}
		} else if (kind == Variant("destroy")) {
			Variant r = event.get("reason", Variant());
			int64_t value = py::truthy(r) ? py::to_int(r) : 1;
			if (row->vid == "dumb.drone" && value == 6 && !d(*row).has_expire) {
				return;
			}
			count("native_destroy");
			const std::string &k = d(*row).kind;
			if (k == "npc" || k == "projectile" || k == "fx") {
				retire(victim, value, room_time_, true);
			}
		}
	}

	// dumb_common/elevators.step_elevators with the boss pack's rule
	void step_elevators(double start, double end) {
		if (player == nullptr || !player->alive) {
			return;
		}
		Dictionary rule = entities["elevator"];
		Array identities = scene["elevators"];
		double dt = pmax(0., end - start), bottom = num(rule["bottom_ymp"]), speed = num(rule["speed_mp_s"]);
		const double MOUNT = 6144, BAND = 8192; // RIDE_MOUNT_MP, RIDE_BAND_MP
		for (int64_t i = 0; i < identities.size(); i++) {
			int64_t objid = py::to_int(identities[i]);
			Actor *row = actor(objid);
			if (row == nullptr) {
				continue;
			}
			DumbRow &r = d(*row);
			double x = r.start[0], y = r.start[1], pw = num(row->props["wmp"]);
			Dictionary state = lifts.count(objid) ? lifts[objid] : Dictionary();
			double feet = (double)(player->ymp + player->hmp), gap = feet - y;
			bool ov = (double)(player->xmp + player->wmp) > x && (double)player->xmp < x + pw;
			double ceiling = num(rule.get("ceiling_ymp", (int64_t)0));
			for (int64_t key : actors->order) {
				Actor *solid = actor(key);
				if (!py::eq(solid->props.get("terraintype", Variant()), (int64_t)1)) {
					continue;
				}
				auto sp = position(key, start);
				double underside = sp[1] + num(pget(solid->props, "hmp"));
				if ((double)(player->xmp + player->wmp) > sp[0] && (double)player->xmp < sp[0] + num(pget(solid->props, "wmp")) &&
						underside <= (double)player->ymp + 256) {
					ceiling = pmax(ceiling, underside);
				}
			}
			bool released = py::truthy(state.get("released", false));
			if (!ov || (double)player->ymp > ceiling + (double)player->hmp + 512) {
				released = false;
			}
			bool occupied = ov && !released && std::fabs(gap) <= (py::truthy(state.get("occupied", Variant())) ? BAND : MOUNT);
			bool squeeze = py::truthy(state.get("squeeze", false)) && ov;
			if (occupied && (double)player->ymp <= ceiling + 512 && y <= ceiling + (double)player->hmp + 1024) {
				squeeze = true;
			}
			if (squeeze) {
				occupied = true;
				if (y <= ceiling + 1) {
					squeeze = false;
					occupied = false;
					released = true;
				}
			}
			double target = occupied ? ceiling : bottom;
			double new_y = y + pmax(-speed * dt, pmin(speed * dt, target - y));
			new_y = pmax(ceiling, pmin(bottom, new_y));
			if (std::fabs(new_y - y) > 1e-6) {
				r.start[0] = x;
				r.start[1] = new_y;
				row->pos[0] = x;
				row->pos[1] = new_y;
				own_batch.move_to(objid, py::round(x), py::round(new_y), std::max((int64_t)1, py::round(dt * 1000)), offset(end));
			}
			lifts[objid] = dict({ { "y", new_y }, { "target", target }, { "occupied", occupied }, { "squeeze", squeeze }, { "released", released } });
		}
	}

	void step(double dt) override {
		const PlayerState *state = live_bridge->player();
		if (state != nullptr) {
			player = state;
		}
		frame_start_ = room_time_;
		if (!controller && state != nullptr && state->alive) {
			controller = std::make_unique<BossController>(bp, pack.programs, pack.animations, boss_id, seed);
			room_time_ = frame_start_ = 0.;
			Array events = controller->begin();
			for (int64_t i = 0; i < events.size(); i++) {
				controller_event(events[i]);
			}
		}
		Array fb = live_bridge->poll_events();
		for (int64_t i = 0; i < fb.size(); i++) {
			if (fb[i].get_type() == Variant::DICTIONARY) {
				feedback(fb[i]);
			}
		}
		if (controller) {
			double start = room_time_, end = room_time_ + dt;
			Array events = controller->step(dt);
			for (int64_t i = 0; i < events.size(); i++) {
				Dictionary e = events[i];
				enqueue(num(e["at"]), dict({ { "kind", "controller" }, { "event", e } }));
			}
			while (!queue.empty() && queue.front().at <= end + 1e-9) {
				std::pop_heap(queue.begin(), queue.end(), std::greater<Queued>());
				Queued q = queue.back();
				queue.pop_back();
				double at = q.at;
				String kind = q.action["kind"];
				if (kind == "controller") {
					controller_event(q.action["event"]);
				} else if (kind == "npc_spawn") {
					spawn_npc(q.action["species"], at, std::array<double, 2>{ num(q.action["x"]), num(q.action["y"]) });
				} else if (kind == "boss_eye") {
					eye_show(q.action["frame"], at);
				} else if (kind == "boss_eye_hide") {
					eye_hide(at);
				} else if (kind == "script_command") {
					Dictionary c = q.action["command"];
					command(py::to_int(c["objid"]), c, at);
				} else if (kind == "death_script") {
					Dictionary event = q.action["event"];
					if (event["kind"] == Variant("command")) {
						command(py::to_int(event["objid"]), event, at);
					} else if (event["kind"] == Variant("spawn")) {
						Dictionary profile = ((Dictionary)pack.programs["profiles"])[event["profile"]];
						Dictionary props = py::deepcopy(profile["props"]);
						next_id_ += 1;
						Actor &row = base_add_actor(next_id_, props, at, "fx");
						d(row).has_expire = true;
						d(row).expire = at + num(props.get("lifetime", (int64_t)500)) / 1000.;
						own_batch.create(next_id_, wire_props(props), 0, offset(at));
					}
				}
			}
			step_dynamics(start, end);
			step_elevators(start, end);
			room_time_ = end;
			sync_boss_guard(room_time_);
			phase = controller->state;
		}
		wire_ms += dt * 1000.;
		int64_t target = py::round(wire_ms);
		own_batch.dt = target - sent_ms;
		sent_ms = target;
		std::string err;
		server->send_delta(own_batch.encode(&err));
		frames += 1;
		own_batch.clear();
		supplies->flush();
	}

	Dictionary status() override {
		Dictionary out;
		out["map"] = "dumb_boss";
		out["phase"] = py::str(phase);
		out["time"] = round_to(room_time_, 3);
		out["refusing"] = guard.list({ boss_id });
		out["frames"] = frames;
		out["controller"] = controller ? Variant(controller->status()) : Variant();
		int64_t npcs = 0, projectiles = 0;
		for (int64_t key : actors->order) {
			const std::string &k = d(*actor(key)).kind;
			npcs += k == "npc" ? 1 : 0;
			projectiles += k == "projectile" ? 1 : 0;
		}
		out["npcs"] = npcs;
		out["projectiles"] = projectiles;
		out["actors"] = (int64_t)actors->size();
		out["pending"] = (int64_t)queue.size();
		Dictionary c;
		for (auto &k : counts.order) {
			c[py::str(k)] = *counts.find(k);
		}
		out["counts"] = c;
		return out;
	}

	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		// run_generation.runtime_terrain_ids: only pack.scene before the first step
		terrain_visit(scene, terrain, out);
	}
};

} // namespace

std::unique_ptr<Runtime> boss_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &room, int64_t seed, int64_t next_id,
		std::string *error) {
	auto session = std::make_unique<BossSession>(server, bridge, archive, "maps/eub_run/encounters/boss/", room, seed);
	session->next_id_ = std::max(session->next_id_, next_id);
	if (!session->error.empty() && error != nullptr) {
		*error = session->error;
	}
	return session;
}

bool boss_finished(Runtime *runtime) { return static_cast<BossSession *>(runtime)->phase == "done"; }

} // namespace dumb
} // namespace fullrun
