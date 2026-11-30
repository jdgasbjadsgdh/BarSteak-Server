#pragma once

// What a hub trip's ctx needs to know about maps, engine-free (lane R, module
// R29), for the no-Godot server's PlayRules.travel / RetailPlay::press_trip:
//  * mission_of(tables, map_id)     retail_game.gd _mission_of: the mission a
//      destination belongs to ("" for hubs and Home; the Elite Star
//      Cathedral is the Star Cathedral's, EliteKey.portal_map)
//  * mission_zone(tables, map_id)   _mission_zone: the key its portal takes
//      (KeyDepositoryRules.portal_zone), -1 for none
//  * mission_titled(tables, name)   _mission_titled: the mission whose title
//      that is (its own entrance, ready), "" for none
//  * entrance_map(tables, map_id), ready(tables, map_id)   WorldMissions'
//  * quick_start(portal_keys, player_quick, server_quick, character)
//      retail_game.gd quick_start (player_quick: the player's own /quick, or
//      null); quick_on(..., is_admin, ...) likewise
//  * run_entrance_rest(tables, run, quick, elite_held)   the rest of
//      run_entrance after the open portal's entrance (PlayRules.entrance):
//      [destination, elite_trip] (the Derelict's first room, /quick's boss
//      room, the elite key's Elite Star Cathedral)
//  * trip_ctx(tables, destination, here, here_map)   PlayRules.travel's ctx
//      parts: {destination, mission, here, here_mission, zone}
// `tables` are the script's constants and what this server's build has
// ready, exported by game/tools/trip_tables.gd (native/standalone/tools/
// godot_export_trip_tables.gd -> native/standalone/data/trip_tables.json):
// missions ([[id, title], ...] in WorldMissions.ids() order), mission_maps
// (room.gd MISSION_MAPS), runs (WorldRunState.MAPS), full_run_entrances,
// ready ({base map: WorldMissions.ready}), map_mission (MissionScore
// MAP_MISSION), derelict_zone (DerelictPortal.portal_zone(), -1 without).
// Reference: those functions; tools/trip_facts_native_verify runs both.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class TripFacts : public godot::RefCounted {
	GDCLASS(TripFacts, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::String mission_of(const godot::Dictionary &tables, const godot::String &map_id);
	static int64_t mission_zone(const godot::Dictionary &tables, const godot::String &map_id);
	static godot::String mission_titled(const godot::Dictionary &tables, const godot::String &name);
	static godot::String entrance_map(const godot::Dictionary &tables, const godot::String &map_id);
	static bool ready(const godot::Dictionary &tables, const godot::String &map_id);
	static bool quick_start(bool portal_keys, const godot::Variant &player_quick, bool server_quick, const godot::Dictionary &character);
	static bool quick_on(bool portal_keys, const godot::Variant &player_quick, bool server_quick, bool is_admin, const godot::Dictionary &character);
	static godot::Array run_entrance_rest(const godot::Dictionary &tables, const godot::String &run, bool quick, int64_t elite_held);
	static godot::Dictionary trip_ctx(const godot::Dictionary &tables, const godot::String &destination, const godot::String &here, const godot::String &here_map);
};
