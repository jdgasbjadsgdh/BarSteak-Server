#pragma once

// The Elite Underground Base Mid, the Bouncing Betty (game/scripts/missions/
// dumb_mid.gd, DumbMidMission.MidController: r4's DumbMidController) in
// native code: lane MB module MB11. Field for field (MB_FIELD properties of
// the script's names and shapes) and method for method; the mission's betty
// table and playable bounds come in at setup. DumbRoom.sweep_contact and
// the controller's statics (formation, triangle_path, shake_path) are
// ported with it; motion_position is MB10's.
// The script's emit merges without a copy, so events share what the
// script's share.
// Script reference: the inner MidController (BARSTEAK_GLUE_NATIVE=0, or a
// library without this class); tools/dumb_mid_native_verify.

#include "mb_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>

class DumbMidController : public godot::RefCounted {
	GDCLASS(DumbMidController, godot::RefCounted)

	godot::Array playable_bounds;

	void _emit(const char *kind, const godot::Dictionary &values = godot::Dictionary());
	godot::Array _scatter_velocity();
	godot::Dictionary _piece(int64_t identity, int64_t tier, const godot::Array &pos, bool invulnerable = false);
	void _shuffle(godot::Array list);
	void _assemble();
	void _assembly_motion();
	void _activate();
	godot::Array _sweep(godot::Array pos, const godot::Array &sz, godot::Array vel, double dt, bool bounce = true) const;
	void _triangle_travel();
	void _formation_motion(double dt);
	bool _can_finish_attack() const;
	void _scatter();

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Dictionary, config)
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(double, time)
	MB_FIELD(godot::String, state)
	MB_FIELD(godot::Array, events)
	MB_FIELD(godot::Dictionary, parts)
	MB_FIELD(godot::Array, group)
	MB_FIELD(godot::Dictionary, fragments)
	MB_FIELD(int64_t, cycle)
	MB_FIELD(int64_t, stage)
	MB_FIELD(double, until)
	MB_FIELD(int64_t, next_id)
	MB_FIELD(godot::Array, player)
	MB_FIELD(godot::String, shape)
	MB_FIELD(godot::Array, geometry)
	MB_FIELD(bool, complete)
	MB_FIELD(godot::Array, offsets)
	MB_FIELD(godot::Array, size)
	MB_FIELD(godot::Array, anchor)
	MB_FIELD(godot::Dictionary, assembly)
	MB_FIELD(double, active_start)
	MB_FIELD(int64_t, direction)
	MB_FIELD(godot::Array, velocity)
	MB_FIELD(godot::String, mode)
	MB_FIELD(double, mode_until)
	MB_FIELD(double, home_y)
	MB_FIELD(double, jump_vy)
	MB_FIELD(int64_t, attacks)
	MB_FIELD(double, fall_vy)
	MB_FIELD(bool, first_drop)
	MB_FIELD(double, rise_target)
	MB_FIELD(godot::Array, travel_start)
	MB_FIELD(double, travel_at)
	MB_FIELD(godot::Array, travel_points)
	MB_FIELD(double, travel_duration)
	MB_FIELD(godot::Variant, drop_at)
	MB_FIELD(double, shake_start)
	MB_FIELD(int64_t, shake_index)
	MB_FIELD(double, shake_at)
	MB_FIELD(godot::Variant, shake_points)
	MB_FIELD(double, shake_move_at)

	DumbMidController();

	static godot::Variant sweep_contact(const godot::Array &start, const godot::Array &end, const godot::Array &size, const godot::Array &rect);
	static godot::Array formation(const godot::String &shp, int64_t count);
	static godot::Array triangle_path(const godot::Array &start, const godot::Array &finish, double speed);
	static godot::Array shake_path(const godot::Array &origin, int64_t index);

	// MidController._init(mission, seed): the mission's betty table and
	// playable bounds
	void setup(const godot::Dictionary &p_config, const godot::Array &p_playable_bounds, int64_t p_seed);
	void emit(const godot::String &kind, const godot::Dictionary &values);
	godot::Array take_events();
	godot::Dictionary remaining_damage() const;
	godot::Array begin();
	void damage_piece(int64_t identity, int64_t value);
	godot::Array step(double dt, const godot::Variant &target, const godot::Array &geo);
	godot::Dictionary status() const;
};
