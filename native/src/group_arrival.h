#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

// Where a player coming into a mission instance from outside it (an Eschaton
// portal or /map, again after a lost shell) arrives on the original-client
// server (game/server/retail_game.gd _travel). USER-REQUESTED 2026-11-10:
// "make it so that when u go in a mission u spawn with group like in the real
// game"; "convert to c++ please. I want everything in c++". USER-STATED the
// same day: "You can't spawn past room 4 in efc. If the entire group is past
// room 4, you spawn at the spawn. if a straggler is still in room 4 or
// earlier, u spawn with him/them. Same for efb and eff, with not being able
// to spawn past room 3 in efb, and room 4 in eff. You also can't spawn inside
// the boss."
//
// Live evidence (research/docs/MISSION_INSTANCES.md "Arriving with the
// group"; ~/Downloads/SBPE-Mac-Windows-Parity/*_captures, CreateWorld):
// - Rooms, MEASURED: WorldProperties.allowteleport is on in exactly those
//   rooms (EFB floors 0-2, EFC 0-3, EFF 0-3) and off in every boss room and
//   everywhere in ETL, EUB and EVQ, so those runs (and EST, EGY, SC, which
//   have no captures: INFERRED) always start at the entrance.
// - Which room when the group is split is not in the captures (each shows
//   only its own room); INFERRED, simplest: the open room with the most
//   living players, a tie to the one furthest along the run.
// - Place, MEASURED: on the wall or ledge piece a group member stands on or
//   near (75 terrain spawns: 25 exactly under a player's feet, most within
//   ~200 px of one). Which member is not settled; INFERRED: the one with the
//   most others within GROUP_RADIUS (the group), a tie to the lower id, on
//   the ground under their feet; none standing over ground: the room's
//   entrance.
// - The Star Cathedral's boss room is the exception to "never inside the
//   boss" (USER-REQUESTED 2026-11-10: "Also for sc, players who join late
//   need to spawn with the group on the platforms"): a joiner lands on the
//   piece under a member; the fight's ledge breaks into moving platforms
//   (kernel platform_state split / orbit / final_move) and the room's start
//   ledge goes, so the spot is chosen again when the CreatePlayer goes out.
// - Sparks and downed players are not the group. Doors, /rapid and wipes
//   move players inside their instance and are untouched, and so is an
//   admin's /map to a named room. No arrival effect beyond the client's own
//   world entry (none is measured).
//
// The state stays retail_game.gd's (locations, rooms, players, downed,
// portals), read here; is_spark and the room's run plan are asked of the
// GDScript (rare: once per trip into a mission).
class GroupArrival : public godot::RefCounted {
	GDCLASS(GroupArrival, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// {} = travel to `destination` as it is (its entrance). Otherwise
	// {"destination": the group's room, "spawn": the feet to arrive at, or
	// INF for that room's own spawn, "anchor": the member arrived beside}.
	static godot::Dictionary decide(godot::Object *game, int64_t id, const godot::String &destination, int64_t instance);
	// The top of the first wall or ledge piece at or below `feet` (up to
	// GROUND_REACH down), or INF over a pit. `objects` is the room's
	// published objects (record.objects: tile terrain and sprite pieces such
	// as ice.ledge alike), the live spawn object's kind; slopes (shapetype
	// 1/2, WorldRoom.shape_polygon) by their hypotenuse.
	static godot::Vector2 ground_under(const godot::Dictionary &objects, const godot::Vector2 &feet);
	// For an arrival that "follow"s the group on moving ground (the Star
	// Cathedral's platforms): chosen again as the client's CreatePlayer goes
	// out (StarBreakServer.set_spawn_hook), from where everything is now --
	// beside a member over a piece, else the piece nearest the group with
	// room above it, never the void. INF: keep the spawn it had.
	static godot::Vector2 respawn(godot::Object *game, int64_t id);
	// Back into the room `key` a player was in when their last connection
	// ended (USER-REQUESTED 2026-11-10: "when someone crashes or disconects
	// and relaunches, return them to the room they were in"). {} = stay in
	// Eschaton: it was Eschaton, or that room has closed (its mission
	// instance ended: everyone out and its portal shut, a wipe, a server
	// restart). A Home is their own Home again. Otherwise {"destination":
	// the room, "instance", "spawn", "anchor", "follow"}: the room's own
	// spawn (INF), beside the group in a run's first rooms (GROUP_JOIN_ROOMS)
	// and on the platforms in the Star Cathedral's fight ("follow").
	static godot::Dictionary rejoin(godot::Object *game, int64_t id, const godot::String &key);
};
