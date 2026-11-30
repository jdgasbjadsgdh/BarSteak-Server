#pragma once

// room.gd's map and travel rules, engine-free (lane W, module W2): a map's
// music (map_music, a full run's boss room on its boss track), the art set a
// trip loads (trip_art: the fixed rooms' own, else the map's exported pvid,
// read by the caller), where a portal takes a /quick player
// (portal_destination), the arrival window (_place_player: the teleport's or
// the room's own, none in a /quick player's mission rooms), what a death
// does (death_plan: "restart" with /rapid on, "stay" in Eschaton, "evacuate"
// a worker's mission, else "travel" to Eschaton), and the map predicates
// (is_*_map, is_mission_map, is_zone_teleport, keeps).
//
// `tables` are the script's constants (room.gd _travel_tables: missions
// (WorldMissions.MISSIONS), mission_maps, hub_maps, runs
// (WorldRunState.MAPS), music, boss_music, art, teleport_ms). The run
// addresses' rules (base_map, map_role) are WorldRunState's, done here.
//
// Answers are null where the script would stop on a type error (a table
// value or an exported pvid its String() refuses); the script then answers.
// Script reference: room.gd _*_script (BARSTEAK_GLUE_NATIVE=0) and the
// predicates themselves (tools/room_travel_native_verify).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class RoomTravel : public godot::RefCounted {
	GDCLASS(RoomTravel, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant map_music(const godot::String &map_id, const godot::Dictionary &tables);
	static godot::Variant portal_destination(const godot::String &map_id, const godot::String &current_map, bool quick, const godot::Dictionary &tables);
	// the fixed rooms' art set; "" when the map's own exported map decides (art_of)
	static godot::String fixed_art(const godot::String &map_id, const godot::Dictionary &tables);
	// an exported map document's pvid ("" for no document)
	static godot::Variant art_of(const godot::Variant &map);
	static godot::Variant arrival_seconds(const godot::String &current_map, bool teleport, bool quick, int64_t invultime_ms, const godot::Dictionary &tables);
	static godot::String death_plan(const godot::String &current_map, bool rapid, bool background);
	// report_boss_defeated's plan (module W11): {name, steps, reported};
	// `facts`: background, client, reported, mission_key (MissionScore)
	static godot::Variant completion(const godot::String &mission_name, const godot::String &map_id, const godot::Dictionary &facts);

	static bool is_hive_map(const godot::String &map_id);
	static bool is_sc_map(const godot::String &map_id);
	static bool is_egy_map(const godot::String &map_id);
	static bool is_normal_egy_map(const godot::String &map_id);
	static bool is_boss_map(const godot::String &map_id, const godot::Dictionary &tables);
	static bool is_rapid_map(const godot::String &map_id, const godot::Dictionary &tables);
	static bool is_mission_map(const godot::String &map_id, const godot::Dictionary &tables);
	static bool is_zone_teleport(const godot::String &map_id, const godot::String &from_map, const godot::Dictionary &tables);
	static bool keeps(const godot::String &map_id, bool background, const godot::Dictionary &tables);

	// WorldRunState's address rules
	static godot::String base_map(const godot::String &map);
	static godot::String map_role(const godot::String &map);
	static bool is_run(const godot::String &map, const godot::Dictionary &tables);
};
