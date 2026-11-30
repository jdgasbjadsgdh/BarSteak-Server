#pragma once

// The Elite Underground Base boss fought on its own (game/scripts/missions/
// dumb_boss.gd, DumbBossMission.Controller: r4's dumb_boss controller) in
// native code: lane MB module MB10. Field for field (MB_FIELD properties of
// the script's names and shapes) and method for method. The mission's data
// (its boss table B, behaviour, wave timing, programs, animations, the boss
// id) comes in at setup, and the mission's own _weighted_pick (on the room's
// RNG, not the controller's) is called back through a Callable where the
// script calls it. DumbMidMission.motion_position and
// DumbBossMission.boss_eye_frame are ported with it.
// Script reference: the inner Controller (BARSTEAK_GLUE_NATIVE=0, or a
// library without this class); tools/dumb_boss_native_verify.

#include "mb_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/callable.hpp>

class DumbBossController : public godot::RefCounted {
	GDCLASS(DumbBossController, godot::RefCounted)

	godot::Dictionary B, programs, animations;
	int64_t boss_id = 85;
	godot::Callable weighted_pick;

	void _emit(const char *kind, const godot::Dictionary &values = godot::Dictionary());
	void _enter(const godot::String &s);
	void _emit_move(const godot::Array &point, double duration, bool eased = false, bool eye = false, double cruise_speed = 0.0);
	void _leave_attack();
	void _leave_state();
	godot::Array _grid_point();
	void _attack_tick();
	godot::Array _channels() const;
	double _next_channel_event() const;
	void _start_volley(const godot::String &kind);
	void _volley_tick(const godot::String &kind);
	void _volley_done(const godot::String &kind);
	void _wave_tick();
	godot::String _pick_region();

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(godot::Array, gates)
	MB_FIELD(godot::Array, attack_windows)
	MB_FIELD(godot::Array, wave_windows)
	MB_FIELD(godot::Array, wave_spawns)
	MB_FIELD(godot::Array, regions)
	MB_FIELD(double, time)
	MB_FIELD(godot::String, state)
	MB_FIELD(double, state_at)
	MB_FIELD(double, state_until)
	MB_FIELD(int64_t, stage)
	MB_FIELD(double, stage_damage)
	MB_FIELD(double, total_damage)
	MB_FIELD(godot::Array, pending)
	MB_FIELD(godot::Variant, heavy_id)
	MB_FIELD(bool, boss_spawned)
	MB_FIELD(bool, finished)
	MB_FIELD(bool, final_stage_cleared)
	MB_FIELD(int64_t, waves)
	MB_FIELD(int64_t, spawned)
	MB_FIELD(double, next_move_at)
	MB_FIELD(double, next_spawn_at)
	MB_FIELD(double, spawn_interval)
	MB_FIELD(int64_t, spawns_left)
	MB_FIELD(int64_t, wave_heavies)
	MB_FIELD(godot::Dictionary, volleys)
	MB_FIELD(godot::Dictionary, next_volley)
	MB_FIELD(godot::Variant, move_target)
	MB_FIELD(godot::Array, motion_start)
	MB_FIELD(godot::Dictionary, motion)
	MB_FIELD(double, motion_epoch)
	MB_FIELD(bool, pending_stage)
	MB_FIELD(int64_t, cycle_stage)
	MB_FIELD(bool, slow_reveal_move)
	MB_FIELD(godot::Variant, planned_grid_point)
	MB_FIELD(double, next_eye_plan_at)

	DumbBossController();

	// DumbMidMission.motion_position, DumbBossMission.boss_eye_frame,
	// Controller._list
	static godot::Array motion_position(const godot::Array &start, const godot::Dictionary &move, double elapsed);
	static godot::Variant boss_eye_frame(const godot::Dictionary &b, double dx, double dy);
	static godot::Array list_of(const godot::Variant &value, const godot::Array &fallback);

	// Controller._init(mission, seed)
	void setup(const godot::Dictionary &p_b, const godot::Dictionary &behaviour, const godot::Dictionary &wave_timing,
			const godot::Dictionary &p_programs, const godot::Dictionary &p_animations, int64_t p_boss_id, int64_t p_seed,
			const godot::Callable &p_weighted_pick);
	godot::Array begin();
	void emit(const godot::String &kind, const godot::Dictionary &values);
	void npc_died(int64_t objid);
	bool add_damage(double value, int64_t objid);
	bool vulnerable() const;
	bool armored() const;
	double gate() const;
	godot::Array position() const;
	godot::Array step(double dt);
	godot::Array _drain();
	godot::Dictionary status() const;
};
