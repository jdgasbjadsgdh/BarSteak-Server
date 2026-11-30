#pragma once

// world_decor.gd's state on a server (lane W, module W4). A headless server
// (BpbLibrary.art_free) builds no scenery: WorldDecor.build keeps the
// room's decoration, gdv, seed and view and works out its bounds, nothing
// more (retail_scene skips the WorldRoom; clients draw their own). The
// bounds are WorldView::recalculateWorldBounds': every drawn terrain object
// (world_bounds) and the ones flagged `boundsworld` (player_bounds), in
// client px (mp >> 8), merged as Rect2i. WorldRoom.player_bounds falls back
// on world_bounds.
//
// bounds(objects) answers [world_bounds, player_bounds, has_world,
// has_player], or null where the script would stop on a type error (an
// object without props, a field its int()/bool() refuses); the script then
// answers. Engine-free. Script reference: world_decor.gd _bounds_script
// (BARSTEAK_GLUE_NATIVE=0; tools/world_decor_state_native_verify).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/variant.hpp>

class WorldDecorState : public godot::RefCounted {
	GDCLASS(WorldDecorState, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant bounds(const godot::Array &objects);
};
