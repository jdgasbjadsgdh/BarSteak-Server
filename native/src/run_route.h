#pragma once

// WorldRunState (scripts/world/world_run_state.gd), the parts RunRules does
// not hold (helper B module B1): a run address's pieces, an admin's /map
// answer, the roles a run already tells (an open run's manifest, then the
// remembered ones), the Fire Forest midboss room's exit door, the doors the
// controller replaced, and the state's marks (unlock, mark_defeated,
// activate, boss_open, status, a link's target). Engine-free: everything is
// evaluated on the state's own dictionaries, which are changed in place as
// the script changes them.
//
// Where the script would stop on a GDScript type error these answer null
// before changing anything, and the script answers instead (gds_rules.h).
// A room that has no record yet answers NEEDS_ROOM likewise: the script
// builds it exactly as before. Script reference: the _*_script functions of
// world_run_state.gd (BARSTEAK_GLUE_NATIVE=0); tools/run_route_native_verify.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class RunRoute : public godot::RefCounted {
	GDCLASS(RunRoute, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// a room's record is not built yet: the script answers (it builds it)
	enum { NEEDS_ROOM = 2 };

	// WorldRunState.MAPS / GODOT_RUNS, for the verifier to compare
	static godot::Array maps();
	static godot::Array godot_runs();
	// base@role@entry
	static godot::String base_map(const godot::String &map);
	static godot::String map_role(const godot::String &map);
	static godot::String map_entry(const godot::String &map);
	static bool is_run(const godot::String &map);
	static bool is_sc_run(const godot::String &map);
	static godot::String boss_destination(const godot::String &map);
	static godot::String address(const godot::String &map_id, const godot::String &role, const godot::String &at);

	// map_command: whether the destination names a run's room (its roles are
	// then asked for), and the answer for those roles
	static bool map_needs_roles(const godot::String &destination);
	static godot::Dictionary map_answer(const godot::String &destination, const godot::Array &roles);
	// run_roles' look-ups: the roles (an Array), false when nothing tells
	// them (the kernel or the run's data is asked), null where the script stops
	static godot::Variant known_roles(const godot::String &map, int64_t run_seed, const godot::Dictionary &run_caches,
			const godot::Dictionary &roles_known);
	static void remember_roles(godot::Dictionary roles_known, const godot::String &base, int64_t run_seed, const godot::Array &roles);

	// true once the recipe's interact exits are walk-in doors; null: untouched
	static godot::Variant midboss_exit_door(godot::Dictionary recipe);
	// {link id: true} of the Fire Forest mid's links; NEEDS_ROOM; null
	static godot::Variant replaced_doors(const godot::String &map_id, const godot::String &role, const godot::String &current,
			const godot::Dictionary &rooms);

	// false/true as the script; NEEDS_ROOM (the int 2); null
	static godot::Variant unlock(const godot::Dictionary &rooms, const godot::String &current, const godot::String &key,
			const godot::String &role);
	static bool mark_defeated(godot::Dictionary defeated, godot::Dictionary progress, const godot::String &current, const godot::String &role);
	static godot::Variant activate(godot::Dictionary activated, const godot::Dictionary &progress, const godot::String &colour);
	static godot::Variant boss_open(const godot::Dictionary &activated);
	static godot::Variant status(const godot::String &map_id, int64_t seed, int64_t source_seed, int64_t plan_index,
			const godot::String &current, const godot::String &entry, const godot::Dictionary &progress, const godot::Dictionary &defeated,
			const godot::Dictionary &activated, int64_t transitions);
	// [destination, entry] of a link (move, full_run.gd _travel); null
	static godot::Variant link_target(const godot::Dictionary &link);
};
