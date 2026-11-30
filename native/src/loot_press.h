#pragma once

// The loot side of a press (retail_game.gd, "a press near loot ... is held
// until the client's kit report shows whether it took the loot"): the kit
// multiset differences, the nearest loot spot a press can reach, the kit to
// compare a press against, and the per-room loot-spot list. Pure functions
// over the script's own records; the script keeps the room, player and
// endpoint lookups. Script reference: _kit_lost, _kit_gained, _loot_near,
// _kit_before_press, _note_loot (BARSTEAK_GLUE_NATIVE=0 runs them).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

class LootPress : public godot::RefCounted {
	GDCLASS(LootPress, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// The types `after` holds fewer of than `before`, one entry per item, in
	// `before`'s order.
	static godot::Array kit_lost(const godot::Array &before, const godot::Array &after);
	// Whether `after` holds an item `before` does not (more of a type).
	static bool kit_gained(const godot::Array &before, const godot::Array &after);
	// The index of the spot ([at, reach]) nearest `body` horizontally that it
	// reaches, else -1. `below_px`: how far under a spot the body's bottom may
	// be (LOOT_REACH_PX).
	static int64_t spot_near(const godot::Array &spots, const godot::Rect2 &body, double below_px);
	// [found, kit]: the newest kit kept before `frame` (`seen`: [[frame, kit]],
	// `watched`: [reports, shell, kit, room, frame] when in `room`).
	static godot::Array kit_before(const godot::Array &seen, const godot::Array &watched, int64_t frame, const godot::String &room);
	// `entry` ({room, spots}) with a spot [at, reach] added, restarted when it
	// is another room's, at most `max_spots` kept (oldest dropped).
	static godot::Dictionary note_spot(const godot::Dictionary &entry, const godot::String &room, const godot::Vector2 &at, double reach,
			int64_t max_spots);
};
