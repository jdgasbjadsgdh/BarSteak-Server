// LabHardMission.Controller and its r4 classes (game/scripts/missions/
// lab_hard.gd) in native code: lane MB module MB7. See mb_lab_hard_control.h.
// Each function follows the script's of the same name, statement for
// statement (r4's units: mPixel and seconds).

#include "mb_lab_hard_control.h"
#include "mb_hooks.h"
#include "mb_sort.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

namespace {

constexpr double EPS = 1e-9;

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline bool is_null(const Variant &v) { return v.get_type() == Variant::NIL; }
inline bool truthy(const Variant &v) { return v.booleanize(); }

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> list) {
	Dictionary d;
	for (const auto &p : list) {
		d[p.first] = p.second;
	}
	return d;
}
Array one(const Variant &a) {
	Array out;
	out.push_back(a);
	return out;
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
// d.get(k, {}) as Dictionary / d.get(k, []) as Array
Dictionary gd(const Dictionary &d, const char *k) { return d.get(k, Dictionary()); }
Array ga(const Dictionary &d, const char *k) { return d.get(k, Array()); }
// "%s|%s" % [a, b]
String key2(const Variant &a, const Variant &b) { return a.stringify() + String("|") + b.stringify(); }
// "p%d" % (n + 1)
String phase_name(int64_t n) { return String("p") + String::num_int64(n + 1); }

// the pack
Dictionary tpl(const Dictionary &pack, const Variant &objid) {
	return Dictionary(pack["templates"]).get(String::num_int64(I(objid)), Dictionary());
}
double fight_start(const Dictionary &pack) {
	return F(Dictionary(Array(Dictionary(pack["phase_doc"])["phases"])[0])["start"]);
}

// the script's sort_custom comparators
bool by_offset_serial(const Variant &a, const Variant &b) {
	const Array x = a, y = b;
	return F(x[0]) < F(y[0]) || (F(x[0]) == F(y[0]) && I(x[1]) < I(y[1]));
}
bool by_first(const Variant &a, const Variant &b) { return F(Array(a)[0]) < F(Array(b)[0]); }
bool by_at(const Variant &a, const Variant &b) { return F(Dictionary(a)["at"]) < F(Dictionary(b)["at"]); }

const char *transition_anim(int64_t index) {
	switch (index) {
		case 0: return "INTERACT";
		case 1:
		case 2:
		case 3: return "INTERACT2";
		default: return "INTERACT2";
	}
}

} // namespace

// ------------------------------------------------------------------ spec

void LabHardPhaseSpec::_bind_methods() {
	MB_BIND(LabHardPhaseSpec, STRING, phase_id)
	MB_BIND(LabHardPhaseSpec, FLOAT, duration_s)
	MB_BIND(LabHardPhaseSpec, FLOAT, damage_required)
}

// ------------------------------------------------------------------ machine

LabHardPhaseSpec *LabHardPhaseMachine::spec_ptr() const {
	return Object::cast_to<LabHardPhaseSpec>(specs[mb::mini(index, specs.size() - 1)]);
}

Ref<LabHardPhaseSpec> LabHardPhaseMachine::spec() const {
	return Ref<LabHardPhaseSpec>(spec_ptr());
}

void LabHardPhaseMachine::add_damage(double value) {
	if (finished || value <= 0.0) {
		return;
	}
	damage_in_phase += value;
	total_damage += value;
}

Array LabHardPhaseMachine::step(double dt) {
	if (finished) {
		return Array();
	}
	double cursor = clock;
	clock += dt;
	if (hold) {
		time_in_phase += dt;
		return Array();
	}
	double remaining = dt;
	Array out;
	while (!finished) {
		const LabHardPhaseSpec *s = spec_ptr();
		if (s == nullptr) {
			break; // no phases: the script stops on specs[-1] here
		}
		const double wait = mb::maxf(0.0, s->duration_s - time_in_phase);
		if (damage_in_phase + EPS < s->damage_required || wait > remaining + EPS) {
			time_in_phase += remaining;
			break;
		}
		cursor += wait;
		remaining = mb::maxf(0.0, remaining - wait);
		out.push_back(kv({ { "index", index }, { "at", cursor }, { "phase_damage", damage_in_phase } }));
		index += 1;
		time_in_phase = 0.0;
		damage_in_phase = 0.0;
		if (index >= specs.size()) {
			finished = true;
			break;
		}
	}
	return out;
}

Dictionary LabHardPhaseMachine::status() const {
	const LabHardPhaseSpec *s = spec_ptr();
	if (s == nullptr) {
		return Dictionary();
	}
	return kv({ { "phase", s->phase_id }, { "index", index }, { "time_in_phase", Math::snapped(time_in_phase, 0.001) },
			{ "damage_in_phase", damage_in_phase }, { "damage_required", s->damage_required }, { "total_damage", total_damage },
			{ "finished", finished } });
}

void LabHardPhaseMachine::_bind_methods() {
	ClassDB::bind_method(D_METHOD("spec"), &LabHardPhaseMachine::spec);
	ClassDB::bind_method(D_METHOD("add_damage", "value"), &LabHardPhaseMachine::add_damage);
	ClassDB::bind_method(D_METHOD("step", "dt"), &LabHardPhaseMachine::step);
	ClassDB::bind_method(D_METHOD("status"), &LabHardPhaseMachine::status);
	MB_BIND(LabHardPhaseMachine, ARRAY, specs)
	MB_BIND(LabHardPhaseMachine, INT, index)
	MB_BIND(LabHardPhaseMachine, FLOAT, time_in_phase)
	MB_BIND(LabHardPhaseMachine, FLOAT, damage_in_phase)
	MB_BIND(LabHardPhaseMachine, FLOAT, total_damage)
	MB_BIND(LabHardPhaseMachine, FLOAT, clock)
	MB_BIND(LabHardPhaseMachine, BOOL, finished)
	MB_BIND(LabHardPhaseMachine, BOOL, hold)
}

// ------------------------------------------------------------------ schedule

LabHardPhaseSchedule::LabHardPhaseSchedule() {
	repeat = true;
	phase = -999;
}

void LabHardPhaseSchedule::setup(const Dictionary &pack, const Array &rows_in, const Variant &periods_in, const Callable &map_event_in) {
	const Array phases = Dictionary(pack["phase_doc"])["phases"];
	Array starts;
	const double fs = fight_start(pack);
	for (int64_t n = 0; n < phases.size(); n++) {
		starts.push_back(F(Dictionary(phases[n])["start"]) - fs);
	}
	if (!is_null(periods_in)) {
		periods = Array(periods_in).duplicate();
	} else {
		for (int64_t n = 0; n < phases.size(); n++) {
			const Dictionary p = phases[n];
			periods.push_back(F(p.get("pattern_duration_s", p["duration_s"])));
		}
	}
	for (int64_t n = 0; n < phases.size(); n++) {
		rows.push_back(Array());
	}
	int64_t serial = 0;
	for (int64_t n = 0; n < rows_in.size(); n++) {
		const Array pair = rows_in[n];
		const double at = pair[0];
		const Dictionary event = pair[1];
		const int64_t index = !is_null(event.get("phase_index", Variant())) ? I(event["phase_index"])
																		   : LabHardController::bisect_right(starts, at + 1e-9) - 1;
		if (index >= 0 && index < phases.size()) {
			const double offset = mb::maxf(0.0, F(event.get("phase_at", at - F(starts[index]))));
			serial += 1;
			Array(rows[index]).push_back(three(offset, serial, event.duplicate(true)));
		}
	}
	for (int64_t n = 0; n < rows.size(); n++) {
		Array pattern = rows[n];
		mb::sort_custom(pattern, &by_offset_serial);
	}
	map_event = map_event_in;
}

Array LabHardPhaseSchedule::step(double now, int64_t at_phase, double age, const Array &suppressed) {
	if (at_phase != phase) {
		phase = at_phase;
		cursor = 0;
		cycle = 0;
	}
	if (at_phase < 0 || at_phase >= rows.size()) {
		return Array();
	}
	const Array pattern = rows[at_phase];
	if (pattern.is_empty()) {
		return Array();
	}
	const double period = periods[at_phase];
	const double epoch = now - age;
	Array out;
	while (true) {
		if (cursor == pattern.size()) {
			if (!repeat || period <= 0.0) {
				break;
			}
			cursor = 0;
			cycle += 1;
		}
		const Array row = pattern[cursor];
		const double offset = row[0];
		const Dictionary event = row[2];
		const double local_at = offset + double(cycle) * period;
		if (local_at > age + 1e-9) {
			break;
		}
		cursor += 1;
		if (suppressed.has(String(event.get("kind", "")))) {
			continue;
		}
		if (!is_null(event.get("suppress_with", Variant())) && suppressed.has(String(event["suppress_with"]))) {
			continue;
		}
		Dictionary e = event.duplicate(true);
		e["at"] = epoch + local_at;
		e["phase"] = phase_name(at_phase);
		e["loop"] = cycle;
		if (map_event.is_valid()) {
			e = map_event.call(e);
		}
		out.push_back(e);
	}
	return out;
}

void LabHardPhaseSchedule::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "pack", "rows_in", "periods_in", "map_event_in"), &LabHardPhaseSchedule::setup);
	ClassDB::bind_method(D_METHOD("step", "now", "at_phase", "age", "suppressed"), &LabHardPhaseSchedule::step, DEFVAL(Array()));
	MB_BIND(LabHardPhaseSchedule, ARRAY, periods)
	MB_BIND(LabHardPhaseSchedule, ARRAY, rows)
	MB_BIND(LabHardPhaseSchedule, BOOL, repeat)
	MB_BIND(LabHardPhaseSchedule, CALLABLE, map_event)
	MB_BIND(LabHardPhaseSchedule, INT, phase)
	MB_BIND(LabHardPhaseSchedule, INT, cursor)
	MB_BIND(LabHardPhaseSchedule, INT, cycle)
}

// ------------------------------------------------------------------ gas

LabHardGasScheduler::LabHardGasScheduler() {
	anim_lead = 1.17;
	resume_tail = 4.28;
	suppress_lead = 3.025;
	first_offset = 36176.0;
	cell_mp = 40960.0;
	gap_mp = 3328.0;
	lifetime_s = 1.05;
	front_speed = 102400.0;
	spawn_interval = 0.205;
}

void LabHardGasScheduler::setup(const Dictionary &p_pack) {
	pack = p_pack;
	const Dictionary g = gd(gd(pack, "gas_mode"), "gas");
	const Dictionary wire = pack["line_gas"];
	const double period = F(wire.get("wave_period_s", 2.421));
	wave_offsets = wire.get("wave_offsets_s", Array());
	if (wave_offsets.is_empty()) {
		for (int64_t n = 0; n < 15; n++) {
			wave_offsets.push_back(double(n) * period);
		}
	}
	anim_lead = F(wire.get("anim_lead_s", 1.17));
	resume_tail = F(wire.get("resume_tail_s", 4.28));
	suppress_lead = F(wire.get("suppress_lead_s", 3.025));
	first_offset = F(g.get("first_offset_mp", (int64_t)36176));
	cell_mp = F(g.get("cell_mp", (int64_t)40960));
	gap_mp = F(g.get("gap_mp", (int64_t)3328));
	lifetime_s = F(g.get("lifetime_s", 1.05));
	front_speed = F(g.get("front_speed", (int64_t)102400));
	spawn_interval = F(g.get("spawn_interval_s", 0.205));
}

bool LabHardGasScheduler::active() const {
	return started && !stopped;
}

void LabHardGasScheduler::note_wall_pull(const Dictionary &row, int64_t phase_index) {
	constexpr double LEAD_S = 0.561;
	if (phase_index != 2 || is_null(row.get("attach_at", Variant()))) {
		return;
	}
	const String key = key2(row.get("wall_group", row.get("group_at", Variant())), row.get("loop", (int64_t)0));
	if (fired) {
		if (key == group_key && waves == 0) {
			start = mb::maxf(start, F(row["attach_at"]) + LEAD_S);
		}
		return;
	}
	Array ws;
	const Array list = row.get("group_walls", row.get("walls", Array()));
	for (int64_t n = 0; n < list.size(); n++) {
		ws.push_back(I(list[n]));
	}
	if (ws.size() != 2) {
		return;
	}
	const Array bounds = pack["bounds"];
	const Array n0 = LabHardController::wall_normal(tpl(pack, ws[0]), bounds);
	const Array n1 = LabHardController::wall_normal(tpl(pack, ws[1]), bounds);
	const bool parallel = (I(n0[0]) == 0 && I(n1[0]) == 0) || (I(n0[1]) == 0 && I(n1[1]) == 0);
	if (!parallel) {
		return;
	}
	axis = I(n0[0]) == 0 ? "horizontal" : "vertical";
	walls = ws;
	fired = true;
	group_key = key;
	started = true;
	start = F(row["attach_at"]) + LEAD_S;
}

Array LabHardGasScheduler::step(double now) {
	Array events;
	if (!started || stopped) {
		if (stopped) {
			suppressed = false;
		}
		return events;
	}
	suppressed = now + 1e-9 >= start - suppress_lead;
	while (anim_cursor < wave_offsets.size() && now + 1e-9 >= start + F(wave_offsets[anim_cursor]) - anim_lead) {
		const double when = start + F(wave_offsets[anim_cursor]) - anim_lead;
		if (!announced) {
			events.push_back(kv({ { "kind", "gas_start" }, { "at", when }, { "wall", walls[0] }, { "axis", axis }, { "cell_mp", cell_mp },
					{ "lifetime_s", lifetime_s }, { "anim", "SHOOT3" } }));
			announced = true;
		} else {
			events.push_back(kv({ { "kind", "boss_anim" }, { "anim", "SHOOT3" }, { "at", when } }));
		}
		anim_cursor += 1;
	}
	while (waves < wave_offsets.size() && start + F(wave_offsets[waves]) <= now + 1e-9) {
		events.push_back(kv({ { "kind", "gas_wave" }, { "at", start + F(wave_offsets[waves]) }, { "wave", waves } }));
		waves += 1;
	}
	const double last = start + F(wave_offsets[wave_offsets.size() - 1]);
	if (waves >= wave_offsets.size() && now + 1e-9 >= last + resume_tail) {
		stopped = true;
		suppressed = false;
		events.push_back(kv({ { "kind", "gas_stop" }, { "at", now } }));
	}
	return events;
}

void LabHardGasScheduler::_bind_methods() {
	ClassDB::bind_method(D_METHOD("active"), &LabHardGasScheduler::active);
	ClassDB::bind_method(D_METHOD("note_wall_pull", "row", "phase_index"), &LabHardGasScheduler::note_wall_pull);
	ClassDB::bind_method(D_METHOD("step", "now"), &LabHardGasScheduler::step);
	MB_BIND(LabHardGasScheduler, ARRAY, wave_offsets)
	MB_BIND(LabHardGasScheduler, FLOAT, anim_lead)
	MB_BIND(LabHardGasScheduler, FLOAT, resume_tail)
	MB_BIND(LabHardGasScheduler, FLOAT, suppress_lead)
	MB_BIND(LabHardGasScheduler, STRING, axis)
	MB_BIND(LabHardGasScheduler, ARRAY, walls)
	MB_BIND(LabHardGasScheduler, FLOAT, start)
	MB_BIND(LabHardGasScheduler, INT, waves)
	MB_BIND(LabHardGasScheduler, BOOL, fired)
	MB_BIND(LabHardGasScheduler, BOOL, started)
	MB_BIND(LabHardGasScheduler, BOOL, stopped)
	MB_BIND(LabHardGasScheduler, BOOL, suppressed)
	MB_BIND(LabHardGasScheduler, INT, anim_cursor)
	MB_BIND(LabHardGasScheduler, BOOL, announced)
	MB_BIND(LabHardGasScheduler, STRING, group_key)
	MB_BIND(LabHardGasScheduler, FLOAT, first_offset)
	MB_BIND(LabHardGasScheduler, FLOAT, cell_mp)
	MB_BIND(LabHardGasScheduler, FLOAT, gap_mp)
	MB_BIND(LabHardGasScheduler, FLOAT, lifetime_s)
	MB_BIND(LabHardGasScheduler, FLOAT, front_speed)
	MB_BIND(LabHardGasScheduler, FLOAT, spawn_interval)
}

// ------------------------------------------------------------------ special gas

LabHardSpecialGasScheduler::LabHardSpecialGasScheduler() {
	gas_chance = 0.3;
	roll_scope = "fight";
	first_burst_delay = 8.599;
	suppression_delay = 2.814;
	resume_tail = 2.735;
}

void LabHardSpecialGasScheduler::setup(const Dictionary &p_pack, const Ref<RandomNumberGenerator> &r) {
	pack = p_pack;
	rng = r;
	const Dictionary doc = pack["special_gas"];
	gas_chance = F(doc.get("gas_chance", 0.3));
	roll_scope = String(doc.get("roll_scope", "fight"));
	first_burst_delay = F(doc.get("first_burst_after_freeze_s", 8.599));
	suppression_delay = F(doc.get("suppression_after_freeze_s", 2.814));
	resume_tail = F(doc.get("resume_after_last_ring_s", 2.735));
	Array offsets;
	const Array list = ga(doc, "bursts");
	for (int64_t n = 0; n < list.size(); n++) {
		const Dictionary burst = list[n];
		offsets.push_back(F(burst.get("phase_at", 0.0)));
		Array line;
		const Dictionary anim = gd(burst, "anim");
		line.push_back(two(0.0, kv({ { "kind", "special_gas_anim" }, { "animid", I(anim.get("animid", (int64_t)5)) },
										  { "time_ms", I(anim.get("time", (int64_t)2640)) } })));
		const double core_at = F(burst.get("core_delay_s", 0.67));
		line.push_back(two(core_at, kv({ { "kind", "special_gas_core" }, { "life_s", F(burst.get("core_life_s", 0.2)) } })));
		const Array rings = ga(burst, "rings");
		for (int64_t index = 0; index < rings.size(); index++) {
			const Dictionary ring = rings[index];
			line.push_back(two(core_at + F(ring.get("delay_s", 0.0)),
					kv({ { "kind", "special_gas_ring" }, { "ring", index }, { "offsets", ga(ring, "offsets").duplicate(true) },
							{ "sound", index == 0 ? Variant("lab.blaser") : Variant() } })));
		}
		mb::sort_custom(line, &by_first);
		bursts.push_back(line);
	}
	if (!offsets.is_empty()) {
		for (int64_t n = 0; n < offsets.size(); n++) {
			burst_offsets.push_back(F(offsets[n]) - F(offsets[0]));
		}
	}
}

bool LabHardSpecialGasScheduler::active() const {
	return started && !stopped;
}

void LabHardSpecialGasScheduler::note_wall_pull(const Dictionary &row, int64_t phase_index, const Variant &picker) {
	if (phase_index != Array(Dictionary(pack["phase_doc"])["phases"]).size() - 1 || is_null(row.get("attach_at", Variant()))) {
		return;
	}
	const Array ws = row.get("group_walls", row.get("walls", Array()));
	if (ws.size() < 4) {
		return;
	}
	const String key = key2(row.get("wall_group", row.get("group_at", Variant())), row.get("loop", (int64_t)0));
	if (started && key != active_group) {
		return;
	}
	if (key != active_group) {
		if (seen_groups.has(key)) {
			return;
		}
		seen_groups[key] = true;
		if (roll_scope == "fight" && rolled_once) {
			return;
		}
		rolled_once = true;
		Ref<RandomNumberGenerator> r = !is_null(picker) ? Ref<RandomNumberGenerator>(Object::cast_to<RandomNumberGenerator>(picker)) : rng;
		if (r->randf() >= gas_chance) {
			return;
		}
		active_group = key;
		planned_walls = Dictionary();
	}
	anchor_action_end = mb::maxf(anchor_action_end, F(row.get("freeze_at", row["attach_at"])));
	planned_walls[I(row["wall"])] = true;
	if (planned_walls.size() < 4) {
		return;
	}
	suppression_at = anchor_action_end + suppression_delay;
	const double anchor = anchor_action_end + first_burst_delay;
	timeline = Array();
	for (int64_t index = 0; index < burst_offsets.size(); index++) {
		const Array line = bursts[index];
		for (int64_t n = 0; n < line.size(); n++) {
			const Array pair = line[n];
			timeline.push_back(two(anchor + F(burst_offsets[index]) + F(pair[0]), pair[1]));
		}
	}
	mb::sort_custom(timeline, &by_first);
	started = true;
	ends_at = (!timeline.is_empty() ? F(Array(timeline[timeline.size() - 1])[0]) : anchor) + resume_tail;
}

Array LabHardSpecialGasScheduler::step(double now) {
	Array events;
	if (!started || stopped || planned_walls.size() < 4) {
		if (stopped) {
			suppressed = false;
		}
		return events;
	}
	suppressed = now + 1e-9 >= suppression_at;
	while (cursor < timeline.size() && F(Array(timeline[cursor])[0]) <= now + 1e-9) {
		Dictionary row = Dictionary(Array(timeline[cursor])[1]).duplicate(true);
		row["at"] = F(Array(timeline[cursor])[0]);
		events.push_back(row);
		cursor += 1;
	}
	if (now + 1e-9 >= F(ends_at)) {
		stopped = true;
		suppressed = false;
	}
	return events;
}

void LabHardSpecialGasScheduler::_bind_methods() {
	ClassDB::bind_method(D_METHOD("active"), &LabHardSpecialGasScheduler::active);
	ClassDB::bind_method(D_METHOD("note_wall_pull", "row", "phase_index", "picker"), &LabHardSpecialGasScheduler::note_wall_pull,
			DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("step", "now"), &LabHardSpecialGasScheduler::step);
	MB_BIND(LabHardSpecialGasScheduler, OBJECT, rng)
	MB_BIND(LabHardSpecialGasScheduler, FLOAT, gas_chance)
	MB_BIND(LabHardSpecialGasScheduler, STRING, roll_scope)
	MB_BIND(LabHardSpecialGasScheduler, FLOAT, first_burst_delay)
	MB_BIND(LabHardSpecialGasScheduler, FLOAT, suppression_delay)
	MB_BIND(LabHardSpecialGasScheduler, FLOAT, resume_tail)
	MB_BIND(LabHardSpecialGasScheduler, ARRAY, bursts)
	MB_BIND(LabHardSpecialGasScheduler, ARRAY, burst_offsets)
	MB_BIND(LabHardSpecialGasScheduler, ARRAY, timeline)
	MB_BIND(LabHardSpecialGasScheduler, INT, cursor)
	MB_BIND(LabHardSpecialGasScheduler, BOOL, rolled_once)
	MB_BIND(LabHardSpecialGasScheduler, DICTIONARY, seen_groups)
	MB_BIND(LabHardSpecialGasScheduler, BOOL, started)
	MB_BIND(LabHardSpecialGasScheduler, BOOL, stopped)
	MB_BIND(LabHardSpecialGasScheduler, BOOL, suppressed)
	MB_BIND_VAR(LabHardSpecialGasScheduler, ends_at)
	MB_BIND(LabHardSpecialGasScheduler, STRING, active_group)
	MB_BIND(LabHardSpecialGasScheduler, FLOAT, anchor_action_end)
	MB_BIND(LabHardSpecialGasScheduler, FLOAT, suppression_at)
	MB_BIND(LabHardSpecialGasScheduler, DICTIONARY, planned_walls)
}

// ------------------------------------------------------------------ rings

LabHardRingBurstClock::LabHardRingBurstClock() {
	direction = 1;
	rest = 5.48;
}

void LabHardRingBurstClock::setup(const Dictionary &pack, const Ref<RandomNumberGenerator> &r) {
	policy = gd(pack["attack_policy"], "ring");
	rng = r;
	enabled = truthy(policy.get("enabled", false)) && !ga(policy, "profiles").is_empty();
}

void LabHardRingBurstClock::note_wall_pull(const Dictionary &row, int64_t phase) {
	if (!enabled || phase < 2 || is_null(row.get("attach_at", Variant()))) {
		return;
	}
	const String key = key2(row.get("wall_group", row.get("group_at", Variant())), row.get("loop", (int64_t)0));
	if (is_null(unlock_group)) {
		unlock_group = key;
	} else if (Variant(key) != unlock_group) {
		return;
	}
	const double candidate = F(row["attach_at"]) - F(policy.get("unlock_before_attach_s", 0.102));
	if (is_null(unlock_at) || candidate < F(unlock_at)) {
		unlock_at = candidate;
	}
}

void LabHardRingBurstClock::_begin(double when, const Variant &aim_deg) {
	const Array profiles = policy["profiles"];
	const Dictionary profile = profiles[rng->randi_range(0, int32_t(profiles.size() - 1))];
	offsets = Array(profile["offsets_s"]).duplicate();
	direction = I(profile["direction"]);
	base = rng->randf_range(0.0, 360.0);
	if (!is_null(aim_deg)) {
		const double delta = Math::fposmod(F(aim_deg) - base + 180.0, 360.0) - 180.0;
		if (std::fabs(delta) > 1.0) {
			direction = delta > 0 ? 1 : -1;
		}
	}
	const Array rests = policy.get("rest_samples_s", one(5.48));
	rest = F(rests[rng->randi_range(0, int32_t(rests.size() - 1))]);
	start = when;
	cursor = 0;
	anim_cursor = 0;
}

Array LabHardRingBurstClock::step(double now, int64_t phase, bool p_suppressed, const Variant &resume_at, const Variant &aim_deg) {
	constexpr double LEAD_S = 0.205;
	Array events;
	if (!enabled || is_null(unlock_at)) {
		return events;
	}
	if (p_suppressed) {
		if (!paused) {
			start = Variant();
			paused = true;
		}
		if (is_null(resume_at) || now < F(resume_at) - LEAD_S) {
			return events;
		}
		if (is_null(start)) {
			_begin(mb::maxf(F(unlock_at), F(resume_at)), aim_deg);
		}
	} else {
		if (is_null(start)) {
			_begin(paused ? mb::maxf(F(unlock_at), now) : F(unlock_at), aim_deg);
		}
		paused = false;
	}
	while (true) {
		while (anim_cursor < offsets.size()) {
			const double at = F(start) + F(offsets[anim_cursor]) - LEAD_S;
			if (at > now + 1e-9) {
				break;
			}
			events.push_back(kv({ { "kind", "boss_anim" }, { "anim", "SHOOT4" }, { "animid", (int64_t)2 }, { "time_ms", (int64_t)396 }, { "pattern", "ring" },
					{ "at", at } }));
			anim_cursor += 1;
		}
		while (cursor < offsets.size()) {
			const double at2 = F(start) + F(offsets[cursor]);
			if (at2 > now + 1e-9 || p_suppressed) {
				break;
			}
			const double angle = Math::fposmod(base + double(direction) * 14.4 * double(cursor), 360.0);
			events.push_back(kv({ { "kind", "volley" }, { "pattern", "ring" }, { "count", (int64_t)1 }, { "damage", (int64_t)45 }, { "facing_deg", angle },
					{ "phase", phase_name(phase) }, { "at", at2 } }));
			cursor += 1;
		}
		const double next_start = F(start) + F(offsets[offsets.size() - 1]) + rest;
		if (cursor < offsets.size() || next_start - LEAD_S > now) {
			break;
		}
		_begin(next_start, aim_deg);
	}
	mb::sort_custom(events, &by_at);
	return events;
}

void LabHardRingBurstClock::_bind_methods() {
	ClassDB::bind_method(D_METHOD("note_wall_pull", "row", "phase"), &LabHardRingBurstClock::note_wall_pull);
	ClassDB::bind_method(D_METHOD("step", "now", "phase", "suppressed", "resume_at", "aim_deg"), &LabHardRingBurstClock::step);
	MB_BIND(LabHardRingBurstClock, DICTIONARY, policy)
	MB_BIND(LabHardRingBurstClock, OBJECT, rng)
	MB_BIND(LabHardRingBurstClock, BOOL, enabled)
	MB_BIND_VAR(LabHardRingBurstClock, unlock_at)
	MB_BIND_VAR(LabHardRingBurstClock, unlock_group)
	MB_BIND_VAR(LabHardRingBurstClock, start)
	MB_BIND(LabHardRingBurstClock, ARRAY, offsets)
	MB_BIND(LabHardRingBurstClock, INT, cursor)
	MB_BIND(LabHardRingBurstClock, INT, anim_cursor)
	MB_BIND(LabHardRingBurstClock, FLOAT, base)
	MB_BIND(LabHardRingBurstClock, INT, direction)
	MB_BIND(LabHardRingBurstClock, FLOAT, rest)
	MB_BIND(LabHardRingBurstClock, BOOL, paused)
}

// ------------------------------------------------------------------ wall pulls

void LabHardWallPullClock::setup(const Dictionary &p_pack, const Ref<RandomNumberGenerator> &r) {
	pack = p_pack;
	rng = r;
	policy = gd(pack["attack_policy"], "wall");
	enabled = truthy(policy.get("enabled", false));
	Array starts;
	const double fs = fight_start(pack);
	const Array phases = ga(pack["phase_doc"], "phases");
	for (int64_t n = 0; n < phases.size(); n++) {
		starts.push_back(F(Dictionary(phases[n]).get("start", 0.0)) - fs);
	}
	const Array pulls = ga(pack["arm_motion"], "wall_pulls");
	for (int64_t n = 0; n < pulls.size(); n++) {
		const Dictionary row = pulls[n];
		Variant ph = row.get("phase_index", Variant());
		if (is_null(ph)) {
			ph = mb::maxi(0, LabHardController::bisect_right(starts, F(row.get("at", 0.0))) - 1);
		}
		const String key = key2(I(ph), row.get("group_at", row.get("at", Variant())));
		if (!groups.has(key)) {
			groups[key] = Array();
			group_phase[key] = I(ph);
		}
		Array(groups[key]).push_back(row);
	}
	const Array layout = LabHardController::arm_layout(pack);
	claws = layout[0];
	bases = layout[1];
	wall_bases = layout[2];
}

void LabHardWallPullClock::note_release(double until) {
	if (!is_null(release_wait)) {
		release_at = until;
		wait_phase = Variant();
		next_at = mb::INF;
	}
}

Variant LabHardWallPullClock::_pick(const Array &list) {
	return list[rng->randi_range(0, int32_t(list.size() - 1))];
}

Array LabHardWallPullClock::_samples(const char *table_key, const char *fallback_key, double fallback, int64_t phase) const {
	const Variant rows = gd(policy, table_key).get(phase_name(phase), Variant());
	if (rows.get_type() == Variant::ARRAY && !Array(rows).is_empty()) {
		return rows;
	}
	const Array f = ga(policy, fallback_key);
	return !f.is_empty() ? f : one(fallback);
}

Array LabHardWallPullClock::step(double now, int64_t phase, double age) {
	if (!enabled || phase < 1) {
		return Array();
	}
	if (is_null(next_at)) {
		next_at = now - age + F(_pick(policy.get("initial_delay_samples_s", one(9.0))));
	} else if (!is_null(release_at) && wait_phase != Variant(phase)) {
		release_wait = F(_pick(_samples("next_after_release_by_phase", "next_after_release_samples_s", 15.0, phase)));
		wait_phase = phase;
		next_at = F(release_at) + F(release_wait);
	}
	if (now + 1e-9 < F(next_at)) {
		return Array();
	}
	Array candidates;
	const Array keys = groups.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		if (I(group_phase[keys[n]]) == phase) {
			candidates.push_back(keys[n]);
		}
	}
	if (candidates.is_empty()) {
		return Array();
	}
	if (phase >= 2 && !ring_group_seen) {
		Array leaders, pairs;
		for (int64_t n = 0; n < candidates.size(); n++) {
			const Array rows = groups[candidates[n]];
			if (rows.size() >= 2) {
				pairs.push_back(candidates[n]);
				for (int64_t m = 0; m < rows.size(); m++) {
					if (I(Dictionary(rows[m])["wall"]) == 217) {
						leaders.push_back(candidates[n]);
						break;
					}
				}
			}
		}
		if (!leaders.is_empty()) {
			candidates = leaders;
		} else if (!pairs.is_empty()) {
			candidates = pairs;
		}
	}
	if (is_null(pending_source) || pending_phase != Variant(phase)) {
		pending_source = _pick(candidates);
		pending_phase = phase;
	}
	const Array source = groups[pending_source];
	const Dictionary first = source[0];
	const String k2 = key2(first.get("phase_index", Variant()), first.get("group_at", Variant()));
	Dictionary available;
	const Array idle = available_claws.is_valid() ? Array(available_claws.call()) : claws.values();
	for (int64_t n = 0; n < idle.size(); n++) {
		available[I(idle[n])] = true;
	}
	Array eligible;
	Array walls_sorted = Array(pack["wall_ids"]).duplicate();
	walls_sorted.sort();
	for (int64_t n = 0; n < walls_sorted.size(); n++) {
		const Variant base = wall_bases.get(I(walls_sorted[n]), Variant());
		if (!is_null(base) && available.has(I(claws.get(base, (int64_t)-1)))) {
			eligible.push_back(I(walls_sorted[n]));
		}
	}
	if (eligible.size() < source.size()) {
		waiting_for_claws = true;
		return Array();
	}
	const Array drawn = LabHardController::sample(rng, eligible, source.size());
	waiting_for_claws = false;
	pending_source = Variant();
	if (phase >= 2) {
		ring_group_seen = true;
	}
	Array originals;
	for (int64_t n = 0; n < source.size(); n++) {
		originals.push_back(I(Dictionary(source[n])["wall"]));
	}
	originals.sort();
	Dictionary mapping;
	for (int64_t n = 0; n < originals.size(); n++) {
		mapping[originals[n]] = drawn[n];
	}
	const double hold = F(_pick(_samples("hold_after_hands_home_by_phase", "hold_after_hands_home_samples_s", 12.0, phase)));
	release_wait = F(_pick(policy.get("next_after_release_samples_s", one(15.0))));
	serial += 1;
	next_at = mb::INF;
	const Array layout = three(claws, bases, wall_bases);
	Array group_walls;
	for (int64_t n = 0; n < source.size(); n++) {
		group_walls.push_back(I(Dictionary(source[n])["wall"]));
	}
	Dictionary plan;
	plan[k2] = mapping;
	Array events;
	for (int64_t n = 0; n < source.size(); n++) {
		const Dictionary original = source[n];
		Dictionary row = original.duplicate(true);
		row["kind"] = "wall_pull";
		row["group_walls"] = group_walls.duplicate();
		row["walls"] = one(row["wall"]);
		row["claws"] = one(row["claw"]);
		row["captured_pull"] = original.duplicate(true);
		LabHardController::remap_pull_row(row, plan, layout);
		row["at"] = now;
		row["phase_index"] = phase;
		row["phase_at"] = age;
		row["phase"] = phase_name(phase);
		row["group_at"] = now;
		row["wall_group"] = serial;
		row["loop"] = serial;
		row["interactive"] = true;
		row["hold_after_hands_home_s"] = hold;
		events.push_back(row);
	}
	return events;
}

void LabHardWallPullClock::_bind_methods() {
	ClassDB::bind_method(D_METHOD("note_release", "until"), &LabHardWallPullClock::note_release);
	ClassDB::bind_method(D_METHOD("step", "now", "phase", "age"), &LabHardWallPullClock::step);
	MB_BIND(LabHardWallPullClock, OBJECT, rng)
	MB_BIND(LabHardWallPullClock, DICTIONARY, policy)
	MB_BIND(LabHardWallPullClock, BOOL, enabled)
	MB_BIND(LabHardWallPullClock, DICTIONARY, groups)
	MB_BIND(LabHardWallPullClock, DICTIONARY, group_phase)
	MB_BIND(LabHardWallPullClock, DICTIONARY, claws)
	MB_BIND(LabHardWallPullClock, DICTIONARY, bases)
	MB_BIND(LabHardWallPullClock, DICTIONARY, wall_bases)
	MB_BIND_VAR(LabHardWallPullClock, next_at)
	MB_BIND(LabHardWallPullClock, INT, serial)
	MB_BIND_VAR(LabHardWallPullClock, release_wait)
	MB_BIND_VAR(LabHardWallPullClock, release_at)
	MB_BIND_VAR(LabHardWallPullClock, wait_phase)
	MB_BIND(LabHardWallPullClock, BOOL, ring_group_seen)
	MB_BIND(LabHardWallPullClock, CALLABLE, available_claws)
	MB_BIND_VAR(LabHardWallPullClock, pending_source)
	MB_BIND_VAR(LabHardWallPullClock, pending_phase)
	MB_BIND(LabHardWallPullClock, BOOL, waiting_for_claws)
}

// ------------------------------------------------------------------ statics

Array LabHardController::specs_from_document(const Dictionary &doc) {
	return specs_from_document_owned(doc, nullptr);
}

Array LabHardController::specs_from_document_owned(const Dictionary &doc, std::vector<Ref<LabHardPhaseSpec>> *owned) {
	Array out;
	const Array phases = ga(doc, "phases");
	for (int64_t n = 0; n < phases.size(); n++) {
		const Dictionary row = phases[n];
		const String gate = String(row.get("gate", ""));
		const Variant required = row.get("damage_required", Variant());
		double value = required.get_type() == Variant::DICTIONARY ? F(Dictionary(required).get("value", (int64_t)10000))
																 : (!is_null(required) ? F(required) : 10000.0);
		double duration;
		if (gate == "time") {
			duration = F(row.get("min_time_s", row["duration_s"]));
			value = 0.0;
		} else if (gate == "damage") {
			duration = 0.0;
		} else {
			duration = F(row.get("min_time_s", row["duration_s"]));
		}
		Ref<LabHardPhaseSpec> spec;
		spec.instantiate();
		spec->phase_id = String(row["id"]);
		spec->duration_s = duration;
		spec->damage_required = value;
		if (owned != nullptr) owned->push_back(spec);
		out.push_back(spec);
	}
	return out;
}

int64_t LabHardController::bisect_right(const Array &values, double x) {
	int64_t n = 0;
	for (int64_t i = 0; i < values.size(); i++) {
		if (F(values[i]) <= x) {
			n += 1;
		}
	}
	return n;
}

Array LabHardController::sample(const Ref<RandomNumberGenerator> &rng, const Array &pool, int64_t k) {
	Array copy = pool.duplicate();
	Array out;
	const int64_t count = mb::mini(k, copy.size());
	for (int64_t i = 0; i < count; i++) {
		const int64_t j = rng->randi_range(0, int32_t(copy.size() - 1));
		out.push_back(copy[j]);
		copy.remove_at(j);
	}
	return out;
}

Array LabHardController::arm_layout(const Dictionary &pack) {
	Dictionary claws, bases;
	const Array claw_ids = pack["claw_ids"];
	for (int64_t n = 0; n < claw_ids.size(); n++) {
		const Variant claw = claw_ids[n];
		const int64_t base = I(gd(gd(tpl(pack, claw), "move"), "relativeto").get("objid", (int64_t)0));
		if (base != 0) {
			claws[base] = I(claw);
			bases[I(claw)] = base;
		}
	}
	Dictionary walls;
	const Array pulls = ga(pack["arm_motion"], "wall_pulls");
	for (int64_t n = 0; n < pulls.size(); n++) {
		const Dictionary row = pulls[n];
		const Variant base2 = bases.get(I(row.get("claw", (int64_t)0)), Variant());
		if (!is_null(base2)) {
			walls[I(row["wall"])] = base2;
		}
	}
	return three(claws, bases, walls);
}

Dictionary LabHardController::randomised_pull_plan(const Dictionary &pack, const Ref<RandomNumberGenerator> &rng) {
	Array pool = Array(pack["wall_ids"]).duplicate();
	pool.sort();
	Dictionary groups;
	const Array pulls = ga(pack["arm_motion"], "wall_pulls");
	for (int64_t n = 0; n < pulls.size(); n++) {
		const Dictionary row = pulls[n];
		const String key = key2(row.get("phase_index", Variant()), row.get("group_at", Variant()));
		if (!groups.has(key)) {
			groups[key] = Array();
		}
		Array(groups[key]).push_back(I(row["wall"]));
	}
	Dictionary plan;
	const Array keys = groups.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Array recorded = groups[keys[n]];
		const Array drawn = recorded.size() > 0 && recorded.size() <= pool.size() ? sample(rng, pool, recorded.size()) : recorded.duplicate();
		Array sorted_rec = recorded.duplicate();
		sorted_rec.sort();
		Dictionary m;
		for (int64_t i = 0; i < sorted_rec.size(); i++) {
			m[sorted_rec[i]] = drawn[i];
		}
		plan[keys[n]] = m;
	}
	return plan;
}

Dictionary LabHardController::remap_pull_row(Dictionary row, const Dictionary &plan, const Array &layout) {
	const Dictionary claws = layout[0];
	const Dictionary walls = layout[2];
	const String key = key2(row.get("phase_index", Variant()), row.get("group_at", Variant()));
	const Variant mapping = plan.get(key, Variant());
	Array group;
	const Array list = row.get("group_walls", one(row.get("wall", Variant())));
	for (int64_t n = 0; n < list.size(); n++) {
		group.push_back(I(list[n]));
	}
	if (!is_null(mapping)) {
		const Dictionary m = mapping;
		for (int64_t i = 0; i < group.size(); i++) {
			group[i] = I(m.get(group[i], group[i]));
		}
	}
	row["group_walls"] = group;
	const int64_t old_wall = I(row.get("wall", (int64_t)0));
	const int64_t new_wall = !is_null(mapping) ? I(Dictionary(mapping).get(old_wall, old_wall)) : old_wall;
	if (new_wall != old_wall) {
		row["wall"] = new_wall;
		row["walls"] = one(new_wall);
		const Variant old_base = walls.get(old_wall, Variant());
		const Variant new_base = walls.get(new_wall, Variant());
		if (!is_null(old_base) && !is_null(new_base)) {
			row["claw"] = claws.get(new_base, row.get("claw", Variant()));
			row["claws"] = one(row["claw"]);
			Dictionary home = gd(row, "claw_home").duplicate(true);
			home["relativeto"] = kv({ { "objid", I(new_base) } });
			row["claw_home"] = home;
			Array seekers;
			const Array ss = ga(row, "seekers");
			for (int64_t n = 0; n < ss.size(); n++) {
				Dictionary d = Dictionary(ss[n]).duplicate(true);
				d["arm_base"] = I(new_base);
				d["arm_claw"] = I(claws.get(new_base, (int64_t)0));
				d["arm_segment"] = (int64_t)0;
				seekers.push_back(d);
			}
			row["seekers"] = seekers;
		}
	}
	return row;
}

Array LabHardController::wall_normal(const Dictionary &props, const Array &bounds) {
	const double x = F(props["xmp"]);
	const double y = F(props["ymp"]);
	const double w = F(props["wmp"]);
	const double h = F(props["hmp"]);
	const double faces[4] = { std::fabs(x + w - F(bounds[0])), std::fabs(x - F(bounds[2])), std::fabs(y + h - F(bounds[1])),
		std::fabs(y - F(bounds[3])) };
	static const int64_t NORMALS[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
	int best = 0;
	for (int f = 0; f < 4; f++) {
		if (faces[f] < faces[best]) {
			best = f;
		}
	}
	return two(NORMALS[best][0], NORMALS[best][1]);
}

// ------------------------------------------------------------------ controller

void LabHardController::setup(const Dictionary &p_pack, const Ref<RandomNumberGenerator> &r) {
	pack = p_pack;
	rng = r;
	machine.instantiate();
	machine->owned_specs.clear();
	machine->specs = specs_from_document_owned(pack["phase_doc"], &machine->owned_specs);
	_layout = arm_layout(pack);
	const Dictionary plan = randomised_pull_plan(pack, rng);
	_build_schedules(plan);
	gas.instantiate();
	gas->setup(pack);
	special_gas.instantiate();
	special_gas->setup(pack, rng);
	rings.instantiate();
	rings->setup(pack, rng);
	wall_clock.instantiate();
	wall_clock->setup(pack, rng);
	events.push_back(kv({ { "kind", "boss_anim" }, { "anim", "SHOOT" }, { "phase", "p1" }, { "at", 0.0 } }));
}

void LabHardController::_build_schedules(const Dictionary &plan) {
	Array v, st, carry;
	const double fs = fight_start(pack);
	const Dictionary phase_doc = pack["phase_doc"];
	Array seq = ga(phase_doc, "attack_sequence");
	if (seq.is_empty()) {
		seq = ga(phase_doc, "volley_sequence");
	}
	for (int64_t n = 0; n < seq.size(); n++) {
		const Dictionary row = seq[n];
		const int64_t count = I(row.get("count", (int64_t)1));
		const String pattern = String(row.get("pattern", count == 1 ? "single" : (count == 3 ? "triple" : "ring")));
		Dictionary event = row.duplicate(true);
		event["kind"] = "volley";
		event["pattern"] = pattern;
		event["damage"] = (int64_t)45;
		if (pattern == "ring") {
			event["step_deg"] = 14.4;
		}
		const double at = F(row["at"]) - fs;
		const Dictionary spec = gd(row, "animation");
		const double default_lead = pattern == "single" ? 1.01 : pattern == "triple" ? 0.56 : pattern == "ring" ? 0.205 : 0.0;
		const double lead = F(spec.get("lead_s", default_lead));
		const bool triple_carry = pattern == "triple" && !is_null(row.get("phase_index", Variant())) && I(row["phase_index"]) == 1 &&
				!is_null(row.get("phase_at", Variant()));
		if (lead != 0.0) {
			Dictionary anim = kv({ { "kind", "boss_anim" }, { "anim", pattern == "ring" ? "SHOOT4" : "SHOOT" }, { "suppress_with", "volley" },
					{ "pattern", pattern }, { "at", at } });
			if (!is_null(spec.get("animid", Variant()))) {
				anim["animid"] = spec["animid"];
				anim["time_ms"] = spec["time_ms"];
			}
			if (!is_null(row.get("phase_index", Variant()))) {
				anim["phase_index"] = row["phase_index"];
				anim["phase_at"] = mb::maxf(0.0, F(row["phase_at"]) - lead);
			}
			v.push_back(two(at - lead, anim));
			if (triple_carry) {
				carry.push_back(two(mb::maxf(0.0, F(row["phase_at"]) - lead), anim));
			}
		}
		v.push_back(two(at, event));
		if (triple_carry) {
			carry.push_back(two(F(row["phase_at"]), event));
		}
	}
	const Array waves = ga(pack["add_mechanics"], "bramble_waves");
	for (int64_t n = 0; n < waves.size(); n++) {
		const Dictionary wave = waves[n];
		Dictionary e = kv({ { "kind", "arm_pull" }, { "segments", Array(wave["tendrils"]).size() }, { "wave", wave } });
		if (!is_null(wave.get("phase_index", Variant()))) {
			e["phase_index"] = wave["phase_index"];
			e["phase_at"] = wave["phase_at"];
		}
		st.push_back(two(F(wave["at"]), e));
	}
	const Array pulls = ga(pack["arm_motion"], "wall_pulls");
	Dictionary groups;
	for (int64_t n = 0; n < pulls.size(); n++) {
		const Dictionary row = pulls[n];
		const String key = key2(row.get("phase_index", Variant()), row.get("group_at", Variant()));
		if (!groups.has(key)) {
			groups[key] = Array();
		}
		Array(groups[key]).push_back(I(row["wall"]));
	}
	for (int64_t n = 0; n < pulls.size(); n++) {
		const Dictionary row = pulls[n];
		const String k = key2(row.get("phase_index", Variant()), row.get("group_at", Variant()));
		Dictionary e2 = row.duplicate(true);
		e2["kind"] = "wall_pull";
		e2["walls"] = one(row["wall"]);
		e2["claws"] = one(row["claw"]);
		e2["group_walls"] = Array(groups.get(k, one(row["wall"]))).duplicate();
		e2["captured_pull"] = e2.duplicate(true);
		remap_pull_row(e2, plan, _layout);
		st.push_back(two(F(row["at"]) - (!is_null(row.get("phase_index", Variant())) ? 0.0 : F(row.get("anim_lead_s", 0.0))), e2));
	}
	Variant periods;
	const Array phases = ga(phase_doc, "phases");
	if (!carry.is_empty() && phases.size() > 1) {
		const Dictionary p1 = phases[1];
		const double base_period = F(p1.get("pattern_duration_s", p1["duration_s"]));
		for (int64_t phase_index = 2; phase_index < phases.size(); phase_index++) {
			for (int64_t n = 0; n < carry.size(); n++) {
				const Array pair = carry[n];
				Dictionary e3 = Dictionary(pair[1]).duplicate(true);
				e3["phase_index"] = phase_index;
				e3["phase_at"] = pair[0];
				v.push_back(two(pair[0], e3));
			}
		}
		Array ps;
		for (int64_t n = 0; n < phases.size(); n++) {
			const Dictionary p = phases[n];
			ps.push_back(F(p.get("pattern_duration_s", p["duration_s"])));
		}
		for (int64_t phase_index = 2; phase_index < ps.size(); phase_index++) {
			ps[phase_index] = base_period;
		}
		periods = ps;
	}
	volleys.instantiate();
	volleys->setup(pack, v, periods, Callable());
	structures.instantiate();
	structures->setup(pack, st, Variant(), mb::method_callable(this, &LabHardController::_remap_repeated));
	seekers.instantiate();
	seekers->setup(pack, Array(), Variant(), Callable());
}

Dictionary LabHardController::_remap_repeated(Dictionary event) {
	if (String(event.get("kind", "")) != "wall_pull" || I(event.get("loop", (int64_t)0)) == 0) {
		return event;
	}
	const Dictionary captured = event["captured_pull"];
	const String key = key2(captured.get("phase_index", Variant()), captured.get("group_at", Variant()));
	const String cycle_key = key + String("|") + event["loop"].stringify();
	if (!_repeated_plan.has(cycle_key)) {
		Array original;
		const Array gw = captured["group_walls"];
		for (int64_t n = 0; n < gw.size(); n++) {
			original.push_back(I(gw[n]));
		}
		original.sort();
		Array pool = Array(pack["wall_ids"]).duplicate();
		pool.sort();
		Array drawn;
		if (original.size() <= pool.size()) {
			drawn = sample(rng, pool, original.size());
		} else {
			for (int64_t n = 0; n < original.size(); n++) {
				drawn.push_back(pool[rng->randi_range(0, int32_t(pool.size() - 1))]);
			}
		}
		Dictionary m;
		for (int64_t i = 0; i < original.size(); i++) {
			m[original[i]] = drawn[i];
		}
		_repeated_plan[cycle_key] = m;
	}
	Dictionary fresh = captured.duplicate(true);
	fresh["at"] = event["at"];
	fresh["phase"] = event["phase"];
	fresh["loop"] = event["loop"];
	Dictionary plan;
	plan[key] = _repeated_plan[cycle_key];
	return remap_pull_row(fresh, plan, _layout);
}

void LabHardController::note_wall_hold(double until, double release_at) {
	_wall_hold_until = mb::maxf(_wall_hold_until, until);
	wall_clock->note_release(release_at);
}

void LabHardController::add_damage(double value) {
	machine->add_damage(value);
}

Array LabHardController::step(double dt, const Variant &aim_deg) {
	if (machine->finished) {
		return Array();
	}
	const double tick_start = time;
	time += dt;
	Array out;
	const double held = mb::minf(dt, mb::maxf(0.0, _wall_hold_until - tick_start));
	Array transitions;
	if (held > 0.0) {
		machine->hold = true;
		machine->step(held);
	}
	machine->hold = false;
	if (dt - held > 0.0 || held == 0.0) {
		transitions = machine->step(dt - held);
	}
	for (int64_t n = 0; n < transitions.size(); n++) {
		const Dictionary t = transitions[n];
		const int64_t index = t["index"];
		const Variant next = index + 1 < machine->specs.size() ? Variant(Object::cast_to<LabHardPhaseSpec>(machine->specs[index + 1])->phase_id)
															   : Variant("dead");
		out.push_back(kv({ { "kind", "phase_change" }, { "phase", next }, { "anim", transition_anim(index) }, { "at", t["at"] },
				{ "phase_damage", t["phase_damage"] } }));
	}
	const int64_t phase = machine->index;
	const double age = machine->time_in_phase;
	if (machine->finished) {
		death_emitted = true;
		out.push_back(kv({ { "kind", "death" }, { "at", time } }));
		return out;
	}
	out.append_array(gas->step(time));
	out.append_array(special_gas->step(time));
	bool suppress = gas->suppressed || special_gas->suppressed;
	if (gas->stopped && !_gas_resume_done && !rings->enabled) {
		suppress = true;
		_gas_resume_done = true;
	}
	Array recorded = volleys->step(time, phase, age, suppress ? one("volley") : Array());
	if (rings->enabled && phase >= 2) {
		if (is_null(rings->unlock_at)) {
			Array only_triples;
			for (int64_t n = 0; n < recorded.size(); n++) {
				const Dictionary r = recorded[n];
				if (String(r.get("pattern", "")) == "triple") {
					only_triples.push_back(r);
				}
			}
			recorded = only_triples;
		} else {
			recorded = Array();
		}
	}
	out.append_array(recorded);
	Array resume;
	if (gas->active()) {
		resume.push_back(gas->start + F(gas->wave_offsets[gas->wave_offsets.size() - 1]) + gas->resume_tail);
	}
	if (special_gas->active() && !is_null(special_gas->ends_at)) {
		resume.push_back(F(special_gas->ends_at));
	}
	out.append_array(rings->step(time, phase, suppress, !resume.is_empty() ? resume.max() : Variant(), aim_deg));
	Array wall_events = structures->step(time, phase, age, Array());
	if (wall_clock->enabled) {
		Array kept;
		for (int64_t n = 0; n < wall_events.size(); n++) {
			const Dictionary r = wall_events[n];
			if (String(r["kind"]) != "wall_pull") {
				kept.push_back(r);
			}
		}
		wall_events = kept;
		wall_events.append_array(wall_clock->step(time, phase, age));
	}
	out.append_array(wall_events);
	out.append_array(seekers->step(time, phase, age, Array()));
	return out;
}

Dictionary LabHardController::status() const {
	Dictionary s = machine->status();
	s["time"] = Math::snapped(time, 0.001);
	s["death"] = death_emitted;
	s["gas"] = kv({ { "active", gas->active() }, { "started", gas->started }, { "stopped", gas->stopped } });
	s["special_gas"] = kv({ { "active", special_gas->active() }, { "started", special_gas->started } });
	s["rings_unlocked"] = !is_null(rings->unlock_at);
	return s;
}

void LabHardController::_bind_methods() {
	ClassDB::bind_static_method("LabHardController", D_METHOD("specs_from_document", "doc"), &LabHardController::specs_from_document);
	ClassDB::bind_static_method("LabHardController", D_METHOD("bisect_right", "values", "x"), &LabHardController::bisect_right);
	ClassDB::bind_static_method("LabHardController", D_METHOD("sample", "rng", "pool", "k"), &LabHardController::sample);
	ClassDB::bind_static_method("LabHardController", D_METHOD("arm_layout", "pack"), &LabHardController::arm_layout);
	ClassDB::bind_static_method("LabHardController", D_METHOD("randomised_pull_plan", "pack", "rng"), &LabHardController::randomised_pull_plan);
	ClassDB::bind_static_method("LabHardController", D_METHOD("remap_pull_row", "row", "plan", "layout"), &LabHardController::remap_pull_row);
	ClassDB::bind_static_method("LabHardController", D_METHOD("wall_normal", "props", "bounds"), &LabHardController::wall_normal);
	ClassDB::bind_method(D_METHOD("setup", "pack", "rng"), &LabHardController::setup);
	ClassDB::bind_method(D_METHOD("_remap_repeated", "event"), &LabHardController::_remap_repeated);
	ClassDB::bind_method(D_METHOD("note_wall_hold", "until", "release_at"), &LabHardController::note_wall_hold);
	ClassDB::bind_method(D_METHOD("add_damage", "value"), &LabHardController::add_damage);
	ClassDB::bind_method(D_METHOD("step", "dt", "aim_deg"), &LabHardController::step);
	ClassDB::bind_method(D_METHOD("status"), &LabHardController::status);
	MB_BIND(LabHardController, OBJECT, rng)
	MB_BIND(LabHardController, OBJECT, machine)
	MB_BIND(LabHardController, FLOAT, time)
	MB_BIND(LabHardController, ARRAY, events)
	MB_BIND(LabHardController, BOOL, death_emitted)
	MB_BIND(LabHardController, OBJECT, volleys)
	MB_BIND(LabHardController, OBJECT, structures)
	MB_BIND(LabHardController, OBJECT, seekers)
	MB_BIND(LabHardController, OBJECT, gas)
	MB_BIND(LabHardController, OBJECT, special_gas)
	MB_BIND(LabHardController, OBJECT, rings)
	MB_BIND(LabHardController, OBJECT, wall_clock)
	MB_BIND(LabHardController, BOOL, _gas_resume_done)
	MB_BIND(LabHardController, FLOAT, _wall_hold_until)
	MB_BIND(LabHardController, DICTIONARY, _repeated_plan)
	MB_BIND(LabHardController, ARRAY, _layout)
}
