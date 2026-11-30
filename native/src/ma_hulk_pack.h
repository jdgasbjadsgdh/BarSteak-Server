#pragma once

// Lane MA (port-missions-a), module MA7: game/scripts/missions/hulk_mid.gd's
// Pack room roll (r4's hulk_mid scene.py rolled_world): every conduit slot of
// the Graveyard mid rolled from the seed (floor and ceiling terminals fire one
// way; wall conduits up, down and, most of the time, inward), its visual (the
// native asset whose ports match), and the wall conduits seated against their
// slot by their visible pipe. Engine-free: the pack's scene, templates and
// entities in, [objects, traps] out, with the script's draws, ids, orders and
// types (tools/hulk_pack_native_verify). The script's Pack functions stay the
// reference (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class HulkPack : public godot::RefCounted {
	GDCLASS(HulkPack, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Array trap_visual(const godot::Array &directions, const godot::Variant &side);
	static godot::Array quarter_turn(const godot::Array &point, int64_t angle);
	static godot::Array body_bounds(const godot::Dictionary &props);
	static godot::Array seat_side(godot::Dictionary props, const godot::Dictionary &slot, double overlap_px);
	static godot::Array rolled_objects(const godot::Dictionary &scene, const godot::Dictionary &templates,
			const godot::Dictionary &entities, int64_t seed_value);
};
