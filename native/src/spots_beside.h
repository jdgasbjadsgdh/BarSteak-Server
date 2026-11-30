#pragma once

// retail_game.gd _spots_beside, engine-free (module 47): up to `count` free
// spots on the ground beside `feet` in a room's published rows (the
// publication record's `objects`), for /revive all, /tpall, teleports and
// joining players. It steps REVIVE_ALL_STEP px at a time, right then left,
// REVIVE_ALL_SPOTS times each side; it takes the ground under each step
// (GroupArrival::ground_under: up at most 56 px, down at most 112) where a
// REVIVE_ALL_BODY-sized body touches no wall (terraintype 1), and `feet` for
// any spot left. Null where the script would stop on a type error (a row's
// terraintype or box not a number); it answers then. Script reference:
// retail_game.gd _spots_beside_script (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/vector2.hpp>

class SpotsBeside : public godot::RefCounted {
	GDCLASS(SpotsBeside, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr double STEP = 32.0; // REVIVE_ALL_STEP
	static constexpr int64_t SPOTS = 12; // REVIVE_ALL_SPOTS, each side
	static constexpr double BODY_W = 30.0, BODY_H = 70.0; // REVIVE_ALL_BODY
	static godot::Variant spots_beside(const godot::Dictionary &record, const godot::Vector2 &feet, int64_t count);
	// the constants above, for the verifier to compare with retail_game.gd's
	static godot::Array constants();
};
