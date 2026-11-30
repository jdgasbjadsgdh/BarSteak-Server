#pragma once

// retail_game.gd _capture_node's 4000000+ rows, engine-free (lane R, module
// R13): a Godot shot's damage boxes (net_bullet) and a Godot enemy's touch
// boxes (net_hurt_boxes, near a player), each a vid-less damage box the
// original client decides itself.
//  * shot_boxes(info, held)              [[box, damage, removetype], ...]:
//      REMOVETYPE bit 2 when a shield removes it (net_bullet "shield", or held
//      by an original client's shield: then it hurts no one), bit 4 when it
//      ends on its first hurt (hit[2])
//  * touch_boxes(hits, feet, reach)      the touches published: none unless
//      one is within `reach` of a player's feet; at most 16, each hurting
//  * box_rows(id, boxes, out)            the rows, 4000000 + id * 16 + n
// Null where the script would stop on a GDScript type error; it answers then,
// and nothing has been changed. Script references: _shot_rows_script and
// _touch_rows_script in retail_game.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

class ShotRows : public godot::RefCounted {
	GDCLASS(ShotRows, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t BASE = 4000000;
	static constexpr int64_t PER_NODE = 16;
	static godot::Variant shot_boxes(const godot::Dictionary &info, bool held);
	static godot::Variant touch_boxes(const godot::Array &hits, const godot::Array &feet, double reach);
	static int64_t box_rows(int64_t id, const godot::Array &boxes, godot::Dictionary out);
};
