#pragma once

// Star Cathedral's Patriarch fought on its own (game/scripts/missions/
// sc_patriarch.gd, ScPatriarchMission.Controller) in native code: lane MB
// module MB3. Field for field (MB_FIELD properties of the script's names and
// shapes) and method for method; the mission's wall rects come in at setup
// instead of through the controller's `m`. The script's emit deep-copies the
// fields, as this one does. The duellist is drawn from the players' keys
// sorted by str() through the engine's own sort_custom, so keys that print
// alike come out in the script's order.
// Script reference: the inner Controller (BARSTEAK_GLUE_NATIVE=0, or a
// library without this class); tools/sc_patriarch_native_verify. A players
// snapshot the script would stop on goes to ScPatriarchMission._players_script
// on this object (`players_script`), as in MB1.

#include "mb_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/callable.hpp>

class ScPatriarchController : public godot::RefCounted {
	GDCLASS(ScPatriarchController, godot::RefCounted)

	godot::Array solids;
	godot::Callable players_script;

	void _emit(const char *kind, const godot::Dictionary &data = godot::Dictionary());
	bool _select();
	void _abandon();
	void _die();
	void _release_rock();
	void _bomb();
	void _snakes();
	void _snake_segment(const godot::Array &origin, const godot::Array &velocity);
	void _rest();
	void _transition();
	void _advance_actors(double dt);
	void _turrets_activate();
	void _turrets_stop();
	void _turrets_step(double dt);
	void _turret_fire(godot::Dictionary t, double angle);

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Dictionary, e)
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(double, time)
	MB_FIELD(double, remainder)
	MB_FIELD(godot::String, state)
	MB_FIELD(godot::String, action)
	MB_FIELD(double, until)
	MB_FIELD(godot::Dictionary, players)
	MB_FIELD(godot::Variant, selected)
	MB_FIELD(godot::Array, events)
	MB_FIELD(godot::Dictionary, actors)
	MB_FIELD(int64_t, next_id)
	MB_FIELD(int64_t, hp)
	MB_FIELD(godot::Array, boss_pos)
	MB_FIELD(godot::Variant, body_motion)
	MB_FIELD(int64_t, volley)
	MB_FIELD(godot::Array, pending)
	MB_FIELD(godot::Array, rock_queue)
	MB_FIELD(godot::Variant, last_attack)
	MB_FIELD(godot::Dictionary, turrets)
	MB_FIELD(bool, turrets_active)

	ScPatriarchController();

	// Controller.sweep
	static double sweep(const godot::Array &origin, const godot::Array &delta, const godot::Array &box, const godot::Array &size);

	// Controller._init(mission, seed): the mission's entities and wall rects,
	// and the script's players function.
	void setup(const godot::Dictionary &p_entities, const godot::Array &p_solids, int64_t p_seed, const godot::Callable &p_players_script);
	void emit(const godot::String &kind, const godot::Dictionary &data);
	godot::Array drain();
	void set_players(const godot::Dictionary &all);
	void start();
	godot::Variant target() const;
	godot::Array add_damage(double value, int64_t objid);
	godot::Array native_destroy(int64_t objid, int64_t reason);
	godot::Dictionary new_actor(const godot::String &vid, const godot::Array &pos, const godot::String &kind, const godot::Array &vel,
			double life, const godot::Dictionary &fields);
	void remove(int64_t oid, const godot::String &reason);
	void animate(int64_t slot, double duration);
	void body_move(const godot::Array &pos, double duration);
	void choose_attack();
	void begin_attack(const godot::String &kind);
	void splash(const godot::Array &pos);
	godot::Array step(double dt);
	godot::Dictionary status() const;
};
