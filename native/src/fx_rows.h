#pragma once

// retail_game.gd's effect rows, engine-free (lane R, module R15): a key
// pillar's firework, a Toaster dispenser's two objects, and a host's queued
// sounds as one update.
//  * firework(rect, n, xvel, yvel, base)   _send_firework's Delta ({} for
//      a pillar with no rect); the script rolls the velocity (its RNG)
//  * dispenser_creates(feet, box, art, look, description)
//      _offer_dispensers' two creates (the art, the press box)
//  * host_sounds(queued, sent, now, objects)   _flush_host_sounds: the
//      update ({} when nothing is new) and the sounds it plays
// Null where the script would stop on a GDScript type error; it answers then.
// Script references: _send_firework_script, _offer_dispensers_script and
// _flush_host_sounds_script in retail_game.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>

class FxRows : public godot::RefCounted {
	GDCLASS(FxRows, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Dictionary firework(const godot::Rect2 &rect, int64_t n, int64_t xvel, int64_t yvel, int64_t base);
	static godot::Variant dispenser_creates(const godot::Vector2 &feet, const godot::Rect2 &box, int64_t art, const godot::Dictionary &look,
			const godot::Dictionary &description);
	static godot::Variant host_sounds(const godot::Array &queued, const godot::Dictionary &sent, int64_t now, const godot::Dictionary &objects);
};
