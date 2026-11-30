#pragma once

// A boss win on data, engine-free (lane R, module R33), for the no-Godot hub:
// retail_game.gd _boss_defeated with _complete_mission (MissionRewards
// award_all: every shell in the boss room credited, STAT_DEED,
// _announce_level_uc), _call_out (CalloutBook, MissionRewards.callout_pick,
// _grant_keys: KeyReward's winners each rolled their chest keys,
// MissionChests.roll_keys on KillDrops; the performer's callout counters and
// the Star Cathedral's Unbound Key), _close_boss_portal (the instance's
// portals close) and each win's score (RoomCalls.zone_complete), and the
// Derelict's own dialog.
//
//  * defeated(hub, tables, ctx) -> actions
// `hub` (changed in place): {mission_damage (the mission tallies:
// MissionRewards.tally's), portals (the hub's portal book's, PlayRules
// .travel's), room (the boss room's record: boss_defeated_at, chest_keys)}.
// `tables`: game/tools/boss_tables.gd (native/standalone/data/boss_tables.json).
// ctx: {map_id, mission_name, key (the boss room's), now, locations (id ->
// room key), tallies (room key -> its tally: rooms[at].tally or at), hidden,
// bots, downed, characters (id -> character, online), names (id -> name),
// factions (RetailSocial's), remote_locations, host_mode, rapid (the
// room's /rapid is on: no
// keys), gates_on, callout_roll (randf() for callout_pick), key_seed (the
// chest keys' RandomNumberGenerator seed: the script randomizes it)}.
// Actions, in order:
//   ["control", id, "derelict-complete", ""]     the Derelict's dialog
//   ["save_character", id, character, create]    server.set_character
//   ["delta", id, delta]                         STAT_DEED, STAT_UC, the
//                                                callout's charstat, STAT_KEY,
//                                                STAT_TOTALSCORE
//   ["save_now", id], ["chat", id, text, error], ["entry", id, line]
//   ["hub_event", event]                         a room host's link event to
//                                                the hub (chat_all, boss_portal)
//   ["chest_keys", room key, {id: [zones]}]      the boss chest's keys
//                                                (RunChests.set_chest_keys)
//   ["gate_close", gate, reason, now]            a closed portal's gate
//   ["zone_complete", id, message]               server.send_zone_complete
//   ["log", line]
// Null where the inputs are not those shapes (or MissionRewards refuses a
// character the script would stop on). Reference: those functions;
// tools/boss_win_native_verify runs both.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class BossWin : public godot::RefCounted {
	GDCLASS(BossWin, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant defeated(godot::Dictionary hub, const godot::Dictionary &tables, const godot::Dictionary &ctx);
	// MissionChests.roll_keys(map_id, true, rng seeded with `seed`): the zones
	static godot::Array roll_keys(const godot::Dictionary &tables, const godot::String &map_id, int64_t seed);
	// retail_game.gd callout_zone, completion_zone
	static godot::String callout_zone(const godot::Dictionary &tables, const godot::String &map_id, const godot::String &mission_name);
	static int64_t completion_zone(const godot::Dictionary &tables, const godot::String &mission);
};
