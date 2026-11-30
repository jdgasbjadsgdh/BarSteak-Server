#pragma once

// retail_game.gd _travel's CreateWorld document, engine-free (lane R, module
// R20), for the no-Godot server's trips:
//  * world_props(destination, seed, data, invultime)   _world_props: zoneid,
//      gameid, zone, floor, gdv, the run seed (_seed_of), safe (Eschaton and
//      Home), the room data's own props over them, its decoration when named,
//      the room's invultime (RoomProperties.of(...).invultime_ms)
//  * create_world(id, record, objects, spawn, props, quick)   the spawn row
//      (1999999) into `objects` and `record.spawn`, every object's row, the
//      quick arrival's invultime 0 (`quick`: quick_on with a mission), and
//      the document itself
// Null where the script would stop on a GDScript type error, before anything
// has changed; the script answers then. Script references: _world_props_script
// and _create_world_script in retail_game.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

class TravelDoc : public godot::RefCounted {
	GDCLASS(TravelDoc, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant world_props(const godot::String &destination, int64_t seed, const godot::Dictionary &data, int64_t invultime);
	static godot::Variant create_world(int64_t id, godot::Dictionary record, godot::Dictionary objects, const godot::Vector2 &spawn,
			godot::Dictionary props, bool quick);
};
