#pragma once

// The Ironclad/Fabricator shield tests of server/retail_player.gd, engine-free:
// ShieldBlock.touches (a shot's rect overlapping any shield rect) and
// RetailPlayer._swept_touches (that test swept along the shot's move since
// the last world tick: its top-left's path against each shield grown by its
// size, the slab test), with GDScript's arithmetic: real_t (float) Rect2 and
// Vector2 sums, each component read into a 64-bit float for the slab maths,
// Godot's MAX/MIN. The script keeps the per-shot positions (_moved) and its
// bodies as the reference (_swept_touches_script).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>

class ShieldSweep : public godot::RefCounted {
	GDCLASS(ShieldSweep, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static bool touches(const godot::Array &shields, const godot::Rect2 &rect);
	static bool swept_touches(const godot::Array &shields, const godot::Rect2 &rect, const godot::Vector2 &moved);
};
