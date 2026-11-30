#pragma once

// The Elite Temple of the Lost Mid (game/scripts/missions/lab_mid.gd,
// LabMidMission): its terrain and its controller in native code, lane MB
// module MB8.
//   - LabMidTerrain: LabMidMission.Terrain (support, the zombies' ballistic
//     step with swept walls and one-way floors, the seeds' landing, the
//     bullets' walls). bullet_hit is MissionKernel.lab_bullet_hit where the
//     script uses that kernel (`use_kernel`), else the script's own loop;
//   - LabMidController: LabMidMission.Controller (r4's LabMidController: the
//     shield blocks' damage, seeds and deaths, the attack segments and
//     volleys, the eye's body and phase two), field for field.
// The mission's data (mechanics, timegates, blocks, boss id) comes in at
// setup; the RNG is the adapter's own, as the script's.
// Script reference: the inner Terrain and Controller (BARSTEAK_GLUE_NATIVE=0,
// or a library without these classes); tools/lab_mid_native_verify.

#include "mb_rules.h"

#include "mission_kernel.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>

class LabMidTerrain : public godot::RefCounted {
	GDCLASS(LabMidTerrain, godot::RefCounted)

	godot::Ref<MissionKernel> kernel;

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Array, surfaces)

	void setup(const godot::Dictionary &templates, bool use_kernel);
	godot::Variant support(double x, double y, double w, double h) const;
	void step(godot::Dictionary body, double dt, double vx, double gravity, double terminal) const;
	godot::Variant seed_hit(double x, double old_y, double new_y) const;
	bool bullet_hit(const godot::Array &start, const godot::Array &end) const;
};

class LabMidController : public godot::RefCounted {
	GDCLASS(LabMidController, godot::RefCounted)

	godot::Dictionary mechanics;
	int64_t boss_id = 3;

	void _emit_seeds(const godot::Dictionary &block, int64_t count, const char *source);
	void _kill_block(godot::Dictionary block);
	int64_t _pattern_for(int64_t alive) const;
	void _enter_segment();

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(double, check_period)
	MB_FIELD(double, first_gate)
	MB_FIELD(double, seed_damage)
	MB_FIELD(int64_t, death_seed_min)
	MB_FIELD(int64_t, death_seed_max)
	MB_FIELD(double, boss_body_hp)
	MB_FIELD(double, boss_phase2_fraction)
	MB_FIELD(godot::Variant, boss_phase2_anim)
	MB_FIELD(double, bullet_period)
	MB_FIELD(double, segment_period)
	MB_FIELD(double, segment_pause)
	MB_FIELD(double, segment_resume)
	MB_FIELD(double, time)
	MB_FIELD(godot::Array, events)
	MB_FIELD(godot::String, state)
	MB_FIELD(godot::Dictionary, blocks)
	MB_FIELD(godot::Array, order)
	MB_FIELD(double, next_death_at)
	MB_FIELD(double, next_segment)
	MB_FIELD(int64_t, pattern_size)
	MB_FIELD(bool, vulnerable)
	MB_FIELD(double, boss_hp)
	MB_FIELD(double, boss_damage)
	MB_FIELD(int64_t, boss_phase)
	MB_FIELD(bool, death_emitted)
	MB_FIELD(double, next_bullet)

	LabMidController();

	// Controller._init(mission, rng): the mission's mechanics, timegates,
	// scene blocks and boss id.
	void setup(const godot::Dictionary &p_mechanics, const godot::Dictionary &p_timegates, const godot::Array &p_blocks, int64_t p_boss_id,
			const godot::Ref<godot::RandomNumberGenerator> &r);
	godot::Array drain();
	int64_t alive_count() const;
	godot::Array pending_blocks() const;
	void add_damage(double value, int64_t objid);
	godot::Array step(double dt);
	godot::Dictionary status() const;
};
