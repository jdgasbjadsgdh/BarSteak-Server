#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/vector2.hpp>

// A room's own spawn point for a player who logs in (game/server/
// retail_game.gd _travel, a trip with no room before it). USER-REQUESTED
// 2026-11-10: "whenever players are FULLY disconnected, they should respawn
// at the normal respawn point for the room they were in. For example, in
// ecshaton they should spawn at the starting point in the middle".
// MEASURED (live Eschaton logins, ~/Downloads/SBPE-Mac-Windows-Parity/
// key_captures, CreateWorld.spawnobj): {worldid 1, objid 8}, Eschaton's spawn
// object (live (1024, 528); game/data/retail/eschaton.json.gz "spawn": 8,
// object 8 at (1216, 2000) -- the same room shifted by (192, 1472), as every
// other lobby object). The login used the Home entrance pod (920, 2000).
class SpawnPoint : public godot::RefCounted {
	GDCLASS(SpawnPoint, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// The point of `data`'s spawn object (data.spawn names it; data.objects
	// rows are [objid, props], props in mPixels): its x, y. INF without one.
	static godot::Vector2 of_room(const godot::Dictionary &data);
};
