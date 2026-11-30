#pragma once

// full_run.gd's reward placement, engine-free (module 45): whether a run
// room's chest is due now (_maybe_chest's test: a boss or midboss room, or
// EUB's wave chamber, once defeated; the boss room on an early win; the
// Derelict's boss 0.25 s into its death phase) and where it stands before
// the room is asked (the recorded spot, else the boss's feet; the Derelict
// kernel's reward point; the Graveyard midboss's and the Cathedral
// Patriarch's fixed points). The script keeps the unlock, the room's own
// queries (holds_point, room_player_feet, the floor probe) and the drop.
// Where the script would stop on a GDScript type error these answer null and
// it answers instead. Script reference: full_run.gd _chest_due_script /
// _chest_feet_script (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

class RunRewards : public godot::RefCounted {
	GDCLASS(RunRewards, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// full_run.gd _boss_room: "boss", "mid*" or "*_mid" (EUB's room_07_mid)
	static bool boss_room(const godot::String &role);
	static godot::Variant chest_due(const godot::String &map_id, const godot::String &role, const godot::Dictionary &status, bool defeated,
			bool early_win);
	// Vector2.INF when there is no spot yet (the room is asked then)
	static godot::Variant chest_feet(const godot::String &map_id, const godot::String &role, const godot::Dictionary &status,
			const godot::Vector2 &recorded, const godot::Vector2 &boss_feet);
	// the same, as an instance (full_run.gd calls it every step: a cached
	// instance is cheaper than class_call_static)
	godot::Variant due(const godot::String &map_id, const godot::String &role, const godot::Dictionary &status, bool defeated, bool early_win) {
		return chest_due(map_id, role, status, defeated, early_win);
	}
};
