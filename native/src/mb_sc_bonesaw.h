#pragma once

// Star Cathedral's Bonesaw fought on its own (game/scripts/missions/
// sc_bonesaw.gd, ScBonesawMission.Controller) in native code: lane MB module
// MB2. Field for field (MB_FIELD properties of the script's names and
// shapes) and method for method; the mission's own data (scene, templates,
// the wall rects) comes in at setup instead of through the controller's `m`.
// The script's emit merges the fields into {kind, at} without a copy, so
// events share arrays with the state where the script's do: this keeps the
// same sharing.
// Script reference: the inner Controller (BARSTEAK_GLUE_NATIVE=0, or a
// library without this class); tools/sc_bonesaw_native_verify. A players
// snapshot the script would stop on goes to ScBonesawMission._players_script
// on this object (`players_script`), as in MB1.

#include "mb_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/callable.hpp>

class ScBonesawController : public godot::RefCounted {
	GDCLASS(ScBonesawController, godot::RefCounted)

	godot::Dictionary scene, templates;
	godot::Array solids;
	godot::Callable players_script;

	void _emit(const char *kind, const godot::Dictionary &data = godot::Dictionary());
	void _boss_step(godot::Dictionary b);
	void _turret_step(godot::Dictionary t, double dt);
	void _saw_step(godot::Dictionary a, double dt);
	void _step(double dt);

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Dictionary, e)
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(double, time)
	MB_FIELD(godot::String, state)
	MB_FIELD(godot::Dictionary, players)
	MB_FIELD(godot::Array, events)
	MB_FIELD(godot::Dictionary, actors)
	MB_FIELD(int64_t, next_id)
	MB_FIELD(double, next_wire)
	MB_FIELD(godot::Dictionary, bosses)
	MB_FIELD(godot::Dictionary, turrets)

	ScBonesawController();

	// ScBonesawMission.ray_box
	static double ray_box(const godot::Array &origin, const godot::Array &direction, const godot::Array &rect);

	// Controller._init(mission, seed): the mission's scene, entities,
	// templates and solids, and the script's players function.
	void setup(const godot::Dictionary &p_scene, const godot::Dictionary &p_entities, const godot::Dictionary &p_templates,
			const godot::Array &p_solids, int64_t p_seed, const godot::Callable &p_players_script);
	void emit(const godot::String &kind, const godot::Dictionary &data);
	godot::Array drain();
	void start();
	void set_players(const godot::Dictionary &all);
	godot::Array add_damage(double value, int64_t objid);
	godot::Array turret_center(const godot::Dictionary &t) const;
	godot::Variant target(const godot::Dictionary &t) const;
	godot::Dictionary new_actor(const godot::String &vid, const godot::Array &pos, int64_t owner, const godot::Dictionary &fields);
	void remove(int64_t oid, const godot::String &reason);
	godot::Array native_destroy(int64_t objid, int64_t reason);
	godot::Array beam_end(const godot::Dictionary &t, double angle) const;
	void begin_laser(godot::Dictionary t);
	void fire_laser(godot::Dictionary t);
	void cancel_attack(godot::Dictionary t);
	void begin_death(godot::Dictionary b);
	godot::Array step(double dt);
	godot::Dictionary status() const;
};
