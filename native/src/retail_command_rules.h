#pragma once

// retail_commands.gd's own rules, engine-free (helper A, module A7): what the
// commands that the original client's server answers itself say and change.
// (The shared command model, AdminCommands, stays in GDScript.)
//  * heal, hurt       /heal [n], /hurt [n]: the amounts and the answer
//  * mark_answer      /set mk on a Toaster or the Ancient: the answer
//  * unbound_line     /give key unbound: the answer
//  * chest_line       /spawn chest with Toaster gear: the items named
//  * shell_changed    whether a command changed the active shell itself
//  * loot_props       where a spawned item's loot is made (above the feet)
//  * netinfo_lines    /netinfo
// The script keeps the lookups, the character writes and the sends. Null
// where the script would stop on a GDScript type error; it answers then.
// Script references: retail_commands.gd's `_*_script` functions
// (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

class RetailCommandRules : public godot::RefCounted {
	GDCLASS(RetailCommandRules, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// [ok, text, healed, health after]
	static godot::Variant heal(const godot::Dictionary &live, const godot::PackedStringArray &tokens);
	// the damage; -1: a usage error
	static int64_t hurt(const godot::PackedStringArray &tokens);
	// [0 out of range | 1 that mark already | 2 set, text]
	static godot::Variant mark_answer(const godot::Dictionary &done, int64_t mark);
	static godot::String unbound_line(int64_t amount, int64_t held);
	static godot::Variant chest_line(const godot::String &first_message, const godot::Array &names);
	static bool shell_changed(const godot::Dictionary &before, const godot::Dictionary &after);
	static godot::Dictionary loot_props(const godot::Vector2 &feet, double lift);
	static godot::Variant netinfo_lines(int64_t clients, const godot::Variant &wire_deltas, const godot::Variant &map, const godot::Variant &last_disconnect);
};
