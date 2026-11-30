#pragma once

// The Elite Temple of the Lost boss's controller (game/scripts/missions/
// lab_hard.gd: LabHardMission.Controller and the r4 classes it drives) in
// native code: lane MB module MB7. One native class per script class, field
// for field (MB_FIELD properties of the script's names and shapes), so the
// adapter's reads (ctl.machine.index, ctl.machine.spec().damage_required,
// ctl.wall_clock.claws, ctl.gas.note_wall_pull ...) are unchanged:
//   LabHardPhaseSpec, LabHardPhaseMachine, LabHardPhaseSchedule,
//   LabHardGasScheduler, LabHardSpecialGasScheduler, LabHardRingBurstClock,
//   LabHardWallPullClock, LabHardController;
// and the script's statics (specs_from_document, _bisect_right, _sample,
// arm_layout, randomised_pull_plan, remap_pull_row, wall_normal) on
// LabHardController. The pack comes in as a Dictionary of the fields these
// read (templates, phase_doc, gas_mode, line_gas, special_gas,
// attack_policy, arm_motion, add_mechanics, wall_ids, claw_ids, bounds).
// Sorts go through the engine's own sort_custom with the script's
// comparators, so equal keys keep the script's order; the controller's RNG
// is the adapter's own, as the script's.
// Script reference: the inner classes (BARSTEAK_GLUE_NATIVE=0, or a library
// without these classes); tools/lab_hard_control_native_verify.

#include "mb_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>

#include <vector>
#include <godot_cpp/variant/callable.hpp>

class LabHardPhaseSpec : public godot::RefCounted {
	GDCLASS(LabHardPhaseSpec, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::String, phase_id)
	MB_FIELD(double, duration_s)
	MB_FIELD(double, damage_required)
};

class LabHardPhaseMachine : public godot::RefCounted {
	GDCLASS(LabHardPhaseMachine, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Array, specs)
	MB_FIELD(int64_t, index)
	MB_FIELD(double, time_in_phase)
	MB_FIELD(double, damage_in_phase)
	MB_FIELD(double, total_damage)
	MB_FIELD(double, clock)
	MB_FIELD(bool, finished)
	MB_FIELD(bool, hold)
	// the specs' owners beside `specs`: the standalone's compat Variant does
	// not own a RefCounted (lane MA's finding), so specs held only in the
	// Array would be freed (the standalone LabHard crashed on spec())
	std::vector<godot::Ref<LabHardPhaseSpec>> owned_specs;

	LabHardPhaseSpec *spec_ptr() const;
	godot::Ref<LabHardPhaseSpec> spec() const;
	void add_damage(double value);
	godot::Array step(double dt);
	godot::Dictionary status() const;
};

class LabHardPhaseSchedule : public godot::RefCounted {
	GDCLASS(LabHardPhaseSchedule, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Array, periods)
	MB_FIELD(godot::Array, rows)
	MB_FIELD(bool, repeat)
	MB_FIELD(godot::Callable, map_event)
	MB_FIELD(int64_t, phase)
	MB_FIELD(int64_t, cursor)
	MB_FIELD(int64_t, cycle)

	LabHardPhaseSchedule();
	void setup(const godot::Dictionary &pack, const godot::Array &rows_in, const godot::Variant &periods_in, const godot::Callable &map_event_in);
	godot::Array step(double now, int64_t at_phase, double age, const godot::Array &suppressed);
};

class LabHardGasScheduler : public godot::RefCounted {
	GDCLASS(LabHardGasScheduler, godot::RefCounted)

	godot::Dictionary pack;

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Array, wave_offsets)
	MB_FIELD(double, anim_lead)
	MB_FIELD(double, resume_tail)
	MB_FIELD(double, suppress_lead)
	MB_FIELD(godot::String, axis)
	MB_FIELD(godot::Array, walls)
	MB_FIELD(double, start)
	MB_FIELD(int64_t, waves)
	MB_FIELD(bool, fired)
	MB_FIELD(bool, started)
	MB_FIELD(bool, stopped)
	MB_FIELD(bool, suppressed)
	MB_FIELD(int64_t, anim_cursor)
	MB_FIELD(bool, announced)
	MB_FIELD(godot::String, group_key)
	MB_FIELD(double, first_offset)
	MB_FIELD(double, cell_mp)
	MB_FIELD(double, gap_mp)
	MB_FIELD(double, lifetime_s)
	MB_FIELD(double, front_speed)
	MB_FIELD(double, spawn_interval)

	LabHardGasScheduler();
	void setup(const godot::Dictionary &p_pack);
	bool active() const;
	void note_wall_pull(const godot::Dictionary &row, int64_t phase_index);
	godot::Array step(double now);
};

class LabHardSpecialGasScheduler : public godot::RefCounted {
	GDCLASS(LabHardSpecialGasScheduler, godot::RefCounted)

	godot::Dictionary pack;

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(double, gas_chance)
	MB_FIELD(godot::String, roll_scope)
	MB_FIELD(double, first_burst_delay)
	MB_FIELD(double, suppression_delay)
	MB_FIELD(double, resume_tail)
	MB_FIELD(godot::Array, bursts)
	MB_FIELD(godot::Array, burst_offsets)
	MB_FIELD(godot::Array, timeline)
	MB_FIELD(int64_t, cursor)
	MB_FIELD(bool, rolled_once)
	MB_FIELD(godot::Dictionary, seen_groups)
	MB_FIELD(bool, started)
	MB_FIELD(bool, stopped)
	MB_FIELD(bool, suppressed)
	MB_FIELD(godot::Variant, ends_at)
	MB_FIELD(godot::String, active_group)
	MB_FIELD(double, anchor_action_end)
	MB_FIELD(double, suppression_at)
	MB_FIELD(godot::Dictionary, planned_walls)

	LabHardSpecialGasScheduler();
	void setup(const godot::Dictionary &p_pack, const godot::Ref<godot::RandomNumberGenerator> &r);
	bool active() const;
	void note_wall_pull(const godot::Dictionary &row, int64_t phase_index, const godot::Variant &picker);
	godot::Array step(double now);
};

class LabHardRingBurstClock : public godot::RefCounted {
	GDCLASS(LabHardRingBurstClock, godot::RefCounted)

	void _begin(double when, const godot::Variant &aim_deg);

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Dictionary, policy)
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(bool, enabled)
	MB_FIELD(godot::Variant, unlock_at)
	MB_FIELD(godot::Variant, unlock_group)
	MB_FIELD(godot::Variant, start)
	MB_FIELD(godot::Array, offsets)
	MB_FIELD(int64_t, cursor)
	MB_FIELD(int64_t, anim_cursor)
	MB_FIELD(double, base)
	MB_FIELD(int64_t, direction)
	MB_FIELD(double, rest)
	MB_FIELD(bool, paused)

	LabHardRingBurstClock();
	void setup(const godot::Dictionary &pack, const godot::Ref<godot::RandomNumberGenerator> &r);
	void note_wall_pull(const godot::Dictionary &row, int64_t phase);
	godot::Array step(double now, int64_t phase, bool suppressed, const godot::Variant &resume_at, const godot::Variant &aim_deg);
};

class LabHardWallPullClock : public godot::RefCounted {
	GDCLASS(LabHardWallPullClock, godot::RefCounted)

	godot::Dictionary pack;
	godot::Variant _pick(const godot::Array &list);
	godot::Array _samples(const char *table_key, const char *fallback_key, double fallback, int64_t phase) const;

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(godot::Dictionary, policy)
	MB_FIELD(bool, enabled)
	MB_FIELD(godot::Dictionary, groups)
	MB_FIELD(godot::Dictionary, group_phase)
	MB_FIELD(godot::Dictionary, claws)
	MB_FIELD(godot::Dictionary, bases)
	MB_FIELD(godot::Dictionary, wall_bases)
	MB_FIELD(godot::Variant, next_at)
	MB_FIELD(int64_t, serial)
	MB_FIELD(godot::Variant, release_wait)
	MB_FIELD(godot::Variant, release_at)
	MB_FIELD(godot::Variant, wait_phase)
	MB_FIELD(bool, ring_group_seen)
	MB_FIELD(godot::Callable, available_claws)
	MB_FIELD(godot::Variant, pending_source)
	MB_FIELD(godot::Variant, pending_phase)
	MB_FIELD(bool, waiting_for_claws)

	void setup(const godot::Dictionary &p_pack, const godot::Ref<godot::RandomNumberGenerator> &r);
	void note_release(double until);
	godot::Array step(double now, int64_t phase, double age);
};

class LabHardController : public godot::RefCounted {
	GDCLASS(LabHardController, godot::RefCounted)

	godot::Dictionary pack;
	void _build_schedules(const godot::Dictionary &plan);

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(godot::Ref<LabHardPhaseMachine>, machine)
	MB_FIELD(double, time)
	MB_FIELD(godot::Array, events)
	MB_FIELD(bool, death_emitted)
	MB_FIELD(godot::Ref<LabHardPhaseSchedule>, volleys)
	MB_FIELD(godot::Ref<LabHardPhaseSchedule>, structures)
	MB_FIELD(godot::Ref<LabHardPhaseSchedule>, seekers)
	MB_FIELD(godot::Ref<LabHardGasScheduler>, gas)
	MB_FIELD(godot::Ref<LabHardSpecialGasScheduler>, special_gas)
	MB_FIELD(godot::Ref<LabHardRingBurstClock>, rings)
	MB_FIELD(godot::Ref<LabHardWallPullClock>, wall_clock)
	MB_FIELD(bool, _gas_resume_done)
	MB_FIELD(double, _wall_hold_until)
	MB_FIELD(godot::Dictionary, _repeated_plan)
	MB_FIELD(godot::Array, _layout)

	// the script's statics
	static godot::Array specs_from_document(const godot::Dictionary &doc);
	// specs_from_document, each spec also held by `owned`
	static godot::Array specs_from_document_owned(const godot::Dictionary &doc, std::vector<godot::Ref<LabHardPhaseSpec>> *owned);
	static int64_t bisect_right(const godot::Array &values, double x);
	static godot::Array sample(const godot::Ref<godot::RandomNumberGenerator> &rng, const godot::Array &pool, int64_t k);
	static godot::Array arm_layout(const godot::Dictionary &pack);
	static godot::Dictionary randomised_pull_plan(const godot::Dictionary &pack, const godot::Ref<godot::RandomNumberGenerator> &rng);
	static godot::Dictionary remap_pull_row(godot::Dictionary row, const godot::Dictionary &plan, const godot::Array &layout);
	static godot::Array wall_normal(const godot::Dictionary &props, const godot::Array &bounds);

	// Controller._init(pack, rng)
	void setup(const godot::Dictionary &p_pack, const godot::Ref<godot::RandomNumberGenerator> &r);
	godot::Dictionary _remap_repeated(godot::Dictionary event);
	void note_wall_hold(double until, double release_at);
	void add_damage(double value);
	godot::Array step(double dt, const godot::Variant &aim_deg);
	godot::Dictionary status() const;
};
