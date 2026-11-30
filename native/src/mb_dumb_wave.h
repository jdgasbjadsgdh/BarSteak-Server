#pragma once

// The Elite Underground Base wave rooms' controller (game/scripts/missions/
// dumb_wave.gd, DumbWaveMission.Controller: r4's DumbWaveController, the
// endless wave and the normal twenty-wave room) in native code: lane MB
// module MB9. Field for field (MB_FIELD properties of the script's names and
// shapes) and method for method; the room's wave table (`waves`, as
// WorldData loads it) comes in at setup.
// Script reference: the inner Controller (BARSTEAK_GLUE_NATIVE=0, or a
// library without this class); tools/dumb_wave_native_verify.

#include "mb_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>

class DumbWaveController : public godot::RefCounted {
	GDCLASS(DumbWaveController, godot::RefCounted)

	void _emit(const char *kind, const godot::Dictionary &values = godot::Dictionary());
	void _countdown(int64_t w, double seconds);
	void _title_tick();
	void _start_wave();
	void _shuffle(godot::Array list);

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Dictionary, config)
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(double, spawn_rate)
	MB_FIELD(double, time)
	MB_FIELD(int64_t, wave)
	MB_FIELD(int64_t, cycle)
	MB_FIELD(godot::String, state)
	MB_FIELD(godot::Array, events)
	MB_FIELD(godot::Dictionary, alive)
	MB_FIELD(int64_t, pending)
	MB_FIELD(int64_t, issued)
	MB_FIELD(int64_t, created)
	MB_FIELD(double, next_spawn)
	MB_FIELD(double, until)
	MB_FIELD(godot::Variant, last_number)
	MB_FIELD(godot::Array, groups)
	MB_FIELD(int64_t, group_index)
	MB_FIELD(godot::Dictionary, row)

	DumbWaveController();

	// Controller._init(mission, seed): the mission's wave table
	void setup(const godot::Dictionary &p_config, int64_t p_seed);
	void emit(const godot::String &kind, const godot::Dictionary &values);
	godot::Array take_events();
	godot::Array begin();
	int64_t pattern_wave(int64_t w) const;
	double interval(int64_t w) const;
	int64_t quota(int64_t w) const;
	void npc_created(int64_t identity);
	void npc_died(int64_t identity);
	godot::Array step(double dt);
	godot::Dictionary status() const;
};
