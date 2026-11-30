#pragma once

// retail_game.gd _cathedral_parts: a Star Cathedral run's rooms dealt over
// `count` room-host parts (the run's arms and the rooms hanging off them,
// long arms cut into neighbouring runs of rooms, the largest runs first to
// the emptiest part; part 0 keeps the entry, the boss its own run).
// Engine-free; the script passes the run's manifest and roles
// (WorldRunState) and keeps _cathedral_parts_script as the reference.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class RoomHostSplit : public godot::RefCounted {
	GDCLASS(RoomHostSplit, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// [[part 0 roles], [part 1 roles], ...]; `keep`: the role part 0 was built for.
	static godot::Array cathedral_parts(const godot::Dictionary &manifest, const godot::Array &roles, int64_t count, const godot::String &keep);
	// Record the generators already shared by this part. Outbound returns
	// false when there is nothing new to tell the hub. Nil defers bad input.
	static godot::Variant remember_generators(godot::Dictionary known, int64_t instance, const godot::Variant &gens, bool outbound);
};
