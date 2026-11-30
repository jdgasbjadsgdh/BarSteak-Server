#pragma once

// WorldRunState.allows (scripts/world/world_run_state.gd): whether a run's
// link (door, trigger) may be used now -- the Star Cathedral's boss and
// generator rules, the Graveyard's switches and mid, the Fire Forest's
// no-way-back mid, and the general requirement list (encounters, cleared /
// defeated roles, room flags). Engine-free; evaluated on the state's own
// dictionaries, every refresh of every link (full_run.gd _refresh_links).
//
// room(role) builds a room's record (its recipe) the first time it is asked
// for. Where the script would ask for a room that has no record yet, this
// returns NEEDS_ROOM before anything else, and the script answers instead
// (it builds the room exactly as before); later calls find the record.
// Inputs the script itself would fail on return SCRIPT_ERROR, likewise.
// Script reference: WorldRunState._allows_script (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

class RunRules : public godot::RefCounted {
	GDCLASS(RunRules, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// SCRIPT_ERROR: the script would stop on a GDScript type error here (MEASURED,
	// Godot 4.7.1: String(x) takes only String/StringName/NodePath; x == "text"
	// is an error unless x is null, String or StringName); the script answers.
	enum Answer { REFUSED = 0, ALLOWED = 1, NEEDS_ROOM = 2, SCRIPT_ERROR = 3 };
	static int64_t allows(const godot::String &map_id, const godot::Dictionary &progress, const godot::Dictionary &activated,
			const godot::Dictionary &defeated, const godot::Array &roles, const godot::String &current, const godot::Dictionary &rooms,
			const godot::Dictionary &link, const godot::String &role);
	// WorldRunState.boundary_rect: a door/gate trigger's inner half (the side
	// facing away from the room), else the object's own box, in px; null where
	// the script would stop on a type error (it answers instead).
	static godot::Variant boundary_rect(const godot::Dictionary &props);
	static godot::Variant generated_plan(const godot::Dictionary &descriptor, int64_t seed);
	static godot::Variant compiled_plan(const godot::Dictionary &manifest, int64_t seed, const godot::Callable &role_hash);
	static godot::Variant basket_plan(const godot::Dictionary &manifest, int64_t seed, const godot::Callable &role_hash);
	static godot::Variant graveyard_policy(const godot::Dictionary &descriptor, const godot::Dictionary &compiled);
	static godot::Variant entry_feet(const godot::Dictionary &recipe, const godot::String &entry);
	// the run families this file assumes ([SC_RUNS, GRAVEYARD_RUNS, FOREST_RUNS]),
	// for the verifier to compare with WorldRunState's
	static godot::Array families();
};
