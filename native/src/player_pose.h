#pragma once

// retail_player.gd's rules, engine-free (lane R, module R10): a client's
// reported avatar read into the server's stand-in (update_native), whether a
// hit the stand-in takes goes to the client (take_damage), and which shots a
// shield holds go now (_end_held). ShieldPass has the shield tests.
//  * pose(props, mp)     update_native: {"size", "feet", "health", "max", "facing"}
//  * damage_gate(bullet, object_damage, client_hurts, hurt_boxes, can_damage,
//      sink_valid, amount)   take_damage: the amount sent (-1: none)
//  * held_due(rows, now, grace_ms)   _end_held: [kept rows, rows to end]
// Null where the script would stop on a GDScript type error; it answers then.
// Script references: update_native_script, take_damage_script and
// _end_held_script in retail_player.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

class PlayerPose : public godot::RefCounted {
	GDCLASS(PlayerPose, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant pose(const godot::Dictionary &props, double mp);
	static int64_t damage_gate(bool bullet, bool object_damage, bool client_hurts, bool hurt_boxes, bool can_damage, bool sink_valid, double amount);
	static godot::Variant held_due(const godot::Array &rows, int64_t now, int64_t grace_ms);
};
