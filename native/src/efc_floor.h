#pragma once

// efc_floor_builder.gd in C++ (lane W, module W3): an Elite Fungus Cave
// floor assembled from the recorded map parts, and its full-run recipe.
// The same run seed builds the same floor on every machine (guests build it
// themselves), so this follows the script's random stream call for call:
// one RandomNumberGenerator seeded hash(["efc-floor", run_seed, role]),
// up to 64 assemblies (entrance, a main path of the basket's mids, the exit,
// then side branches of up to two parts and an end until the floor has as
// many parts as a recorded floor of that number; parts never overlap and
// each open transition's outside strip is reserved for the part that joins
// it), then the recipe: the parts' objects shifted into place, a cave.wall
// across every transition nothing joined, a recorded floor's dress, and the
// doors' links and arrivals (doors).
//
// `data` is the script's (EfcFloorBuilder.data(): WorldData.ints of
// data/world/efc_run/parts.json.gz). Engine-free but for Godot's
// RandomNumberGenerator and hash() (the compat layer has both).
//
// build answers null where the script would stop (its push_error when no
// floor assembles in 64 tries, or data it cannot read: a basket part this
// code cannot read is left to the script whether or not the script would
// reach it); the script then runs. Script reference: efc_floor_builder.gd
// _build_script (BARSTEAK_GLUE_NATIVE=0; tools/efc_floor_native_verify).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class EfcFloor : public godot::RefCounted {
	GDCLASS(EfcFloor, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant build(const godot::String &role, int64_t run_seed, const godot::String &prev_role, const godot::String &next_role,
			const godot::Dictionary &data);
	// efc_floor_builder.gd doors: the links and arrivals of a floor's objects
	static godot::Variant doors(const godot::Array &objects, const godot::String &prev_role, const godot::String &next_role);
};
